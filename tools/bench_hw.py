"""Run hardware serial QA and record timing summaries from the fixture build."""

import argparse
import base64
import json
import statistics
import struct
import time
import zlib
from pathlib import Path

import serial


class Watch:
    def __init__(self, connection):
        self.connection = connection
        self.sequence = 1

    def command(self, command, **extra):
        ident = self.sequence
        self.sequence += 1
        packet = {"id": ident, "cmd": command, **extra}
        frame = ("@JSON " + json.dumps(packet, separators=(",", ":")) + "\n").encode("ascii")
        retry = command in ("get_status", "get_config") or (
            command == "qa" and extra.get("step") in (
                "status", "range", "cursor", "bench_reset", "raise", "ack", "capture", "capture_chunk"
            )
        )
        for attempt in range(2 if retry else 1):
            if attempt:
                self.connection.write(b"\n")
            self.connection.write(frame)
            self.connection.flush()
            until = time.monotonic() + (2 if retry else 4)
            while time.monotonic() < until:
                line = self.connection.readline()
                if not line.startswith(b"@JSON "):
                    continue
                try:
                    decoded = json.loads(line[6:])
                except json.JSONDecodeError:
                    continue
                if decoded.get("id") != ident:
                    continue
                if not decoded.get("ok"):
                    raise RuntimeError(decoded.get("error", "command failed"))
                time.sleep(.025)
                return decoded
        raise TimeoutError(f"No device response for {command} {extra.get('step', '')}")

    def step(self, name, **extra):
        return self.command("qa", step=name, **extra)["qa"]


def expect(condition, description):
    if not condition:
        raise AssertionError(description)
    print(f"PASS {description}", flush=True)


def wait_for_opening_view(watch):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        state = watch.step("status")
        if not state.get("starting"):
            return state
        time.sleep(.05)
    raise TimeoutError("QA startup screen did not finish")


def verify_usb_framing(watch, palette):
    alternate = "classic" if palette == "alternate" else "alternate"
    requests = []
    for suffix in (b" {}", b"trailing diagnostic", b"\x00"):
        ident = 9000 + len(requests)
        command = {"id": ident, "cmd": "set_config", "config": {"palette": alternate}}
        requests.append(b"@JSON " + json.dumps(command).encode("ascii") + suffix + b"\n")

    command = {"id": 9003, "cmd": "set_config", "config": {"palette": alternate}}
    frame = b"@JSON " + json.dumps(command).encode("ascii")
    requests.append(frame.replace(b"set_config", b"set_\rconfig") + b"\n")
    requests.append(frame.replace(b"9003", b"9004") + b" " * 4100 + b"\n")
    for request in requests:
        watch.connection.write(request)
        watch.connection.flush()
        time.sleep(.06)

    watch.connection.write(b'@JSON \t{"id":9010,\r')
    watch.connection.flush()
    time.sleep(.05)
    watch.connection.write(b'"cmd":"get_config"} \r\n@JSON {"id":9011,"cmd":"get_status"}\n')
    watch.connection.flush()
    replies = {}
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        frame = watch.connection.readline()
        if not frame.startswith(b"@JSON "):
            continue
        try:
            reply = json.loads(frame[6:])
        except json.JSONDecodeError:
            continue
        ident = reply.get("id")
        if isinstance(ident, int) and 9000 <= ident <= 9011:
            replies[ident] = reply
        if 9010 in replies and 9011 in replies:
            break

    expect(not any(9000 <= ident <= 9004 for ident in replies), "malformed and oversized USB writes are rejected")
    expect(replies.get(9010, {}).get("ok") and replies[9010]["config"]["palette"] == palette,
           "split USB frame with CRLF succeeds and rejected writes leave settings intact")
    expect(replies.get(9011, {}).get("ok"), "a following USB frame succeeds without a retry")


