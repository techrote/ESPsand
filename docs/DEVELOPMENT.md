# Development, evaluation and verification

The CI reference host is Linux with Python 3.11. PlatformIO Core **6.1.18**, Espressif32 **6.10.0**, native platform **1.2.1**, clang-format **18.1.8** and Adafruit NeoPixel **1.15.5** remain pinned. The Arduino framework package selected by that platform is the existing 3.20017 series. Preserve the Waveshare FH4R2 memory overrides.

## Setup and normal verification

Create and activate a Python virtual environment, then install:

~~~sh
python -m pip install -r requirements-dev.txt
python tools/ci.py
~~~

The entry point runs formatting, every native Unity suite, native evaluator/HTTP regressions, the esp32s3 product build and the esp32s3_bringup diagnostic build. It disables PlatformIO usage telemetry through the supported PLATFORMIO_SETTING_ENABLE_TELEMETRY=no setting; this changes development-tool reporting, not firmware behavior.

Individual checks:

~~~sh
python tools/format.py --check
python -m platformio test -e native
python tools/test_preview.py
python tools/test_build_receipt.py
python -m platformio run -e esp32s3
python -m platformio run -e esp32s3_bringup
~~~

For individual PlatformIO commands, set PLATFORMIO_SETTING_ENABLE_TELEMETRY=no in the shell when required by the execution environment. Use python tools/format.py --write to apply the pinned formatter. Core, tests and host probe sources compile with warnings treated as errors.

## Native interactive evaluator

The native evaluator requires Python and a C++17 compiler, g++ or clang++ (override with CXX). Its server/transport use the Python standard library:

~~~sh
python tools/preview.py
python tools/preview.py --port 8766
python tools/preview.py --build-only
~~~

The default server binds to 127.0.0.1:8765. It builds a source-fingerprinted shared library under .build/preview, loads the exact core with ctypes, and serves the interface. Immutable library filenames allow another source revision to build without overwriting an already loaded library. The local server exposes no filesystem or shell endpoint.

The controls provide scene/seed selection, same-seed reset, next-world advance, gravity pad, arrow-key tilt, shake/tap/pinch/held coarse touch, pause, exact +1/+60 ticks and quarter-speed through four-speed playback. The comparison view offers coverage, accepted legacy persistence, motion-aware persistence, experimental subpixel projection, pre-limiter codes and material/heat/mass diagnostics. Internal inspection exposes actual 16×16 cells and ecology nutrient/moisture/activity fields.

The IMU-unavailable checkbox supplies the logical post-timeout contract: last direction retained, zero confidence and neutral kinetics. It does not reproduce raw I2C acquisition, sensor noise or the timeout's elapsed-time transition. Separate pure input/scheduler tests and firmware telemetry cover those paths.

The server caps active sessions at 16, request bodies at 1 MiB and step chunks at 600 ticks. A malformed later input rejects its entire chunk before mutation. The UI releases the native session when leaving the page. Replay files contain source fingerprint, scene, string-encoded seed, ordered normalized inputs and final hash. The UI accepts at most 36,000 ticks per replay and rejects a different source fingerprint. Use seed strings above JavaScript's exact-integer range.

## Offline WebAssembly evaluator

CI produces a self-contained index.html with the same interface and C++ core. The build uses official Emscripten **3.1.74**, emsdk Git commit **3d6d8ee910466516a53e665b86458faa81dae9ba**, and binary release **c2655005234810c7c42e02a18e4696554abe0352**.

After installing and activating that official SDK:

~~~sh
python tools/build_wasm.py --output .build/wasm
python tools/test_wasm.py --build-dir .build/wasm --output .build/wasm/parity.json
~~~

The file embeds its Wasm module, CSS and JavaScript. The adapter transfers input and displays C++ output; it contains no replacement simulation. Fixed 16 MiB Wasm linear memory and a 256 KiB Wasm stack are browser-runtime choices, not ESP32 RAM requirements.

Parity covers all 20 scenes, seeds 1, 9007199254740993 and 18446744073709551615, ordered inputs, complete snapshot state and rendered alternatives. Timing fields are excluded because clocks/runtimes differ. The offline loader also executes with network disabled.

Optional actual Chromium UI qualification:

~~~sh
python -m pip install playwright==1.49.1
python -m playwright install --with-deps chromium
python tools/browser_smoke.py --output .build/browser-native
python tools/browser_smoke.py --html .build/wasm/index.html --output .build/browser-offline
~~~

These operate an isolated test browser, exercise input/stepping/scene/reset/replay controls, and retain desktop/narrow-screen captures and JSON evidence. They do not control a connected personal browser.

## Visual captures and experiments

Pillow is only needed for composing captures:

