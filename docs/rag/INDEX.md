# ESPsand RAG index

This directory is the reusable context pack for ESPsand implementation. Read this index first, then the documents required by the active task. [`AGENTS.md`](../../AGENTS.md) defines the repository execution contract; explicit current user instructions remain authoritative.

## Documents

- [`PRODUCT.md`](PRODUCT.md) — product goal, non-goals, interaction contract and success criteria.
- [`HARDWARE.md`](HARDWARE.md) — board capabilities, physical evidence, unresolved hardware questions and abstraction rules.
- [`ARCHITECTURE.md`](ARCHITECTURE.md) — firmware module boundaries, scheduling and deterministic-runtime rules.
- [`INPUTS.md`](INPUTS.md) — BOOT, IMU gravity/gestures and the admitted coarse capacitive interaction.
- [`SIMULATION.md`](SIMULATION.md) — fixed world/state, retained and advanced dynamics, resource ecology, determinism and work bounds.
- [`SCENES.md`](SCENES.md) — the complete 20-scene anthology, retained legacy behaviour, distinctive processes and physical interventions.
- [`MATERIAL_MICROCOSMS.md`](MATERIAL_MICROCOSMS.md) — advanced transport, finite phase/reaction fronts, authored sources and simulation-resolution experiments.
- [`ECOLOGY.md`](ECOLOGY.md) — eight living microcosms, finite resources, topology, dormancy, organism lifetimes and causal qualification.
- [`RENDERING.md`](RENDERING.md) — 16×16-to-8×8 projection, shared presentation, temporal effects and central brightness/load limits.
- [`TESTING_AND_CI.md`](TESTING_AND_CI.md) — host tests, firmware builds, deterministic traces, hardware gates and PR evidence.
- [`PLAN_REVIEW.md`](PLAN_REVIEW.md) — historical review of the initial concept before issue publication.
- [`ROADMAP.md`](ROADMAP.md) — historical serial implementation plan and issue dependency map; inspect accepted source before treating a planned item as missing.

The pinned developer workflow, native evaluator and artifact commands are in [`docs/DEVELOPMENT.md`](../DEVELOPMENT.md). Board pin/orientation authority and physical qualification records remain under [`docs/hardware/`](../hardware/BOARD_PROFILE.md); a new scene does not redefine them.

The current [Living Microcosms 002 report](../qualification/LIVING_MICROCOSMS_002.md) consolidates implementation, visual curation and measured qualification. The [product endurance report](../qualification/PRODUCT_ENDURANCE.md) preserves exact-source before/after evidence and timing limitations.

## Current implementation capsule

ESPsand targets the Waveshare ESP32-S3-Matrix: one onboard 8×8 RGB matrix, a QMI8658C-class six-axis IMU and one BOOT button. It runs locally from USB. The product catalogue contains four retained material/ecology scenes, eight advanced material worlds and eight resource-driven ecologies, all sharing the fixed native C++ core used by the host evaluator.

Short BOOT resets the current scene at the **same deterministic seed**. Long BOOT advances through the 20-scene cycle and increments the seed. Tilt changes gravity; shake, tap and swing disturb bounded state. The admitted coarse pinch-slider introduces a scene-specific secondary material/event near its selected X. Broad combo input is distinct; independent A/B touch zones are not supported. Touch remains optional and must degrade gracefully when unavailable/noisy.

The 16×16 logical world remains fixed, with a 15-cell cap per product material and bounded explicit organisms. Advanced material dynamics are opt-in; legacy scenes retain accepted physics and interaction corrections, with population admission now enforced for reaction products and direct ignition as well as scene sources. New ecology exposes substrate resources and real activity/lifetime state. The renderer uses motion, coverage, contrast and controlled persistence to make these small processes legible, with all final RGB behind the centralized load limiter.

The material and ecological rules are deliberately stylized, with uncalibrated simulation units. Host captures and benchmarks are software evidence, not claims of observed physical LEDs, IMU measurements, electrical current or target execution time. Hardware qualification and no-unattended-flashing boundaries remain explicit.

Networking, batteries, enclosures and multi-board topology remain future work. The evaluator is a development tool, not a runtime dependency for the device.

## Autonomous issue rule

An issue may reference this pack instead of restating every detail, but should identify required documents, scope, dependencies, acceptance criteria, validation and PR requirements. Inspect current main and accepted merged work before relying on an older foundation or roadmap statement. Preserve the board profile, pinned toolchain and physical corrections while resolving any documentation/source discrepancy in the proposed change.
