# ESPsand — living microcosms

Twenty physically interactive material and ecological worlds for the **Waveshare ESP32-S3-Matrix**: a fixed 16×16 simulation projected onto sixty-four RGB LEDs. Tilt redirects water, grains and vapour; disturbances mix layers or damage colonies; coarse edge contact changes local resources. Persistent material and organism state, bounded interactions and explicit sources give each world a recognizable evolution.

This development branch is **experimental / Draft / HOLD**. Firmware, native evaluator and offline WebAssembly evaluator share the same C++ simulation and presentation code. Host qualification does not establish physical LED appearance, sensor sensitivity, target timing or sustained electrical limits.

The [mission report](docs/qualification/LIVING_MICROCOSMS_002.md) records the retained scenes, actual captures, source provenance, measured resource costs and full qualification results. The [100-case endurance report](docs/qualification/PRODUCT_ENDURANCE.md) includes both the population defect it exposed and the unchanged passing rerun.

## Explore the anthology

| Family | Worlds | Distinguishing processes |
| --- | --- | --- |
| Accepted material worlds | Lava + Water; Sodium-like + Water; Oil + Fire | Finite reactions, hot plumes, fuel consumption and bounded replenishment |
| Accepted garden | Moss Garden | Moisture-driven shoots and a small feeding grazer |
| New material worlds | Hydrothermal Vent; Density Tumbler; Fluorescent Vapour; Crystal Geode; Granular Tide; Thawing Spring; Cohesive Drops; Ember Vein | Density sorting, viscosity, inertia, buoyancy, deposition/dissolution, avalanches, phase changes and finite reactive fronts |
| New ecological worlds | Rainshadow; Root Wells; Mycelial Exchange; Predator / Prey; Floating Colonies; Lichen Mutualism; Spore Succession; Metabolic Reef | Resource gradients, connected growth, differentiated organisms, dormancy/recovery, reciprocal exchange, succession and refractory excitation |

See the [scene catalogue](docs/rag/SCENES.md) for each world's evolution and interventions, and the [ecology specification](docs/rag/ECOLOGY.md) for mechanisms and bounds. These are deliberately stylized systems; temperatures and material coefficients are simulation units.

## Physical controls

- **Short BOOT:** restart the current world at the same seed.
- **Long BOOT:** advance one world and increment the seed. Holding or releasing it does not produce extra changes.
- **Tilt:** change projected gravity. Primary orientation is USB up, LEDs facing you.
- **Shake / tap:** disturb material or organisms within scene budgets. Motion and touch never change scenes.
- **Bare-board edge pinch:** admitted common-mode contact and the pinch-gated coarse slider provide local interventions. Independent A/B touch buttons remain disabled.

The product works with BOOT and IMU when touch is unavailable. Networking is not required; Wi-Fi and Bluetooth remain off.

## Run the interactive evaluator

With Python and a C++17 compiler available:

~~~sh
python tools/preview.py
~~~

Open the printed local URL. The evaluator includes enlarged LED output, internal material/temperature/resource fields, a gravity pad, shake/tap/pinch/held-touch controls, all twenty scenes, exact stepping, playback speed, unsigned 64-bit seeds, replay export/import, diagnostics and side-by-side projection modes. Python serves the interface; the firmware C++ core executes every model tick and rendered frame.

The CI **offline-evaluator** artifact contains a standalone **index.html** built from the same C++ core as WebAssembly. Open it in a browser supporting WebAssembly and BigInt; that artifact needs no Python server. Build metadata and native/Wasm parity evidence accompany it. Use the artifact from the exact source head being reviewed.

For image sequences and reproducible commands, see [Development](docs/DEVELOPMENT.md). Captures show software output RGB values, not photographs or calibrated photometry.

## Build and verify

~~~sh
python -m pip install -r requirements-dev.txt
python tools/ci.py
~~~

The entry point checks pinned formatting, host-native unit tests, evaluator/replay boundaries, ordinary firmware and minimal-bringup firmware. CI also builds and qualifies the offline evaluator, exercises actual browser controls and packages exact-source compiled artifacts.

[Development](docs/DEVELOPMENT.md) documents individual commands, diagnostics, artifact provenance and the separate owner-controlled upload procedure. No build, test, capture or packaging command flashes a board.

## Hardware and output policy

[BOARD_PROFILE.md](docs/hardware/BOARD_PROFILE.md) remains the authority for the identified FH4R2 board, physical corrections and evidence status. The 4 MB flash / 2 MB PSRAM profile, RGB row-major ordering, GPIO assignments, IMU axis mapping and admitted touch channels are retained.

The accepted product policy permits scalar 255 for sparse highlights, keeps ordinary Beauty base shading at or below 127 and enforces **4096 dimensionless aggregate output-code units** on every physical frame. The limiter checks the exact integer scaling used by the pinned LED driver as well as its conservative estimate. These code-domain limits are not measured milliamps or a certified thermal rating. See [Rendering](docs/rag/RENDERING.md) and [Power policy](docs/hardware/POWER_POLICY.md).

## Implementation guide

Begin with the [RAG index](docs/rag/INDEX.md) and repository AGENTS.md. The [architecture](docs/rag/ARCHITECTURE.md) separates acquisition, input delivery, deterministic simulation, presentation and physical output. All product worlds use fixed storage and the accepted sparse population policy. A separate experiment compares actual 8×8, 16×16 and 32×32 shared dynamics; the shipping world remains 16×16.
