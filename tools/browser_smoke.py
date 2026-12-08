#!/usr/bin/env python3
"""Exercise the actual evaluator UI in Chromium and retain screenshots plus a replay.

Optional qualification dependency: playwright==1.49.1. Install its browser with
`python -m playwright install chromium`. No connected user browser is used.
The default starts this checkout's native server. --html qualifies an offline Wasm file.
"""
from __future__ import annotations

import argparse
import json
import socket
import subprocess
import sys
import time
from pathlib import Path

from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--html", type=Path, help="Standalone offline evaluator to qualify")
    parser.add_argument("--output", type=Path, default=ROOT / ".build/browser-smoke")
    parser.add_argument("--executable", help="Optional Chromium executable instead of Playwright's shell")
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    process = None
    log = None
    checks = []
    errors = []
    network = []
    started = time.monotonic()
    report = {"schema": 1, "runtime": "WebAssembly" if args.html else "native",
              "checks": checks, "browser_errors": errors,
              "physical_observations": False}
    try:
        if args.html:
            url = args.html.resolve().as_uri()
        else:
            with socket.socket() as sock:
                sock.bind(("127.0.0.1", 0))
                port = sock.getsockname()[1]
            url = f"http://127.0.0.1:{port}"
            log = (output / "server.log").open("w")
            process = subprocess.Popen([sys.executable, str(ROOT / "tools/preview.py"),
                                        "--port", str(port)], stdout=log, stderr=subprocess.STDOUT)
            deadline = time.monotonic() + 60
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    raise RuntimeError("Native server failed; inspect server.log")
                with socket.socket() as probe:
                    if probe.connect_ex(("127.0.0.1", port)) == 0:
                        break
                time.sleep(.05)
            else:
                raise RuntimeError("Native server did not start")

        with sync_playwright() as playwright:
            browser = playwright.chromium.launch(headless=True, executable_path=args.executable,
                                                 args=["--no-sandbox", "--disable-dev-shm-usage"])
            report["browser"] = browser.version
            context = browser.new_context(viewport={"width": 1440, "height": 1200},
                                          device_scale_factor=1, accept_downloads=True)

            def route_request(route):
                address = route.request.url
                if address.startswith(("file:", "data:", "blob:")) or (
                        not args.html and address.startswith(url + "/")):
                    route.continue_()
                else:
                    network.append(address)
                    route.abort()

            context.route("**/*", route_request)
            page = context.new_page()
            page.on("pageerror", lambda error: errors.append(str(error)))
            page.goto(url, wait_until="load", timeout=60000)
            page.wait_for_function("typeof state !== 'undefined' && state && !busy", timeout=60000)
            if page.locator("#play").inner_text() == "Pause":
                page.locator("#play").click()
            page.wait_for_function("!busy && !playing")
            assert page.locator("#scene option").count() == 20
            report["core_fingerprint"] = page.locator("#fingerprint").inner_text()
            checks.append("Loaded all 20 scenes in the actual browser UI")

            def settle(tick=None):
                page.wait_for_function("!busy")
                if tick is not None:
                    page.wait_for_function("wanted => !busy && state.tick === wanted", arg=tick)

            def select_scene(scene):
                page.locator("#scene").select_option(str(scene))
                page.wait_for_function("wanted => !busy && state.scene === wanted && state.tick === 0",
                                       arg=scene)

            def seed(value):
                page.locator("#seed").fill(str(value))
                page.locator("#seed").press("Tab")
                page.wait_for_function("wanted => !busy && state.seed === wanted && state.tick === 0",
                                       arg=str(value))

            select_scene(15)
            seed(2**53 + 1)
            initial_hash = page.locator("#hash").inner_text()
            page.locator("#step").click()
            settle(1)
            page.locator("#step60").click()
            settle(61)
            page.locator("#reset").click()
            settle(0)
            assert page.locator("#hash").inner_text() == initial_hash
            checks.append("Lossless seed above 2^53, exact +1/+60 stepping and same-seed reset")

            modes = page.locator("#compare option").evaluate_all("items => items.map(x => x.value)")
            for mode in modes:
                page.locator("#compare").select_option(mode)
                assert page.locator("#comparison").evaluate("canvas => canvas.toDataURL().length") > 1000
            checks.append(f"Selected and painted all {len(modes)} comparison modes")

            for scene in range(2, 22):
                select_scene(scene)
                page.locator("#step").click()
                settle(1)
                assert page.evaluate("state.valid")
                assert page.evaluate("state.stats.frame_load <= 4096")
            checks.append("Switched through every scene with valid state and limited output")

            select_scene(13)
            seed(2026)
            page.locator("#record").click()
            page.wait_for_function("recording")
            if page.locator("#play").inner_text() == "Pause":
                page.locator("#play").click()
            settle()
            for control in ("shake", "tap", "combo"):
                before = page.evaluate("state.tick")
                page.locator("#" + control).click()
                page.locator("#step").click()
                settle(before + 1)
            pad = page.locator("#tilt").bounding_box()
            page.mouse.click(pad["x"] + pad["width"] * .8, pad["y"] + pad["height"] * .5)
            before = page.evaluate("state.tick")
            page.locator("#step").click()
            settle(before + 1)
            page.locator("#touch-position").evaluate("element => {element.value='.75'; element.dispatchEvent(new Event('input', {bubbles:true}));}")
            page.locator("#play").click()
            touch = page.locator("#touch").bounding_box()
            page.mouse.move(touch["x"] + touch["width"] / 2, touch["y"] + touch["height"] / 2)
            page.mouse.down()
            page.wait_for_timeout(180)
            page.mouse.up()
            page.locator("#play").click()
            settle()
            page.locator("#record").click()
            with page.expect_download() as saved:
                page.locator("#export").click()
            trace_path = output / "browser-replay.json"
            saved.value.save_as(trace_path)
            trace = json.loads(trace_path.read_text())
            assert trace["frames"] and len(trace["frames"]) <= 36000
            for field in ("shake", "tap", "combo_event", "touch"):
                assert any(frame[field] == 1 for frame in trace["frames"]), field
            assert any(frame["gravity_x"] > .9 for frame in trace["frames"])
            assert any(frame["touch_position"] == .75 and frame["touch"] for frame in trace["frames"])
            checks.append("Recorded real pointer/button tilt, shake, tap, pinch and held coarse touch")
            page.locator("#next").click()
            settle(0)
            page.locator("#import").set_input_files(trace_path)
            page.wait_for_function("document.getElementById('record-status').textContent.startsWith('Verified')",
                                   timeout=60000)
            assert page.locator("#hash").inner_text() == trace["final_hash"]
            report["replay_ticks"] = len(trace["frames"])
            report["replay_final_hash"] = trace["final_hash"]
            checks.append("Downloaded then imported a replay; final model hash verified in the UI")

            seed(2**64 - 1)
            prior_scene = page.evaluate("state.scene")
            page.locator("#next").click()
            page.wait_for_function("!busy && state.seed === '0' && state.tick === 0")
            assert page.evaluate("state.scene") == (2 if prior_scene == 21 else prior_scene + 1)
            checks.append("Long-BOOT equivalent advanced exactly one scene and wrapped uint64 seed")

            select_scene(15)
            seed(1)
            page.locator("#down").click()
            for tick in (60, 120, 180):
                page.locator("#step60").click()
                settle(tick)
            page.locator("#compare").select_option("motion")
            page.locator("#internal-mode").select_option("nutrient")
            page.screenshot(path=str(output / "evaluator-desktop.png"), full_page=True)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            page.set_viewport_size({"width": 390, "height": 844})
            page.screenshot(path=str(output / "evaluator-mobile.png"), full_page=True)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            checks.append("Desktop and narrow viewport screenshots; no horizontal page overflow")
            assert not errors, errors
            assert not network, network
            checks.append("No browser JavaScript errors or external network requests")
            report["passed"] = True
            context.close()
            browser.close()
    except Exception as error:
        report["passed"] = False
        report["failure"] = str(error)
        raise
    finally:
        if process:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        if log:
            log.close()
        report["wall_seconds"] = round(time.monotonic() - started, 3)
        report["blocked_external_requests"] = network
        (output / "browser-report.json").write_text(json.dumps(report, indent=2) + "\n")
        print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
