import assert from "node:assert/strict";
import {spawn} from "node:child_process";
import {randomBytes} from "node:crypto";
import {once} from "node:events";
import {access, mkdtemp, readFile, rm} from "node:fs/promises";
import {createServer} from "node:http";
import {tmpdir} from "node:os";
import {delimiter, join} from "node:path";
import {setTimeout as delay} from "node:timers/promises";

const companion = new URL("../../companion/quick-reference.html", import.meta.url);
const guideImages = new Map([
  ["/docs/header-banner-trend.webp", "image/webp"],
  ["/tests/golden/02-chart.png", "image/png"],
  ["/tests/golden/04-ticker.png", "image/png"],
  ["/tests/golden/07-alert-replay.png", "image/png"]
]);
const fixture = {
  version: 1,
  watchlist: [{symbol: "AAPL", venue: "XNGS"}, {symbol: "IBM", venue: "XNYS"}],
  defaultRange: "1D",
  dailyChartOnly: false,
  palette: "classic",
  upColor: "#64E9FF",
  downColor: "#FF7B90",
  fields: {absoluteChange: false, venue: true, sparklines: true},
  wifi: {ssid: "Fixture network", passwordSet: true},
  credentials: {twelveDataSet: true, eodhdSet: true},
  alarm: {enabled: true, thresholdPercent: 3, windowMinutes: 15, sound: false}
};
const statusFixture = {
  version: 1, online: true, configured: true, deviceTools: true, deviceTests: true,
  uptimeSeconds: 383, heapFreeBytes: 102400, batteryPercent: 79, imuAvailable: true,
  feed: "Coinbase spot", quoteCount: 2, latestQuoteUtc: 1767225600,
  startup: {elapsedMs: 2580, view: "chart", quoteCount: 1}
};
const initialEvents = [{uptimeSeconds: 0, event: "Watch started"}];

async function browserPath() {
  if (process.env.BEAR_WATCH_CHROME) return process.env.BEAR_WATCH_CHROME;
  const driveRoot = (process.env.SystemDrive || "C:") + "\\";
  const windows = [
    process.env.PROGRAMFILES || join(driveRoot, "Program Files"),
    process.env["PROGRAMFILES(X86)"] || join(driveRoot, "Program Files (x86)"),
    process.env.LOCALAPPDATA
  ].filter(Boolean).flatMap(base => [join(base, "Google", "Chrome", "Application", "chrome.exe"),
    join(base, "Microsoft", "Edge", "Application", "msedge.exe")]);
  const mac = ["/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
    "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge"];
  const names = process.platform === "win32" ? ["chrome.exe", "msedge.exe"] :
    ["google-chrome", "chromium", "chromium-browser", "microsoft-edge"];
  const onPath = (process.env.PATH || "").split(delimiter).flatMap(dir => names.map(name => join(dir, name)));
  const candidates = [...(process.platform === "win32" ? windows : mac), ...onPath];
  for (const file of candidates) {
    if (await access(file).then(() => true, () => false)) return file;
  }
  throw new Error("Install Chrome, Chromium, or Edge, or set BEAR_WATCH_CHROME to its executable.");
}

async function waitFor(check, description) {
  const deadline = Date.now() + 6500;
  while (Date.now() < deadline) {
    const result = await check();
    if (result) return result;
    await delay(60);
  }
  throw new Error("Timed out waiting for " + description);
}

class BrowserPage {
  constructor(socket) {
    this.socket = socket;
    this.pending = new Map();
    this.sequence = 0;
    this.exceptions = [];
    socket.addEventListener("message", ({data}) => {
      const message = JSON.parse(data);
      if (message.method === "Runtime.exceptionThrown") {
        this.exceptions.push(message.params.exceptionDetails.text);
      }
      const request = this.pending.get(message.id);
      if (!request) return;
      this.pending.delete(message.id);
      clearTimeout(request.timeout);
      if (message.error) request.reject(new Error(message.error.message));
      else request.resolve(message.result);
    });
  }

  command(method, params = {}) {
    const id = ++this.sequence;
    return new Promise((resolve, reject) => {
      const timeout = setTimeout(() => {
        this.pending.delete(id);
        reject(new Error("Browser did not answer " + method));
      }, 8000);
      this.pending.set(id, {resolve, reject, timeout});
      this.socket.send(JSON.stringify({id, method, params}));
    });
  }

