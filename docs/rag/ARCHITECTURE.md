# Firmware and evaluator architecture

## Shared core and hardware authority

The target remains the Waveshare ESP32-S3-Matrix FH4R2 profile described in [BOARD_PROFILE.md](../hardware/BOARD_PROFILE.md). Toolchain, pins and physical corrections are unchanged. The ordinary target boots SceneRuntime; esp32s3_bringup retains its diagnostic runtime.

~~~mermaid
flowchart TD
  A["Board acquisition"] --> B["Motion and touch conditioning"]
  B --> C["Input accumulator"]
  D["Native or Wasm evaluator"] --> E["Normalized InputFrame"]
  C --> E
  E --> F["Model and scene policy"]
  F --> G["Shared dynamics"]
  G --> H["World and organism state"]
  H --> I["Scene presentation"]
  I --> J["Central output limiter"]
  J --> K["RGB hardware or evaluator view"]
~~~

Model, scene policy, dynamics, input conditioner/accumulator, scheduler, renderer, presentation and limiter contain no Arduino/GPIO dependencies. Acquisition never owns simulation rules. The evaluator invokes the same C++ modules through normalized inputs.

## Fixed state and bounded work

World is a fixed 16×16 array of eight-byte cells. Material IDs 0–11 retain their meanings; registry 2 appends sand, brine, crystal, ice, gel, root, mycelium, algae, biofilm and wax.

Model owns PCG32, tick, work budgets and future-affecting scene state. New ecology uses four 256-byte fields and at most eight differentiated organisms. Moss Garden keeps its original three-slot mite array. Material scenes keep finite source/thermal reserves. Storage does not grow with scene age.

The 15-logical-cell-per-material cap is a composition policy, not a literal LED count: projection and fractional markers can illuminate neighboring LEDs. Array bounds provide containment. Authored obstacles such as Density Tumbler's open vial are permitted; no outer containment ring is introduced. Tests preserve zero Wall mass for the four accepted worlds and verify that all 28 physical perimeter LEDs remain available to content.

Product runtime budgets 12 events and 12 reactions per tick. Loops scan fixed fields/neighborhoods/tables or bounded organism arrays. New per-tick non-power-of-two artistic random choices use one multiply-high draw. The legacy PRNG sequence stays unchanged. Model/dynamics/ecology/presentation hot paths need no heap allocation or recursion. Host JSON/HTTP/Wasm-session allocations are outside firmware behavior.

## Scene policy and shared dynamics

The [catalogue](SCENES.md) contains 20 product scenes: four accepted, eight new material and eight new ecological worlds. Fixture IDs are excluded from cycling.

DynamicsEngine owns transport, density ordering, gas, heat, reactions and finite fire lifetime. Advanced mechanisms are enabled only for the eight new material scenes: material inertia/cohesion, granular relaxation, melting/freezing, brine deposition/dissolution, gas escape and finite flame contact with fuel. Constants are stylized simulation units.

MaterialScene arranges geometry, sources, sinks and environmental heat without duplicating fluid transport. EcologyScene owns nutrient/moisture/activity/maturity fields, connected tissue, finite resources, organisms and damage/recovery, while shared dynamics transports the surrounding materials. See [ECOLOGY.md](ECOLOGY.md).

## Scheduling and input delivery

Deadlines target 5,000 us IMU polling, 16,667 us model ticks, 16,667 us rendering and 1,000,000 us telemetry. PeriodicDeadline advances a phase-preserving deadline and executes at most one action per poll. Missed periods are counted/skipped; no catch-up backlog accumulates.

MotionInterpreter keeps low-pass gravity separate from transient disturbance. InputAccumulator keeps newest continuous values and latches bounded tap/contact/noise events until consumed. Failed IMU reads do not renew validity. Motion older than 250 ms retains direction with zero confidence/kinetics; touch older than 150 ms becomes neutral. Before a valid sample, downward gravity is deterministic.

A successful I2C acquisition can timestamp its sample after loop start. Input consumption therefore uses a fresh post-acquisition clock, preventing false future-timestamp rejection. Resets clear pending events and presentation history. Hardware clock values never enter model state.

## Presentation and physical output

ProductView owns shared scene descriptions, settings and organism markers. ScenePresentation projects, applies bounded base-material persistence, adds crisp overlays and computes an output decision. Repeated rendering at one tick is idempotent.

Accepted scenes keep their exact coverage/exposure/legacy persistence settings. New scenes admit new material and energetic fronts immediately, while vacated pixels decay to black. Subpixel material projection remains an evaluator comparison; fractional organism markers use actual fixed-point state. Presentation never affects simulation hashes.

Firmware submits unscaled requested RGB to MatrixOutput, the sole physical limiter/driver gateway. The evaluator displays exact limited codes, avoiding double scaling. The accepted scalar allowance is 255, ordinary Beauty base shading remains <=127, and every physical frame fits 4096 dimensionless code-load units. Accounting uses the pinned driver's integer transform. See [RENDERING.md](RENDERING.md).

## Determinism and evidence

Original fixture hashes and the Moss schema 2 replay remain unchanged. Lava/Sodium/Oil advance from schema 4 to 5 because their formerly uncapped reaction products and direct ignition now obey the accepted population limit. Their transport, initialization and input conventions remain; no advanced physics is enabled. Legacy hash paths retain registry discriminator 1; new scenes use registry 2 plus explicit mechanism versions. Material reserves and every future-affecting ecology/organism field are hashed.

Model hashes are diagnostic identities. Replay additionally requires a SHA-256 fingerprint of shared source/header bytes, then reruns all inputs and compares the final model hash. Native/Wasm share source identity while recording toolchains separately.

Native scene timings use a monotonic host wall clock and include scheduling interruptions; the separate renderer microbenchmark records process CPU time. Wasm timings measure a browser/Node clock. Linker RAM/flash reports do not measure target free heap, stack headroom, sensor success, optical output or physical current. Serial telemetry exposes actual rates, timing maxima, skipped periods, freshness, load and causal scene counters for later owner-led characterization. No tool flashes hardware unattended; this delivery remains Draft / HOLD.