def run_suite(watch, rounds):
    saved = watch.command("get_config")["config"]
    try:
        boot = wait_for_opening_view(watch)
        print("DEVICE", json.dumps({k: boot[k] for k in ("panelWidth", "panelHeight", "imu", "battery", "heapFree")}))
        expect(boot["panelWidth"] in (466, 468) and boot["panelHeight"] == boot["panelWidth"],
               "AMOLED geometry from hardware driver")
        expect(boot["imu"], "BMI270 detected")
        expect(not watch.command("get_status")["status"].get("password"), "status avoids password fields")
        verify_usb_framing(watch, saved["palette"])
        watch.step("raise")
        if watch.step("status")["screen"] != "chart":
            watch.step("left")
        daily_only = boot.get("dailyChartOnly", False)
        before = watch.step("range", value=0 if daily_only else 1)
        advanced = watch.step("right")
        expect(advanced["symbol"] != before["symbol"] and advanced["range"] == ("1D" if daily_only else "1W"),
               "logical Right preserves range and advances")
        expect(watch.step("left")["screen"] == "ticker", "logical Left toggles Ticker")
        watch.step("swipe")
        expect(watch.step("row", value=0)["screen"] == "chart", "ticker scroll and row selection")
        expect(watch.step("up")["alarm"], "rise activates replay and haptic scheduler")
        expect(not watch.step("ack")["alarm"], "alarm acknowledgment cancels rise")
        expect(watch.step("down")["alarm"], "drop activates replay and haptic scheduler")
        expect(not watch.step("ack")["alarm"], "alarm acknowledgment cancels drop")
        alternate = watch.command("set_config", config={"palette": "alternate"})["config"]
        expect(alternate["palette"] == "alternate", "setup publishes changed palette")
        expect(watch.command("get_config")["config"]["palette"] == "alternate", "read-back matches NVS save")
        expect("password" not in alternate["wifi"] and
               {"twelveData", "eodhd", "alpacaKey", "alpacaSecret"}.isdisjoint(alternate["credentials"]),
               "settings response masks credentials")

        expected = watch.step("range", value=0 if daily_only else 2)
        time.sleep(1.5)
        watch.step("reboot")
        time.sleep(2.5)
        if watch.connection.is_open:
            watch.connection.close()
        for attempt in range(12):
            try:
                watch.connection.open()
                break
            except serial.SerialException:
                if attempt == 11:
                    raise
                time.sleep(.4)
        restored = wait_for_opening_view(watch)
        expect(restored["palette"] == "alternate", "palette persists through an ESP32 restart")
        expect(restored["symbol"] == expected["symbol"] and restored["range"] == expected["range"],
               "symbol and range persist through an ESP32 restart")

        watch.step("hotspot_on")
        time.sleep(.5)
        expect(watch.step("status")["hotspot"], "physical ESP32 access point starts")
        expect(watch.command("get_status")["status"]["mode"] == "setup", "setup status is available over USB")
        watch.step("hotspot_off")
        time.sleep(.4)
        expect(not watch.step("status")["hotspot"], "physical ESP32 access point stops")

        results = {False: [], True: []}
        for _ in range(rounds):
            for cache in (False, True):
                watch.step("raise")
                watch.step("range", value=0 if daily_only else 3)
                watch.step("cursor", value=0)
                time.sleep(.06)
                watch.step("bench_reset", cache=cache)
                for index in range(1, 31):
                    state = watch.step("cursor", value=index * 2)
                    chart_range = "1D" if daily_only else "1Y"
                    if state["screen"] != "chart" or state["hotspot"] or state["alarm"] or state["range"] != chart_range:
                        raise AssertionError("The chart benchmark was interrupted. Leave the watch idle and retry.")
                    time.sleep(.025)
                time.sleep(.12)
                metrics = watch.step("status")
                expect(metrics["drawCount"] >= 30 and metrics["flushAvgUs"] > 0,
                       "chart benchmark recorded at least 30 draws and a panel flush")
                timing = {k: metrics[k] for k in ("drawAvgUs", "drawMaxUs", "drawCount",
                                                  "loopAvgUs", "flushAvgUs", "fps", "heapMin")}
                results[cache].append(timing)
                print("ROUND", json.dumps({"cached": cache, **timing}), flush=True)
        for cache, timings in results.items():
            if timings:
                median = {key: statistics.median(row[key] for row in timings) for key in timings[0]}
                print("MEDIAN", json.dumps({"cached": cache, **median}), flush=True)
        watch.step("bench_reset", cache=True)
        watch.step("raise")
        time.sleep(21)
        expect(watch.step("status")["dimmed"], "device loop enters dim standby after inactivity")
        expect(not watch.step("raise")["dimmed"], "simulated motion input restores device display state")
    finally:
        settings = {"palette": saved["palette"], "upColor": saved["upColor"], "downColor": saved["downColor"]}
        watch.command("set_config", config=settings)


def capture_screenshot(watch, destination):
    metadata = watch.step("capture")
    width, height, size, chunk = (metadata[key] for key in ("width", "height", "bytes", "chunkBytes"))
    pixels = bytearray()
    try:
        if width <= 0 or height <= 0 or size != 2 * width * height or chunk <= 0:
            raise RuntimeError("Invalid display frame dimensions")
        for offset in range(0, size, chunk):
            response = watch.step("capture_chunk", offset=offset)
            block = base64.b64decode(response["data"], validate=True)
            if response["offset"] != offset or len(block) != min(chunk, size - offset):
                raise RuntimeError("Incomplete display frame")
            pixels.extend(block)
    finally:
        watch.step("release_capture")

    # Check pixel centers against the same circular mask used by qa_native.ps1.
    radius_squared = min(width, height) ** 2
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        start = 2 * y * width
        dy = 2 * y + 1 - height
        for x, (pixel,) in enumerate(struct.iter_unpack("<H", pixels[start:start + 2 * width])):
            dx = 2 * x + 1 - width
            if dx * dx + dy * dy > radius_squared:
                rows.extend((0, 0, 0, 0))
                continue
            red = (pixel >> 11) & 31
            green = (pixel >> 5) & 63
            blue = pixel & 31
            rows.extend(((red << 3) | (red >> 2), (green << 2) | (green >> 4),
                         (blue << 3) | (blue >> 2), 255))

    def png_chunk(kind, data):
        content = kind + data
        return struct.pack(">I", len(data)) + content + struct.pack(">I", zlib.crc32(content))

    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    destination.write_bytes(b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", header) +
                            png_chunk(b"IDAT", zlib.compress(rows)) + png_chunk(b"IEND", b""))
    print(f"Saved {width} × {height} display capture to {destination}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--rounds", type=int, default=3)
    operations = parser.add_mutually_exclusive_group()
    operations.add_argument("--production-smoke", action="store_true")
    operations.add_argument("--screenshot", type=Path, help="Save a round PNG from live QA firmware")
    options = parser.parse_args()
    with serial.Serial(options.port, 115200, timeout=.25) as connection:
        time.sleep(.8)
        connection.reset_input_buffer()
        watch = Watch(connection)
        if options.screenshot:
            capture_screenshot(watch, options.screenshot)
        elif options.production_smoke:
            status = watch.command("get_status")["status"]
            expect(status["version"] == 1 and status["mode"] == "watch", "production image boots and responds over USB")
            config = watch.command("get_config")["config"]
            expect(bool(config["watchlist"]), "production settings include a watchlist")
            try:
                watch.step("status")
            except RuntimeError as error:
                expect(str(error) == "unknown_command", "production image excludes QA commands")
            else:
                raise AssertionError("Production image enabled QA commands")
        else:
            run_suite(watch, options.rounds)


if __name__ == "__main__":
    main()