  async evaluate(expression) {
    const reply = await this.command("Runtime.evaluate", {expression, returnByValue: true, awaitPromise: true});
    if (reply.exceptionDetails) throw new Error(reply.exceptionDetails.exception?.description || reply.exceptionDetails.text);
    return reply.result.value;
  }

  wait(expression) {
    return waitFor(async () => {
      const reply = await this.command("Runtime.evaluate", {expression, returnByValue: true});
      return reply.result?.value;
    }, expression);
  }
}

async function openPage(profile) {
  const file = await readFile(join(profile, "DevToolsActivePort"), "utf8").catch(() => "");
  if (!file) return null;
  const [port] = file.trim().split("\n");
  const response = await fetch("http://127.0.0.1:" + port.trim() + "/json/list", {
    signal: AbortSignal.timeout(1500)
  }).catch(() => null);
  if (!response?.ok) return null;
  const target = (await response.json()).find(item => item.type === "page");
  if (!target) return null;
  const socket = new WebSocket(target.webSocketDebuggerUrl);
  try {
    await once(socket, "open", {signal: AbortSignal.timeout(2000)});
  } catch {
    socket.close();
    return null;
  }
  const page = new BrowserPage(socket);
  await Promise.all([page.command("Page.enable"), page.command("Runtime.enable")]);
  return page;
}


async function verifyGuide(page) {
  await page.wait("document.querySelector('.title-banner')?.naturalWidth > 0");
  await page.wait("[...document.querySelectorAll('.screen-image img')].every(img => img.naturalWidth > 0)");
  assert.equal(await page.evaluate("!byId('quick-reference').hidden && byId('configure-watch').hidden && byId('connection').hidden"), true);
  assert.equal(await page.evaluate("document.querySelector('[aria-controls=quick-reference]').getAttribute('aria-pressed')"), "true");
  assert.equal(await page.evaluate("byId('bear-mark').getBoundingClientRect().width >= 96"), true);
  assert.deepEqual(await page.evaluate("[...document.querySelectorAll('.screen-card')].map(card => [card.querySelector('h3').textContent, card.querySelectorAll('.screen-pin').length, card.querySelectorAll('.screen-key li').length])"),
    [["Chart", 7, 7], ["Ticker", 5, 5], ["Alert Replay", 5, 5]]);
  assert.equal(await page.evaluate("[...document.querySelectorAll('.screen-pin')].every(pin => {const p=pin.getBoundingClientRect(), i=pin.closest('.screen-image').getBoundingClientRect(); return p.left>=i.left && p.top>=i.top && p.right<=i.right && p.bottom<=i.bottom})"), true);
}

