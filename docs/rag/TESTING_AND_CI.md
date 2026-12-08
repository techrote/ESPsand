# Verification, CI and evidence

The same C++ simulation and presentation sources run in native qualification, the browser's compiled WebAssembly core and product firmware. Automated evidence covers deterministic behavior, bounded resources and emitted RGB codes. It does not establish physical LED appearance, sensor accuracy, electrical current or sustained ESP32-S3 timing.

## Required verification

Run `python tools/ci.py` after installing the pinned development dependencies. It preserves the established campaign and adds evaluator and artifact checks:

1. `tools/format.py --check` checks the repository's C/C++ formatting contract.
2. PlatformIO native Unity suites exercise foundation, board policy, touch, input delivery, scheduling, simulation, materials, ecology, output and product integration.
3. `tools/test_preview.py` exercises the shared-core bridge, all twenty scenes, full-range 64-bit seeds, input validation, atomic invalid replay rejection and HTTP session isolation.
4. `tools/test_build_receipt.py` checks that changed source or binaries cannot be relabelled as a verified firmware build, including mutations during packaging.
5. Both `esp32s3` and `esp32s3_bringup` compile with the retained pinned PlatformIO environments.
6. A build receipt records the source commit/tree, verification scope and hashes of the firmware binaries only after the required commands succeed and the source identity remains unchanged.

`tools/package_firmware.py` requires a matching clean-source receipt. It freezes and rechecks the recorded bytes, reads board/toolchain metadata from that immutable commit and writes an atomic archive with deterministic entry metadata. The receipt is embedded in the package. An old successful build cannot authorize binaries from a later source revision.

## Behavioral and boundary coverage

The original golden fixture and generic dynamics remain regression anchors. Accepted scene tests continue to cover finite fuel, reactions, tilt, direct spatial touch, moss growth and mites. Advanced material tests cover viscosity/inertia, buoyancy, thermal propagation, phase transitions, cohesive drops, granular slips, crystal growth/dissolution and bounded reactions. Ecology tests cover resource-seeking topology, nutrient depletion, differentiated organisms, predation, dormancy, recovery and long-horizon population bounds.

Product integration checks the twenty-scene catalogue, repeated cross-scene resets, presentation history isolation, heap-free hot paths and exact output limiting. Every product material is capped at fifteen logical cells; diagnostic fixtures are exempt. The original four worlds retain zero Wall cells. Authored internal obstacles are permitted in new scenes, while all twenty preserve the physical perimeter as available content space.

Input-delivery tests include invalid floating-point values, duplicate/out-of-order timestamps, stale sensor samples, stale pending impulse replacement, one-shot coalescing, a 10,000-sample burst and recovery. Scheduler tests cover long stalls and integer overflow without an unbounded catch-up loop. Host tests check the established gravity transform and button state machine; they do not substitute for a physical orientation check.

The output limiter is tested against the pinned driver's integer channel transform, including a case in which proportional accounting alone underestimates the emitted load. Every emitted frame must fit 4096 dimensionless RGB-code units. This is a software envelope, not a measured current rating.

## Long-running product witness

`python tools/qualify_product.py` compiles a clean committed source snapshot and records its exact source manifest. The default campaign runs:

- all twenty scenes for 216,000 ticks under rest and handling traces at the firmware seed;
- all twenty scenes for 10,000 ticks under input bursts at seeds 1, 9,007,199,254,740,993 and 18,446,744,073,709,551,615;
- two independent Models and two product presentations throughout every case.

Every tick checks model/material invariants, event/reaction limits, exact channel scaling, the aggregate output budget and equality of the two emitted frames. Canonical state hashes are compared periodically. The final quarter also records visible/world changes and causal activity counters, so a mature stable scene can be distinguished from a failed or dormant mechanism. There is no universal aesthetic score or requirement that every material keep reacting forever.

The first integrated campaign exposed reaction-created sixteenth Crust, Steam and Smoke cells in the three accepted energetic scenes. Its failing traces are retained as evidence. The correction enforces net product admission without enabling advanced physics in those scenes; finite fire can still expire when the Smoke population is full. Long-rest Lava may mature into a capped crust deposit, since its original rules do not dissolve crust.

## Memory-safety and stack evidence

`python tools/sanitizer_campaign.py` compiles selected actual Unity suites with AddressSanitizer, UndefinedBehaviorSanitizer and float-cast-overflow checks. It records compiler flags, compiled-input hashes, logs and the source identity. Leak detection is disabled only if the valid-program capability probe explicitly reports its ptrace incompatibility; that limitation remains in the report.

The same command records unsanitized individual function stack frames from the native compiler and, when already installed, the pinned Xtensa compiler. These are compiler observations for the recorded flags. They are not complete call-chain bounds, RTOS stack watermarks or target execution timing. No toolchain is downloaded implicitly by this campaign.

## Native and WebAssembly evaluator qualification

The native evaluator uses a compiled shared library. The standalone evaluator embeds a WebAssembly build from the same sources using the pinned official Emscripten SDK. `tools/test_wasm.py` compares complete native/Wasm snapshots, alternative projection frames and adversarial input behavior; JSON seed strings preserve the complete unsigned 64-bit range.

`tools/browser_smoke.py` exercises actual Chromium controls against both native and standalone evaluators. It records desktop/mobile screenshots, control and replay results, JavaScript errors and unexpected network requests. This is browser execution evidence, separate from simulation unit tests.

The GitHub workflow checks out the exact pull-request head rather than a synthetic merge revision. Its verification job runs the ordinary campaign, sanitizers, compiler stack study, native captures and firmware packaging. The separate offline job builds and compares WebAssembly, then runs both browser campaigns. Artifacts retain source identities and hashes; failed jobs may upload partial evidence and must not be described as passing deliveries.

## Visual evaluation

`tools/capture_preview.py` produces actual limited output-code sequences and a machine-readable report. Rest and handling traces answer different questions. Early event-near captures resolve short energetic fronts; longer sequences expose ecological growth, depletion and recovery. The capture tool's snapshots are not a replacement for the endurance witness's every-tick checks.

The accepted readability regressions remain: partial coverage is dimmer than a filled block, uniform liquid retains deterministic structure, and the original scenes avoid broad identical runs. New rendering choices are evaluated side by side on the same model state. Images are software renderings, without claims about measured optical response.

## Device qualification and delivery status

Use [BOARD_PROFILE.md](../hardware/BOARD_PROFILE.md), [POWER_POLICY.md](../hardware/POWER_POLICY.md), [INPUTS.md](INPUTS.md) and [RENDERING.md](RENDERING.md) as the current authorities. The accepted scalar allowance is 255 with ordinary base shading at or below 127 and a mandatory 4096-unit limiter; the obsolete provisional 32/255 scalar is not the current product setting.

Physical follow-up still requires the owner to inspect four-direction orientation, BOOT/touch behavior, optical contrast/persistence, sustained current/temperature, real frame timing, stack watermark and a multi-scene device soak. This mission does not flash a board or infer those results from compilation.

The mission delivery remains **Draft / HOLD**. Passing automated checks do not authorize merging or flashing. Exact final counts, source identities, artifact hashes, scene decisions and remaining limitations belong in the mission qualification report rather than an earlier historical CI total.