~~~sh
python -m pip install -r requirements-preview.txt
python tools/capture_preview.py --output .build/captures --ticks 0,60,180,600,1800 --pattern handling --animate
python tools/capture_preview.py --scene 13 --seed 7 --ticks 0,6,12,18,24,30 --pattern rest --output .build/ember-front
python tools/renderer_benchmark.py --output .build/renderer-benchmark.json
python tools/resolution_experiment.py --help
~~~

Capture JSON includes exact RGB arrays, hashes, seed, input pattern and source fingerprint. Image composition adds labels and LED circles without increasing output RGB values. Optional browser glow is a visualization aid, not a board optical model.

Ember's initial front needs event-near capture: six-tick spacing resolves a release coarse one-second snapshots can miss. Slow ecological development needs longer windows, resource fields and causal counters.

The resolution experiment compiles actual dynamics against temporary 8/16/32 dimension overlays. Its common area projector and controlled transport fixtures are experiments; production World and WorldRenderer remain unchanged. Fixed-population and matched-area comparisons answer different questions and are reported separately.

## Endurance and instrumented qualification

Run the product witness after committing core/runtime changes. It compiles immutable committed blobs, runs two independent Models and product presentations per case, and records every source hash alongside host timing and causal activity:

~~~sh
python tools/qualify_product.py --output .build/product-endurance
python tools/sanitizer_campaign.py --output .build/sanitizers
~~~

The default product campaign covers twenty scenes, hour-equivalent rest/handling runs and three adversarial burst seeds. It checks every tick's state, work and exact emitted RGB, with periodic complete replay hashes. The sanitizer campaign uses downloaded Unity sources from the ordinary native tests; it does not download dependencies. After firmware builds it can also record individual stack frames from the pinned Xtensa compiler. Neither host timings nor compiler frames are device measurements.

Module studies remain distinct: `tools/qualify_ecology.cpp` and `tools/material_probe.cpp` expose controlled fixtures and may use different budgets/presentation settings. [TESTING_AND_CI.md](rag/TESTING_AND_CI.md) explains scope and evidence boundaries.

## Firmware artifacts and provenance

After `tools/ci.py` succeeds on a clean tracked source tree:

~~~sh
python tools/package_firmware.py
~~~

The package includes both variants' application binaries, bootloaders, partition tables, ELF files, available map files, hardware profile and SHA-256 manifest. The manifest records source commit and Git tree and embeds the successful build receipt. Packaging verifies frozen binary bytes against that receipt and reads profiles from the immutable commit. It refuses modified source, changed binaries or a later commit without a matching rerun. CI checks out the PR head itself, so the manifest identifies the reviewed source rather than an incidental synthetic merge commit.

A package proves compilation. It does not establish a physical flash, target 60 Hz operation or a current/thermal soak.

## Owner-controlled upload and diagnostics

No automated qualification step uploads firmware. When the owner deliberately chooses a board and enumerated port:

~~~sh
python -m platformio run -e esp32s3 -t upload --upload-port YOUR_PORT
python -m platformio device monitor -e esp32s3 -p YOUR_PORT -b 115200
~~~

For isolated diagnostics, use esp32s3_bringup for both commands. Native USB may re-enumerate around reset; accepted historical observations include a transient Windows monitor error followed by normal reconnection. Preserve the 4 MB flash/quad PSRAM settings.

Product startup reports scene, seed, catalogue size, brightness request and sensor/touch availability. Common telemetry reports tick/hash, actual IMU/model/render rates, worst model/loop times, skipped ticks, stale-input flags and emitted load. Scene lines add material/ecology counters. These enable future device measurements; host microseconds remain separate.

The bringup target retains pixel sweep, primary colours, gravity and touch-characterization pages. Normal, full-panel primary and touch requests remain 24, 16 and 12 behind the central limiter. Its historical es003-dev label identifies that diagnostic runtime, not the product scene version.

BOOT thresholds remain <=600 ms short, >=800 ms long, no action between them. Product short resets the same seed; long advances one of 20 scenes. Bringup short/long reset/advance diagnostic pages.

## Physical authority and code boundaries

[BOARD_PROFILE.md](hardware/BOARD_PROFILE.md), [TOUCH_CHARACTERIZATION.md](hardware/TOUCH_CHARACTERIZATION.md) and [POWER_POLICY.md](hardware/POWER_POLICY.md) retain accepted evidence. GPIO14 RGB row-major output, SDA11/SCL12 at 0x6B, gravity transform x=-raw_y,y=raw_x, BOOT0 active-low and coarse GPIO1–7 edge sensing remain unchanged. Separate A/B touch inputs stay disabled.

The pure lib/espsand_core tree contains model, input, scheduling, presentation and limiter behavior without Arduino headers. Hardware acquisition/output lives in src/board. SceneRuntime orchestrates the product; DiagnosticRuntime isolates bringup. The host/Wasm serialization bridge is not compiled into firmware.