async function verifyAP(page, source, embedded) {
  let setupCode = randomBytes(4).toString("hex");
  let denialStatus = 401;
  const calls = [];
  const tests = [];
  const logs = [...initialEvents];
  let posted;
  const server = createServer(async (request, response) => {
    const {pathname} = new URL(request.url, "http://localhost");
    if (pathname === "/") {
      response.writeHead(200, {"Content-Type": "text/html; charset=utf-8"}).end(source);
      return;
    }
    if (!embedded && guideImages.has(pathname)) {
      response.writeHead(200, {"Content-Type": guideImages.get(pathname)}).end(await readFile(new URL(".." + pathname, companion)));
      return;
    }
    if (!["/api/status", "/api/config", "/api/logs", "/api/test"].includes(pathname)) {
      response.writeHead(404).end();
      return;
    }
    const authorized = request.headers["x-setup-token"] === setupCode;
    calls.push([request.method, request.url, authorized]);
    response.setHeader("Content-Type", "application/json");
    if (!authorized) {
      const error = denialStatus === 401 ? "invalid_setup_key" : "ap_only";
      response.writeHead(denialStatus).end(JSON.stringify({ok: false, error}));
      return;
    }
    if (pathname === "/api/status") {
      response.end(JSON.stringify({ok: true, status: {...statusFixture, mode: "setup"}}));
      return;
    }
    if (pathname === "/api/logs") {
      response.end(JSON.stringify({ok: true, logs}));
      return;
    }
    if (request.method === "POST") {
      const chunks = [];
      for await (const chunk of request) chunks.push(chunk);
      const payload = JSON.parse(Buffer.concat(chunks));
      if (pathname === "/api/test") {
        tests.push(payload);
        if (payload.name === "speaker") {
          response.writeHead(400).end(JSON.stringify({ok: false, error: "test_busy"}));
        } else {
          logs.push({uptimeSeconds: 390, event: "Display test started"});
          response.end(JSON.stringify({ok: true}));
        }
        return;
      }
      posted = payload;
    }
    const config = posted ? {
      ...fixture, defaultRange: posted.config.defaultRange, watchlist: posted.config.watchlist,
      displayMode: posted.config.displayMode, shakeToWake: posted.config.shakeToWake,
      credentials: {...fixture.credentials, eodhdSet: false}
    } : {...fixture, displayMode: "upright", shakeToWake: true};
    response.end(JSON.stringify({ok: true, config}));
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  try {
    await page.command("Emulation.setDeviceMetricsOverride", {width: 390, height: 844, deviceScaleFactor: 1, mobile: true});
    await page.command("Page.navigate", {url: "http://127.0.0.1:" + server.address().port + "/?transport=ap"});
    await page.wait("document.querySelector('#overview')?.children.length === 7");
    await page.wait("byId('bear-mark').complete && byId('bear-mark').naturalWidth > 0");
    await verifyGuide(page);
    assert.equal(await page.evaluate("byId('bear-mark').src.startsWith('data:image/png;')"), true);
    assert.equal(await page.evaluate("document.body.classList.contains('daily-chart-only') && getComputedStyle(byId('preview-ranges')).display === 'none'"), true);
    await page.evaluate("document.querySelector('[aria-controls=configure-watch]').click()");
    await page.evaluate("readConfig({...JSON.parse(" + JSON.stringify(JSON.stringify(fixture)) + "), dailyChartOnly:true})");
    assert.equal(await page.evaluate("!('defaultRange' in writeConfig()) && !('sparklines' in writeConfig().fields)"), true);
    assert.deepEqual(await page.evaluate("[byId('display-mode').value, byId('shake-to-wake').checked]"), ["always", false]);
    assert.equal(await page.evaluate("byId('chart').width === 468 && byId('chart').height === 468 && byId('chart').dataset.range === '1D'"), true);
    assert.deepEqual(await page.evaluate("(()=>{const c=byId('chart').getBoundingClientRect(),b=byId('chart-style-toggle').getBoundingClientRect(); return [Math.round((b.left+b.width/2-c.left)*468/c.width),Math.round((b.top+b.height/2-c.top)*468/c.height)]})()"), [342,66]);
    assert.deepEqual(await page.evaluate("c152PreviewLayout"), {
      symbol:[234,36], maximum:[75,91], minimum:[75,112], quote:[392,80], change:[392,115],
      style:[342,66], plot:[0,137,468,362], ticks:[368], asOf:[234,405], state:[234,423], replayHeader:[234,71], replaySample:[234,126]
    });
    assert.equal(await page.evaluate("byId('ticker-as-of').textContent === 'As-of ' + localClock() && byId('ticker-market-state').textContent === 'OFFLINE · MARKET UNKNOWN'"), true);
    assert.equal(await page.evaluate("!byId('detail-name') && !byId('detail-quote')"), true);
    await page.evaluate("byId('chart-style-toggle').click()");
    assert.equal(await page.evaluate("byId('chart-style').value === 'candles' && byId('chart-style-toggle').getAttribute('aria-label') === 'Switch to line chart'"), true);
    await page.evaluate("byId('chart-style-toggle').click(); byId('replay-preview').click()");
    assert.equal(await page.evaluate("byId('chart-style').value === 'line' && byId('chart').dataset.replay === 'true' && byId('replay-preview').getAttribute('aria-pressed') === 'true'"), true);
    await page.evaluate("byId('replay-preview').click(); byId('time-zone').value = 'Europe/Zurich'; byId('time-zone').dispatchEvent(new Event('input', {bubbles:true}))");
    assert.equal(await page.evaluate("byId('chart').dataset.replay === 'false' && byId('ticker-as-of').textContent === 'As-of ' + localClock() && !byId('ticker-as-of').textContent.includes('Zurich')"), true);
    assert.deepEqual(await page.evaluate("[byId('palette').selectedOptions[0].text, ...chosenColors()]"),
      ["Split Signal", "#64e9ff", "#ff7b90"]);
    assert.deepEqual(await page.evaluate("['--up', '--down'].map(name => document.documentElement.style.getPropertyValue(name))"),
      ["#64e9ff", "#ff7b90"]);
    assert.equal(await page.evaluate("document.documentElement.scrollWidth <= window.innerWidth"), true);
    assert.equal(await page.evaluate("byId('save').disabled"), true);
    await page.evaluate("document.querySelector('[aria-controls=device-tools]').click()");
    assert.equal(await page.evaluate("byId('configure-watch').hidden"), true);
    assert.equal(await page.evaluate("document.querySelector('[data-test=display]').disabled"), true);
    await page.evaluate("document.querySelector('[aria-controls=configure-watch]').click()");

    await page.evaluate("byId('token').value = 'invalid'; byId('ap-form').requestSubmit()");
    await page.wait("byId('message').textContent.includes('Check the setup code')");
    await page.evaluate("byId('token').value = " + JSON.stringify(setupCode) + "; byId('ap-form').requestSubmit()");
    await page.wait("byId('connection-state').textContent === 'Connected over setup Wi-Fi'");
    assert.deepEqual(await page.evaluate("[byId('display-mode').value, byId('shake-to-wake').checked]"), ["upright", true]);
    assert.equal(await page.evaluate("byId('token').value"), "");
    assert.equal(await page.evaluate("byId('password').value"), "");
    assert.equal(await page.evaluate("byId('twelve-data').value"), "");
    assert.equal(await page.evaluate("byId('password-state').textContent"), "Saved on watch");

    const imported = "https://www.google.com/finance/quote/AMZ:FRA?hl=de, " +
      "https://www.google.nl/finance/quote/ABEC:FRA AMZ:XFRA\n" +
      "https://google.es/finance/quote/DAX:INDEXDB https://www.google.com.br/finance/quote/IBM:NYSE " +
      "BTC/USD:AGG ETH-USD AAPL AMZ:ETR ABEC:STU DAX:XNAS OTHER:LON";
    for (const host of ["google.com.example.org", "goog1e.nl", "google.co.es"]) {
      const url = "https://" + host + "/finance/quote/AMZ:FRA";
      assert.match(await page.evaluate(`parseEntry(${JSON.stringify(url)}).error`), /recognized Google Finance/);
    }
    await page.evaluate("byId('replace-list').checked = true; byId('import').value = " +
      JSON.stringify(imported) + "; byId('review').click()");
    assert.equal(await page.evaluate(
      "[...document.querySelectorAll('#import-review li')].filter(row => row.textContent.includes('unsupported')).length"
    ), 4);
    assert.deepEqual(await page.evaluate("[...document.querySelectorAll('#import-review select')].map(item => item.value)"), ["", ""]);
    await page.evaluate("[...document.querySelectorAll('#import-review select')].forEach((item, index) => {" +
      "item.value = ['AGG', 'XNGS'][index]; item.dispatchEvent(new Event('change'))}); byId('confirm-import').click()");
    assert.match(await page.evaluate("byId('message').textContent"), /7 entries added.*1 duplicate skipped.*4 unsupported/);
    assert.deepEqual(await page.evaluate("watchlist.map(rowKey)"), [
      "AMZ:XFRA", "ABEC:XFRA", "DAX:INDEXDB", "IBM:XNYS", "BTC/USD:AGG", "ETH/USD:AGG", "AAPL:XNGS"
    ]);

    await page.evaluate("byId('overview').children[2].click()");
    const shortRange = await page.evaluate("byId('chart').toDataURL()");
    await page.evaluate("byId('range').value = '1Y'; byId('range').dispatchEvent(new Event('change'))");
    assert.notEqual(await page.evaluate("byId('chart').toDataURL()"), shortRange);
    await page.evaluate("byId('absolute').click(); byId('venue').click(); byId('sparklines').click();" +
      "byId('palette').value = 'custom'; byId('up-color').value = '#fff1c2'; byId('up-color').dispatchEvent(new Event('input'))");
    assert.equal(await page.evaluate("byId('chart').dataset.symbol"), "DAX");
    assert.equal(await page.evaluate("byId('chart').dataset.range"), "1Y");
    assert.equal(await page.evaluate("document.querySelector('#preview-ranges [aria-pressed=true]').textContent"), "1Y");
    assert.equal(await page.evaluate("document.querySelectorAll('#overview canvas').length"), 0);
    assert.equal(await page.evaluate("byId('overview').scrollHeight > byId('overview').clientHeight"), true);
    assert.equal(await page.evaluate("document.documentElement.style.getPropertyValue('--up')"), "#fff1c2");

    await page.evaluate("byId('chart-style').value = 'candles'; byId('time-zone').value = 'Europe/Zurich'");
    await page.evaluate("byId('display-mode').value = 'always'; byId('shake-to-wake').click()");
    await page.evaluate("byId('clear-eodhd').click(); byId('settings').requestSubmit()");
    await page.wait("byId('message').textContent === 'Saved settings to the watch.'");
    assert.equal(posted.config.defaultRange, "1Y");
    assert.equal(posted.config.chartStyle, "candles");
    assert.equal(posted.config.displayMode, "always");
    assert.equal(posted.config.shakeToWake, false);
    assert.deepEqual(await page.evaluate("[byId('display-mode').value, byId('shake-to-wake').checked]"), ["always", false]);
    assert.equal(posted.config.timeZone, "Europe/Zurich");
    assert.equal(posted.config.autoTimeZone, false);
    assert.equal(posted.config.fields.absoluteChange, true);
    assert.deepEqual(posted.config.wifi, {ssid: fixture.wifi.ssid});
    assert.deepEqual(posted.config.credentials, {clearEodhd: true});
    assert.deepEqual(calls, [
      ["GET", "/api/status", false], ["GET", "/api/status", true],
      ["GET", "/api/config", true], ["POST", "/api/config", true]
    ]);

    await page.evaluate("document.querySelector('[aria-controls=device-tools]').click()");
    await page.wait("byId('device-message').textContent === 'Status and logs refreshed.'");
    assert.match(await page.evaluate("byId('device-status').textContent"), /Paused for setup.*Coinbase spot.*Quoted listings2.*2026-01-01 00:00:00.*79%.*00:06:23.*100 KiB/);
    assert.match(await page.evaluate("byId('device-status').textContent"), /Startup time2\.6 sOpening screenChartQuotes at startup1/);
    assert.equal(await page.evaluate("document.documentElement.scrollWidth <= window.innerWidth"), true);
    assert.match(await page.evaluate("byId('device-log').textContent"), /\+00:00:00Watch started/);
    await page.evaluate("document.querySelector('[data-test=display]').click()");
    await page.wait("byId('device-log').firstElementChild?.textContent.includes('Display test started') && !byId('refresh-device').disabled");
    assert.match(await page.evaluate("byId('test-message').textContent"), /test started.*color bars/);
    await page.evaluate("document.querySelector('[data-test=speaker]').click()");
    await page.wait("byId('test-message').textContent.includes('The watch is busy')");
    assert.deepEqual(tests, [{name: "display"}, {name: "speaker"}]);
    await page.evaluate("byId('refresh-device').click()");
    await page.wait("byId('device-message').textContent === 'Status and logs refreshed.'");
    assert.deepEqual(calls.slice(4), [
      ["GET", "/api/status", true], ["GET", "/api/logs", true], ["POST", "/api/test", true],
      ["GET", "/api/logs", true], ["POST", "/api/test", true], ["GET", "/api/status", true],
      ["GET", "/api/logs", true]
    ]);

    for (const [status, action] of [
      [401, "byId('refresh-device').click()"],
      [403, "byId('settings').requestSubmit()"],
      [401, "document.querySelector('[data-test=display]').click()"],
    ]) {
      denialStatus = status;
      setupCode = randomBytes(4).toString("hex");
      await page.evaluate("byId('ssid').value = 'Unsaved draft'; " + action);
      const message = status === 401 ? "Check the setup code shown on the watch." : "Join the setup Wi-Fi shown on the watch.";
      await page.wait(`byId('message').textContent === ${JSON.stringify(message)} && !byId('connect-ap').disabled`);
      assert.equal(await page.evaluate("byId('connection-state').textContent"), "Offline preview");
      assert.equal(await page.evaluate("byId('device-status').hidden && byId('device-log').hidden"), true);
      assert.equal(await page.evaluate("byId('save').disabled && byId('refresh-device').disabled && document.querySelector('[data-test=display]').disabled"), true);
      assert.equal(await page.evaluate("byId('token').value"), "");
      assert.equal(await page.evaluate("byId('ssid').value"), "Unsaved draft");
      await page.evaluate("byId('token').value = " + JSON.stringify(setupCode) + "; byId('ap-form').requestSubmit()");
      await page.wait("byId('device-message').textContent === 'Status and logs refreshed.' && !byId('save').disabled");
      assert.equal(await page.evaluate("byId('connection-state').textContent"), "Connected over setup Wi-Fi");
    }

    await page.command("Emulation.clearDeviceMetricsOverride");
    await page.command("Emulation.setEmulatedMedia", {media: "print"});
    assert.equal(await page.evaluate("getComputedStyle(document.querySelector('.grid')).display"), "none");
    assert.equal(await page.evaluate("getComputedStyle(byId('device-tools')).display"), "none");
    assert.notEqual(await page.evaluate("getComputedStyle(byId('quick-reference')).display"), "none");
    const {data} = await page.command("Page.printToPDF", {preferCSSPageSize: true, printBackground: true});
    const pdf = Buffer.from(data, "base64").toString("latin1");
    assert.equal(pdf.slice(0, 5), "%PDF-");
    assert.equal((pdf.match(/\/Type\s*\/Page\b/g) || []).length, 1, "the guide prints on a single page");
    await page.command("Emulation.setEmulatedMedia", {media: ""});
    await page.evaluate("document.querySelector('[aria-controls=quick-reference]').click()");
    assert.equal(await page.evaluate("byId('quick-reference').hidden || !byId('connection').hidden"), false);
  } finally {
    await new Promise(resolve => {
      server.close(resolve);
      server.closeAllConnections();
    });
  }
}

function installSerialMock(savedConfig, status, startupEvents) {
  window.serialRequests = [];
  const logs = [...startupEvents];
  let controller;
  const readable = new ReadableStream({start(stream) { controller = stream; }});
  const encoder = new TextEncoder();
  const writable = new WritableStream({
    write(bytes) {
      const line = new TextDecoder().decode(bytes);
      if (!line.startsWith("@JSON ") || !line.endsWith("\n")) throw new Error("Incorrect serial framing.");
      const {id, cmd, config, name} = JSON.parse(line.slice(6));
      window.serialRequests.push({id, cmd, config, name});
      let result;
      if (cmd === "get_status") result = {status: {...status, mode: "watch"}};
      else if (cmd === "get_logs") result = {logs};
      else if (cmd === "device_test") {
        if (name !== "haptic") throw new Error("Unexpected device test.");
        logs.push({uptimeSeconds: 390, event: "Vibration test started"});
      } else {
        if (config) {
          const {defaultRange, displayMode, shakeToWake} = config;
          savedConfig = {...savedConfig, defaultRange, displayMode, shakeToWake};
        }
        result = {config: savedConfig};
      }
      const reply = {id, ok: true, ...result};
      const unrelated = {id: id + 100, ok: false};
      const framed = "boot line\r\n@JSON " + JSON.stringify(unrelated) + "\r\n@JSON " + JSON.stringify(reply) + "\r\n";
      controller.enqueue(encoder.encode(framed.slice(0, -9)));
      controller.enqueue(encoder.encode(framed.slice(-9)));
    }
  });
  const port = {readable, writable, async open({baudRate}) {
    if (baudRate !== 115200) throw new Error("Incorrect baud rate.");
  }, async close() {}};
  Object.defineProperty(navigator, "serial", {value: {async requestPort() { return port; }}, configurable: true});
}

async function verifySerial(page) {
  await page.command("Page.addScriptToEvaluateOnNewDocument", {
    source: "(" + installSerialMock.toString() + ")(" + [fixture, statusFixture, initialEvents].map(item => JSON.stringify(item)).join(",") + ")"
  });
  await page.command("Page.navigate", {url: companion.href});
  await page.wait("location.protocol === 'file:' && document.querySelector('#overview')?.children.length === 7");
  await verifyGuide(page);
  await page.evaluate("document.querySelector('[aria-controls=configure-watch]').click()");
  await page.evaluate("byId('connect-usb').click()");
  await page.wait("byId('connection-state').textContent === 'Connected over USB'");
  assert.deepEqual(await page.evaluate("[byId('display-mode').value, byId('shake-to-wake').checked]"), ["always", false]);
  await page.evaluate("byId('display-mode').value = 'upright'; byId('shake-to-wake').click()");
  await page.evaluate("byId('range').value = '3M'; byId('settings').requestSubmit()");
  await page.wait("byId('message').textContent === 'Saved settings to the watch.'");
  assert.deepEqual(await page.evaluate("serialRequests.map(job => [job.id, job.cmd])"), [
    [1, "get_status"], [2, "get_config"], [3, "set_config"]
  ]);
  const {defaultRange, displayMode, shakeToWake} = await page.evaluate("serialRequests.at(-1).config");
  assert.equal(defaultRange, "3M");
  assert.equal(displayMode, "upright");
  assert.equal(shakeToWake, true);
  assert.deepEqual(await page.evaluate("[byId('display-mode').value, byId('shake-to-wake').checked]"), ["upright", true]);
  await page.evaluate("document.querySelector('[aria-controls=device-tools]').click()");
  await page.wait("byId('device-message').textContent === 'Status and logs refreshed.'");
  assert.match(await page.evaluate("byId('device-status').textContent"), /Watch modeWatch.*Market connectionConnected/);
  await page.evaluate("document.querySelector('[data-test=haptic]').click()");
  await page.wait("byId('device-log').firstElementChild?.textContent.includes('Vibration test started') && !byId('refresh-device').disabled");
  assert.match(await page.evaluate("byId('test-message').textContent"), /test started.*brief pulse/);
  assert.deepEqual(await page.evaluate("serialRequests.slice(3).map(job => [job.cmd, job.name || null])"), [
    ["get_status", null], ["get_logs", null], ["device_test", "haptic"], ["get_logs", null]
  ]);
  await page.evaluate("byId('disconnect-usb').click()");
  await page.wait("byId('connection-state').textContent === 'Offline preview'");
  assert.equal(await page.evaluate("byId('device-status').hidden && byId('device-log').hidden && document.querySelector('[data-test=haptic]').disabled"), true);
}

if (typeof WebSocket !== "function") throw new Error("Node.js 22.4 or later is required.");
const executable = await browserPath();
const profile = await mkdtemp(join(tmpdir(), "bear-watch-test-"));
let page;
let launchError;
const browser = spawn(executable, [
  "--headless=new", "--disable-gpu", "--disable-background-networking", "--no-first-run", "--no-default-browser-check",
  "--remote-debugging-address=127.0.0.1", "--remote-debugging-port=0", "--remote-allow-origins=*",
  "--user-data-dir=" + profile, "about:blank"
], {windowsHide: true, stdio: "ignore"});
const exited = new Promise(resolve => {
  browser.once("exit", resolve);
  browser.once("error", error => { launchError = error; resolve(); });
});
try {
  page = await waitFor(() => {
    if (launchError) throw launchError;
    if (browser.exitCode !== null) throw new Error("Headless browser exited before the test could connect.");
    return openPage(profile);
  }, "headless browser startup");
  const header = process.env.BEAR_WATCH_EMBEDDED_HEADER;
  let source = await readFile(companion, "utf8");
  if (header) {
    const generated = await readFile(header, "utf8");
    const match = generated.match(/R"bearwatch\(([\s\S]*)\)bearwatch";\s*$/);
    assert.ok(match, "Firmware companion header contains its HTML");
    source = match[1];
  }
  await verifyAP(page, source, Boolean(header));
  if (header) console.log("PASS firmware companion loads all guide images without separate asset requests");
  console.log("PASS setup Wi-Fi, ordered import, mobile layout, interactive previews, device tools, and print");
  await verifySerial(page);
  console.log("PASS USB setup in watch mode, split serial replies, save, device tools, and disconnect");
  assert.deepEqual(page.exceptions, []);
} finally {
  page?.socket.close();
  browser.kill();
  await Promise.race([exited, delay(2500, undefined, {ref: false})]);
  browser.unref();
  await rm(profile, {recursive: true, force: true, maxRetries: 5, retryDelay: 150}).catch(() => {});
}
