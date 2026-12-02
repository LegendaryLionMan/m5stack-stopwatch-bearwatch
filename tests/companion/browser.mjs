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
const fixture = {
  version: 1,
  watchlist: [{symbol: "AAPL", venue: "XNGS"}, {symbol: "IBM", venue: "XNYS"}],
  defaultRange: "1D",
  palette: "classic",
  upColor: "#63E5AD",
  downColor: "#FF7483",
  fields: {absoluteChange: false, venue: true, sparklines: true},
  wifi: {ssid: "Fixture network", passwordSet: true},
  credentials: {twelveDataSet: true, eodhdSet: true},
  alarm: {enabled: true, thresholdPercent: 3, windowMinutes: 15, sound: false}
};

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

async function verifyAP(page, source) {
  const setupCode = randomBytes(4).toString("hex");
  const calls = [];
  let posted;
  const server = createServer(async (request, response) => {
    const {pathname} = new URL(request.url, "http://localhost");
    if (pathname === "/") {
      response.writeHead(200, {"Content-Type": "text/html; charset=utf-8"}).end(source);
      return;
    }
    if (pathname !== "/api/status" && pathname !== "/api/config") {
      response.writeHead(404).end();
      return;
    }
    const authorized = request.headers["x-setup-token"] === setupCode;
    calls.push([request.method, request.url, authorized]);
    response.setHeader("Content-Type", "application/json");
    if (!authorized) {
      response.writeHead(401).end(JSON.stringify({ok: false, error: "invalid_setup_key"}));
      return;
    }
    if (pathname === "/api/status") {
      response.end(JSON.stringify({ok: true, status: {version: 1, mode: "setup"}}));
      return;
    }
    if (request.method === "POST") {
      const chunks = [];
      for await (const chunk of request) chunks.push(chunk);
      posted = JSON.parse(Buffer.concat(chunks));
    }
    const config = posted ? {
      ...fixture, defaultRange: posted.config.defaultRange, watchlist: posted.config.watchlist,
      credentials: {...fixture.credentials, eodhdSet: false}
    } : fixture;
    response.end(JSON.stringify({ok: true, config}));
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  try {
    await page.command("Emulation.setDeviceMetricsOverride", {width: 390, height: 844, deviceScaleFactor: 1, mobile: true});
    await page.command("Page.navigate", {url: "http://127.0.0.1:" + server.address().port + "/?transport=ap"});
    await page.wait("document.querySelector('#overview')?.children.length === 7");
    await page.wait("byId('bear-mark').complete && byId('bear-mark').naturalWidth > 0");
    assert.equal(await page.evaluate("byId('bear-mark').src.startsWith('data:image/png;')"), true);
    assert.equal(await page.evaluate("document.documentElement.scrollWidth <= window.innerWidth"), true);
    assert.equal(await page.evaluate("byId('save').disabled"), true);

    await page.evaluate("byId('token').value = 'invalid'; byId('ap-form').requestSubmit()");
    await page.wait("byId('message').textContent.includes('Check the setup code')");
    await page.evaluate("byId('token').value = " + JSON.stringify(setupCode) + "; byId('ap-form').requestSubmit()");
    await page.wait("byId('connection-state').textContent === 'Connected over setup Wi-Fi'");
    assert.equal(await page.evaluate("byId('token').value"), "");
    assert.equal(await page.evaluate("byId('password').value"), "");
    assert.equal(await page.evaluate("byId('twelve-data').value"), "");
    assert.equal(await page.evaluate("byId('password-state').textContent"), "Saved on watch");

    const imported = "https://www.google.com/finance/quote/AMZ:FRA?hl=de, ABEC:FRA AMZ:XFRA\n" +
      "DAX:INDEXDB IBM:NYSE BTC/USD:AGG ETH-USD AAPL AMZ:ETR ABEC:STU DAX:XNAS OTHER:LON";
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
    assert.equal(await page.evaluate("byId('detail-name').textContent"), "DAX");
    assert.equal(await page.evaluate("document.querySelector('#detail-quote small.positive').textContent"), "+104.78");
    assert.equal(await page.evaluate("document.querySelector('#preview-ranges [aria-pressed=true]').textContent"), "1Y");
    assert.equal(await page.evaluate("document.querySelectorAll('#overview canvas').length"), 0);
    assert.equal(await page.evaluate("byId('overview').scrollHeight > byId('overview').clientHeight"), true);
    assert.equal(await page.evaluate("document.documentElement.style.getPropertyValue('--up')"), "#fff1c2");

    await page.evaluate("byId('clear-eodhd').click(); byId('settings').requestSubmit()");
    await page.wait("byId('message').textContent === 'Saved settings to the watch.'");
    assert.equal(posted.config.defaultRange, "1Y");
    assert.equal(posted.config.fields.absoluteChange, true);
    assert.deepEqual(posted.config.wifi, {ssid: fixture.wifi.ssid});
    assert.deepEqual(posted.config.credentials, {clearEodhd: true});
    assert.deepEqual(calls, [
      ["GET", "/api/status", false], ["GET", "/api/status", true],
      ["GET", "/api/config", true], ["POST", "/api/config", true]
    ]);

    await page.command("Emulation.clearDeviceMetricsOverride");
    await page.command("Emulation.setEmulatedMedia", {media: "print"});
    assert.equal(await page.evaluate("getComputedStyle(document.querySelector('.grid')).display"), "none");
    assert.notEqual(await page.evaluate("getComputedStyle(byId('quick-reference')).display"), "none");
    const {data} = await page.command("Page.printToPDF");
    assert.equal(Buffer.from(data, "base64").subarray(0, 5).toString(), "%PDF-");
    await page.command("Emulation.setEmulatedMedia", {media: ""});
  } finally {
    await new Promise(resolve => {
      server.close(resolve);
      server.closeAllConnections();
    });
  }
}

function installSerialMock(savedConfig) {
  window.serialRequests = [];
  let controller;
  const readable = new ReadableStream({start(stream) { controller = stream; }});
  const encoder = new TextEncoder();
  const writable = new WritableStream({
    write(bytes) {
      const line = new TextDecoder().decode(bytes);
      if (!line.startsWith("@JSON ") || !line.endsWith("\n")) throw new Error("Incorrect serial framing.");
      const {id, cmd, config} = JSON.parse(line.slice(6));
      window.serialRequests.push({id, cmd, config});
      const reply = cmd === "get_status" ? {id, ok: true, status: {version: 1, mode: "watch"}} :
        {id, ok: true, config: config ? {...savedConfig, defaultRange: config.defaultRange} : savedConfig};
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
    source: "(" + installSerialMock.toString() + ")(" + JSON.stringify(fixture) + ")"
  });
  await page.command("Page.navigate", {url: companion.href});
  await page.wait("location.protocol === 'file:' && document.querySelector('#overview')?.children.length === 7");
  await page.evaluate("byId('connect-usb').click()");
  await page.wait("byId('connection-state').textContent === 'Connected over USB'");
  await page.evaluate("byId('range').value = '3M'; byId('settings').requestSubmit()");
  await page.wait("byId('message').textContent === 'Saved settings to the watch.'");
  assert.deepEqual(await page.evaluate("serialRequests.map(job => [job.id, job.cmd])"), [
    [1, "get_status"], [2, "get_config"], [3, "set_config"]
  ]);
  assert.equal(await page.evaluate("serialRequests.at(-1).config.defaultRange"), "3M");
  await page.evaluate("byId('disconnect-usb').click()");
  await page.wait("byId('connection-state').textContent === 'Offline preview'");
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
  await verifyAP(page, await readFile(companion));
  console.log("PASS setup Wi-Fi, ordered import, mobile layout, interactive previews, and print");
  await verifySerial(page);
  console.log("PASS USB setup in watch mode, split serial replies, save, and disconnect");
  assert.deepEqual(page.exceptions, []);
} finally {
  page?.socket.close();
  browser.kill();
  await Promise.race([exited, delay(2500, undefined, {ref: false})]);
  browser.unref();
  await rm(profile, {recursive: true, force: true, maxRetries: 5, retryDelay: 150}).catch(() => {});
}
