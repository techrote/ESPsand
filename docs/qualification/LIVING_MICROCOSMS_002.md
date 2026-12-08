# ESPSAND — Living Microcosms Renaissance 002

**Disposition: Experimental / Draft / HOLD.** The integrated candidate contains twenty product scenes, a native evaluator and a standalone WebAssembly evaluator built from the firmware's C++ core. Both firmware variants compile. The corrected full-product endurance campaign passes all 100 cases. No hardware was flashed, and no new physical LED, IMU, electrical, thermal or target-timing observation is claimed.

This report records the frozen implementation and its qualification. The exact-source delivery remains [Draft PR #40](https://github.com/techrote/ESPsand/pull/40). Firmware and evaluator packages identify their own exact source commit; the PR's final checks and artifact manifests take precedence over an earlier checkpoint identifier.

## Starting point and preserved authority

Intake used accepted main `fd509bfdd3e1a84e9cf097635d3f25a98a345759`. It already contained four working scenes. The relevant merged work was inspected: PR #33 added Sodium-like + Water and Oil + Fire, #34 added Moss Garden and full-frame readability, #36 corrected structured diversity and coverage, and #38 established sparse populations, touch-local secondary actions and the accepted pseudo-HDR policy. An older foundation-only description was not treated as current implementation.

The initial baseline passed **98 native tests** and compiled both firmware environments. A working native C++ preview was established before the material/ecology expansion, then exercised for 10,000 ticks per accepted scene. Raw snapshots, build logs and their hashes are retained in [baseline evidence](../evidence/living-microcosms-002/baseline/README.md). Those exploratory host timings are not a paired performance comparison against the final campaign.

The Waveshare FH4R2 board profile remains authoritative: 4 MB flash, 2 MB PSRAM configuration, GPIO14 RGB output, accepted row-major matrix mapping, QMI8658C-class IMU on SDA11/SCL12 at 0x6B, and gravity mapping x=-raw_y, y=raw_x. BOOT remains GPIO0 active-low. GPIO1–7 retain the admitted coarse edge-contact/pinch-slider semantics; independent A/B touch buttons remain disabled. Wi-Fi and Bluetooth remain off.

PlatformIO Core 6.1.18, Espressif32 6.10.0, native platform 1.2.1, clang-format 18.1.8 and Adafruit NeoPixel 1.15.5 remain pinned. The Arduino package and FH4R2 overrides are retained. See [board authority](../hardware/BOARD_PROFILE.md), [power policy](../hardware/POWER_POLICY.md) and [development instructions](../DEVELOPMENT.md).

Exactly three specialist agents had substantial implementation ownership: advanced materials; living ecology; and presentation/input/performance. The parent built and integrated the evaluator, continuously merged their work, reviewed actual output, qualified the complete product, corrected integration defects, preserved source provenance and assembled the Draft PR.

## The retained anthology

All twenty scenes are retained. Sixteen are new mechanisms and authored worlds; four preserve the accepted identities and controls. The fixed 16×16 simulation is projected onto eight by eight physical LEDs. A scene's identity comes from its topology, timing, state transitions and intervention response, with palette supporting those differences.

| Scene | Characteristic evolution | Meaningful physical intervention |
| --- | --- | --- |
| Lava + Water | Hot flow meets water, leaves dark crust and bright steam; a mature deposit can limit later chemistry. | Tilt relocates fluids; coarse touch adds water; strong motion remixes crust under bounds. |
| Sodium-like + Water | Sparse pale drops produce finite energetic reactions, steam and impulse; accumulated products can mature at the cap. | Touch introduces water near the chosen X; combo admits a bounded reactive pair. |
| Oil + Fire | Fuel floats, burns, expires and enters quiet intervals before bounded refill or ignition. | Tilt redistributes fuel; touch ignites existing oil rather than painting arbitrary fire. |
| Moss Garden | Moisture-driven shoots support one initially active feeding mite in a retained bounded agent system. | Rain/contact alters moisture; disturbance scatters active mites; combo seeds bounded biomass. |
| Hydrothermal Vent | Local heat drives liquid/vapour and mineral changes around a fixed vent. | Cool water changes contact; tilt redirects fluid; combo increases bounded thermal drive. |
| Density Tumbler | Oil, water and slow gel settle into distinguishable layers inside an open vial. | Rotation and shake mix or spill the phases; they can reorder under shared density rules. |
| Fluorescent Vapour | Pale buoyant gas rises toward a cooler region, with condensation and finite smoke. | Cool droplets and thermal intervention change local plume behavior. |
| Crystal Geode | Brine deposits at existing mineral edges; wet contact can dissolve the structure. | Touch places fresh solvent beside a nearby crystal when space permits. |
| Granular Tide | Amber grains descend diagonally over stepped shelves while water moves through gaps. | Tilt and shake trigger redistribution and settling; touch adds water. |
| Thawing Spring | Suspended ice and a settled basin respond to alternating thermal patches. | Warm touch water induces local melt and subsequent re-formation. |
| Cohesive Drops | Slow magenta gel preserves neighbours while water moves more freely around it. | Strong disturbance breaks and redistributes clusters; added water changes contacts. |
| Ember Vein | Wax melts to fuel; a localized gold front consumes it and fades into finite smoke. | Touch/combo warms existing fuel; movement changes contact and front continuity. |
| Rainshadow | Moss islands alternate growth, dim dormancy and recovery under wet/dry conditions. | Local rain and bounded damage create a subsequent recovery problem. |
| Root Wells | Ochre connected roots seek resources and conduct moisture toward a green canopy. | Water changes the resource field; damage interrupts support and permits repair. |
| Mycelial Exchange | Pale filaments explore finite nutrients, share reserve and retire tips to permit turnover. | Moisture and damage alter which existing tips can extend. |
| Predator / Prey | Gold grazers consume actual teal algae while a coral hunter pursues them; recovery has resource and time requirements. | Disturbance separates organisms and feeding opportunities; rain changes the habitat. |
| Floating Colonies | Cyan organisms gather, separate, rise when fed and seek wet resources when hungry. | Tilt redistributes water; disturbance scatters the group; contact supplies moisture. |
| Lichen Mutualism | Green phototrophs and pale fungus have reciprocal carbon/mineral dependencies. | Hydration and damage change the balance of exchange and growth. |
| Spore Succession | Violet mobile spores settle, spend resources to germinate, mature and release later generations. | Movement changes dispersal and landing opportunities; moisture changes germination. |
| Metabolic Reef | Connected magenta biofilm propagates resource-consuming excitation and passes through a refractory interval. | Local feeding/excitation can trigger a subsequent travelling response. |

The complete [scene specification](../rag/SCENES.md) records source/sink behavior, bounds and control mappings. These are deliberately stylized local rules. Temperature, viscosity, metabolic resources and reaction constants are simulation units; no calibrated CFD, chemistry or biological accuracy is claimed.

### Decisions made from rendered output

Density Tumbler needed a stable authored open vial to retain enough vertical separation for three sparse liquid identities. A dissolving mineral vessel was unsuitable because the solvent erased the structure. The retained vial uses fourteen Wall cells inside the world and does not restore an outer containment ring.

Crystal Geode's growth was constrained by brine maturity and existing seeds so a newly deposited crystal cannot propagate a whole row within one update. Its description now promises mineral edges, not resolved branching that sixty-four LEDs cannot reliably show.

Thawing Spring's thermal patches reach both initial suspended ice and settled material. Ember's finite front needed local fuel attachment and event-near capture. Six-tick sampling reveals a gold release that coarse one-second snapshots can miss. Reef has a subtler real magenta/ivory activity progression; its colour change comes from physiological state.

Root Wells, Mycelial Exchange, floating colonies and the lichen/spore scenes retain different spatial organization in the actual output. Under the handling trace, mobile liquids collect toward the current gravity-facing edge while rooted structures remain anchored. Resting Geode and settled grains can be visually quiet. The delivery does not characterize every mature scene as continuous whole-screen growth.

## Shared mechanisms and resource limits

Advanced materials use the common DynamicsEngine with explicit opt-in physics: separate mobility/inertia, neighbour-dependent cohesion, density swaps, granular slips, bounded heat exchange, phase transitions, mineral deposition/dissolution, finite gases and localized combustion. Scene modules arrange limited sources, sinks and heat patches. They do not implement separate JavaScript or scene-local fluid solvers.

The eight ecologies use four fixed 256-byte fields for nutrient, moisture, activity and maturity, plus at most eight differentiated Q8 organisms. Root conduction, filament extension, grazing, hunting, cohesion/separation, reciprocal exchange, spores and excitation have different state and eligibility rules. Carbon and mineral reserves are bounded. Dormancy and recovery depend on resources and elapsed state, not an independent visual oscillator.

Every product material has a ceiling of **15 logical cells**. This is a composition limit, not a count of illuminated LEDs: projection, fractional markers and temporal persistence can affect neighbouring LEDs. The World remains 256 fixed cells of eight bytes. Product work budgets allow at most twelve discrete events and twelve reactions per tick. Fixed grid/field scans are separately bounded intrinsic work; the budgets are not a claim that every loop iteration is one of those events.

Core model/dynamics/ecology/presentation paths require no heap allocation or recursive reaction queue. New per-tick artistic choices use fixed-draw selection. The original PRNG API and fixture behavior remain unchanged. Hardware acquisition stays behind the existing driver interfaces; hostable input delivery, scheduling and simulation contain no Arduino dependency.

## Defects exposed by sustained qualification

Long-horizon ecology tests exposed two misleadingly healthy short-run behaviors. Algae maintenance could consume nutrients at the growth rate even when tissue was already full, starving later grazing. A dormant recovery gate required more resource than the actual wake operation consumed, preventing sustainable cycling. Maintenance uptake and resource-qualified recovery were corrected, then exercised across four seeds for 100,000 ticks per ecology. Predation/starvation recovery, dormancy hysteresis and bounded scatter remain explicit state.

The first complete product witness found **fourteen failures** in retained chemistry scenes. A scene-owned source respected the fifteen-cell cap, but shared reactions could create a sixteenth Crust, Steam or Smoke cell. Direct Oil ignition could also create excess Fire outside the reaction engine. The previous Model invariant did not expose all these failures, so short captures could report valid state while the composition policy was violated.

The correction separates population admission from advanced physics. Shared reactions check their net products against remaining capacity; direct ignition checks Fire capacity. Finite Fire still expires when Smoke is full, dissipating that volatile cell with an explicit diagnostic. No unrelated solid material is deleted after the fact to disguise overflow. Model invariants now check every product material; generic diagnostic fixtures remain exempt.

Lava/Sodium/Oil advance explicitly from scene schema 4 to **5**. Moss remains schema 2, advanced dynamics/material scenes remain 2/2, and new ecology is schema 2. The original golden fixture is unchanged. In the before/after full witness, all **85 cases outside the three chemistry scenes retained their final Model hashes**. The formerly passing Lava-rest case changes its hash because its scene version changes. The retained failing CSV and unchanged harness make this correction reviewable.

The fix has a visible long-term consequence: Lava and Sodium can mature into capped product populations with no further late chemistry while fluid transport continues. Their accepted rules do not dissolve all accumulated crust or vent all gas indefinitely. This is documented as a mature bounded state. Hydrothermal Vent and the new phase/ecology worlds provide continuing cycles; the older scenes are not advertised as perpetual chemical systems.

Input qualification also caught stale strong impulses being revived by a later weak event. Pending values now expire before a fresh acquisition is merged. Packaging tests reproduced changes to source or firmware after initial validation; packages now freeze and verify exact bytes, use immutable source profiles and publish atomically.

## Perception and physical interaction

ProductView and ScenePresentation are shared by firmware, native evaluation and WebAssembly. Coverage preserves the distinction between a partially occupied logical block and a filled one. Material/thermal shading and limited structural contrast remain deterministic. Accepted scenes retain their established exposure and legacy persistence. New scenes admit fresh material identities and energetic fronts immediately while vacated ordinary pixels decay.

Organism overlays use actual fixed-point position and state, with sparse active accents and quieter dormancy. Subpixel material projection remains an evaluator comparison option rather than an unqualified shipping default. Rendering does not draw randomness or change Model state.

The accepted ordinary **base shading** range remains at or below 127 per channel; sparse energetic/agent accents can use 128–255. Preserved legacy persistence can briefly carry an earlier energetic code into a block whose base material has become ordinary. Every physical frame still passes the aggregate limiter.

The limiter now matches the pinned NeoPixel driver's integer arithmetic: scalar 255 leaves a channel unchanged; other scalars use `channel * (brightness + 1) >> 8`. A concrete adversarial frame had a proportional estimate of 4095 but an actual integer-scaled sum of 4232. The corrected decision enforces both the estimate and the exact emitted sum, within **4096 dimensionless code-load units**, using bounded correction. Those units are not measured milliamps.

Short BOOT resets the same seed; long BOOT advances one scene and increments the unsigned 64-bit seed. Motion and touch never select a scene. The admitted coarse slider supplies a secondary material/event near its selected X after physics, making the immediate placement visible before the next transport step. Occupancy, cadence, reserves and budgets can defer an intervention.

InputAccumulator retains current motion and latches one-shot tap/contact events until consumed. Motion and touch have separate stale policies; failed sensor polls do not renew a valid timestamp. Firmware consumes using a fresh clock after acquisition, avoiding a successful I2C sample being misclassified as future-dated. PeriodicDeadline preserves phase and allows at most one action per poll, with no unbounded catch-up after a stall.

Requested periods remain 5,000 µs for IMU acquisition, 16,667 µs each for simulation and presentation, and one second for telemetry. These are configured periods, not measured target rates. [Input documentation](../rag/INPUTS.md) and [rendering documentation](../rag/RENDERING.md) explain the retained conventions.

## Executable evaluator and visual evidence

The native evaluator compiles the firmware core as a shared library and serves a local browser interface. The standalone HTML embeds the same core compiled with pinned Emscripten 3.1.74. JavaScript supplies controls and drawing; it does not recreate the simulation.

Both interfaces provide enlarged LEDs, internal cells and ecological resource fields, real-time gravity control, shake/tap/coarse-touch simulation, scene selection, full-range string-encoded seeds, exact stepping, pause and adjustable playback. Comparison views include coverage, legacy persistence, motion persistence, subpixel projection, pre-limiter RGB and diagnostic material/heat/mass modes. Replay records every logical input, the seed and source fingerprint, then checks its final Model hash.

The native transport limits sessions, body sizes and per-request work. It validates a complete trace chunk before advancing, so a malformed later input cannot partially mutate the world. Replay is capped at 36,000 ticks. The simulated unavailable-IMU control supplies the post-timeout logical contract. The checkbox does not exercise raw acquisition or the elapsed timeout. Pure input tests cover freshness transitions; minimal-bringup diagnostics support owner-run sensor/noise checks.

Canonical captures use shipping seed **3842011143**: twenty scenes under rest and handling at ticks 0, 60, 180, 600 and 1800, and an independent mature-rest run at ticks 0, 3600 and **216000**. The latter reproduced every final Model hash in the separate endurance witness. Ember and Reef event-near strips use seed **7** and finer spacing. Actual native RGB arrays, source fingerprints and capture metadata accompany the images.

![Actual native handling anthology](../evidence/living-microcosms-002/product/anthology-handling.png)

![Event-near Ember front](../evidence/living-microcosms-002/product/ember-front.png)

The standalone visual delivery includes 42 sampled GIFs covering rest, handling and the two short event captures. Mature-rest evidence consists of stills/strips and recorded RGB snapshots; CI's capture artifact contains the handling sequences. Still images and GIFs use actual limited RGB codes. They are not photographs or a calibrated optical model; optional browser glow is only a viewing aid. See the [capture manifest](../evidence/living-microcosms-002/product/manifest.json) and [mature replay comparison](../evidence/living-microcosms-002/product/mature-capture-replay.json).

## Qualification results

The frozen core was qualified at local commit `bc90f9021020dbf4e813ec6723a89080aa4733c5`, published as an identical Git tree at remote commit `eebe1bc9a443e182c1bfdf634b48677aacd414d8`. [CI run 48137167036](https://github.com/techrote/ESPsand/actions/runs/48137167036) passed both jobs. Later documentation/evidence commits preserve the compiled core/runtime blobs; final exact-head CI and package identities are linked from the PR.

| Campaign | Observed result | Scope |
| --- | --- | --- |
| Formatting | 100 C/C++ source files accepted | Pinned clang-format contract |
| Native Unity | **187/187 passed** | All eighteen suites, including original regressions |
| Native evaluator/HTTP | **6/6 passed** | Scenes, seeds, exact steps, malformed input, atomic replay and session bounds |
| Artifact provenance | **6/6 passed** | Changed binaries/source, mid-package races and stable successful archive bytes |
| Instrumented core | **92/92 passed** | Address/undefined/float-cast sanitizers; LeakSanitizer available and enabled in CI |
| Full product endurance | **100/100 passed** | 9.24 million primary ticks and paired replay: **18.48 million executed Model/presentation updates** |
| Replay checkpoints | **36,260 matched** | Initial/periodic/final canonical hashes; paired RGB checked every tick |
| Material module longevity | **3,456,000 updates passed** | Eight modules × rest/handling × 216,000 ticks; distinct controlled settings |
| Ecology module sweep | **3,200,000 updates passed** | Eight ecologies × four seeds × 100,000 ticks, including late activity |
| Native/Wasm parity | **Zero mismatches** | 60 cases, 21,600 ticks, 360 complete snapshots, 2,160 projection frames, 34 adversarial checks |
| Actual Chromium UI | **9 checks passed for each interface** | Native and standalone file, desktop and narrow viewports, controls/replay, no JS errors or external requests |
| Original coverage semantics | **16,000 comparisons equal** | Generated legacy-material worlds × four render modes, including RGB and renderer statistics |
| Firmware | **Both variants built** | Ordinary product and minimal bringup, pinned toolchain |

The 100-case product campaign uses twenty hour-equivalent rest runs, twenty hour-equivalent handling runs, and sixty 10,000-tick burst runs at seeds 1, 2^53+1 and UINT64_MAX. Both Models and both complete product presentations execute every tick. Every tick checks state/material bounds, work budgets, exact emitted RGB, aggregate load and paired frame equality. No case stopped early or failed.

The maximum observed product population was fifteen cells per material, maximum occupied cells sixty, and maximum event/reaction use twelve each. Exact emitted load reached **4096**, never exceeding it. Model hashes were compared before and after presentation at replay checkpoints. The harness is byte-identical between the failing and passing campaigns.

Late activity is recorded separately from frame change. During the last 54,000 ticks of resting cases, Hydrothermal recorded 5,821 phase changes; Thawing Spring 2,848; Ember 299 reactions and 999 phase changes. Rainshadow recorded 183 growth events and 67 awakenings. Root Wells had 81 growth events and 101,825 resource units taken up. Predator / Prey recorded 4,191 feeds and 345 predations; Floating Colonies 19,994 feeds; Lichen 116,100 exchanges; Spore Succession 300 birth/germination events; Reef 4,129 activations. These are causal counters, not a synthetic aesthetic score. Geode had only two late phase changes while fluid continued moving, consistent with its mature visual structure. Retained Moss Garden had no late new growth in these traces; the new ecologies provide the sustained resource and organism cycles.

The first before-fix campaign and the final passing campaign remain together under [full-product qualification report](PRODUCT_ENDURANCE.md). The module campaigns are not silently relabelled as shipping-configuration tests; material fixture budgets/projection and their exact sources are recorded separately.

## Memory, execution cost and resolution choice

The native and Wasm Model occupies **3,416 bytes**, compared with 2,200 at intake. World remains **2,048 bytes** and Cell eight bytes. The ecology state is 1,148 bytes. A ScenePresentation is 544 bytes and its result 424 bytes on the measured host. World is contained within Model; these are not independent allocations. The native evaluator's 7,400-byte preview instance includes multiple comparison presenters and host-only output state; it is not firmware Model storage.

| Firmware environment | Linked static RAM | Application flash usage | Remaining by linker accounting |
| --- | ---: | ---: | --- |
| Product | 36,672 / 327,680 B (11.2%) | 485,081 / 1,310,720 B (37.0%) | 291,008 B RAM accounting; 825,639 B application partition |
| Bringup | 31,132 / 327,680 B (9.5%) | 408,429 / 1,310,720 B (31.2%) | 296,548 B RAM accounting; 902,291 B application partition |

These figures do not measure free heap after startup, PSRAM availability in a live device, task-stack headroom or actual current. Firmware BIN file sizes include image overhead and differ from the linker's flash-usage total.

The pinned Xtensa GCC 8.4.0 compiler produced stack reports for 192 core functions at the recorded -Os settings. Largest individual frames were WorldRenderer 1,568 B, DynamicsEngine 1,312 B, Model::step 640 B, ScenePresentation 576 B and ecological diffusion 544 B. No unbounded dynamic frame was reported. These are individual static compiler frames, not a complete call-chain bound or a measured RTOS watermark.

Full-product host timing used a monotonic wall clock. Case-level Model medians ranged **9.080–26.433 µs** and complete presentation medians **3.595–11.390 µs**. The largest case-level 99th percentiles were 353.395 µs and 114.433 µs respectively. Raw maxima were much larger: **2,586,808.540 µs** for a Model sample and **1,985,285.713 µs** for a presentation sample. Those intervals retain shared-host interruptions; the campaign did not isolate their individual causes. They are preserved in the CSV and cannot establish ESP32 worst-case execution time.

The separate interleaved renderer microbenchmark uses process CPU time and excludes simulation, persistence, overlays, limiting and LED transmission. Its final results are mixed:

| Raw-renderer fixture | Baseline µs | Current coverage µs | Observed time change |
| --- | ---: | ---: | ---: |
| Dense water | 12.3188 | 9.5079 | −22.8% |
| Sparse water | 3.0010 | 3.0983 | +3.2% |
| Dense mixed | 9.2335 | 15.6775 | **+69.8%** |
| Single cell | 1.2539 | 1.1373 | −9.3% |

Both renderer bodies are compiled against the expanded registry. The dense mixed fixture fills all 256 cells with eleven legacy nonempty materials at 23–24 cells each, exceeding product admission and mixing every output block. Its slowdown is retained, not hidden behind faster uniform cases. Earlier runs of the unchanged renderer and benchmark measured a smaller mixed-case penalty; individual round timings were not retained, so no confidence interval or proved cause is asserted. Bounded work and successful compilation do not prove a 60 Hz target margin.

The resolution study actually compiled shared dynamics with temporary 8×8, 16×16 and 32×32 dimension overlays, separate fixed-population/matched-area arms, and fixed versus resolution-normalized update rates. Twelve variants ran 12,000 display frames each. A common experimental area projector made the comparison explicit; it was not presented as the production renderer. The ambient, nonreactive fluid fixture resets every 240 display frames. The normalized 30/60/120 Hz schedules match maximum travel across the world; thermal rates and per-step budgets are not continuum-scaled.

At normalized rates with the fixed fifteen-cell policy, 32×32 distributed too little visible material across the display while increasing World storage from 2,048 to 8,192 bytes. Matching area required sixty cells per fluid, outside the accepted composition policy, and more work. The inspected outputs did not justify that cost for this board. Shipping resolution remains **16×16**. The [resolution report](../evidence/living-microcosms-002/materials/resolution-report.json), captured frames and exact source bundle preserve the experiment and its limits.

## Reproduction and exact-source delivery

Start from the PR's reviewed head and follow [Development](../DEVELOPMENT.md):

~~~sh
python -m pip install -r requirements-dev.txt -r requirements-preview.txt
python tools/ci.py
python tools/preview.py
python tools/qualify_product.py --output .build/product-endurance
python tools/sanitizer_campaign.py --output .build/sanitizers
python tools/renderer_benchmark.py --output .build/renderer-benchmark.json
~~~

The evaluator is interactive; close it before continuing commands in the same terminal. The product witness requires committed core/runtime source and compiles immutable Git blobs. Capture commands, event-near examples, pinned Emscripten setup and actual browser qualification are documented separately. No build, test, capture or packaging command flashes hardware.

The source bundle in [evidence](../evidence/living-microcosms-002/source-provenance.json) retains local qualification identities that differ from connector-created remote commit identities. Before publication, the complete Git tree is checked for equality. The recorded qualified-checkpoint repository tree is `3d98ea20bc805a1eac0926ca9ed13f77d317c939`; the shared core fingerprint is `d7a5261b411b0f1559d5e6323ef4248c177094cc84dc56474613043334e53cd4`.

The firmware package contains both applications, bootloaders, partition tables, ELF files, maps, source profiles, manifest and build receipt. It requires a clean source matching the successful verification receipt and exact recorded binary bytes. The standalone evaluator embeds its own source/compiler metadata. Downloaded CI archives were SHA-256 checked, unpacked, and their firmware members independently rehashed against the manifest.

## Remaining owner-led qualification

The candidate is runnable and automatically qualified within the measured domains. Physical review remains necessary for LED contrast/glare/persistence, four-direction orientation, real touch sensitivity, sensor failure/recovery on the board, sustained frame timing and skipped periods, RTOS stack watermark, and USB current/temperature over a multi-scene soak.

The existing upload procedure is documented for an owner-selected board and port. It was not executed during this mission. The PR stays **Draft / HOLD**, with no merge or unattended flashing.
