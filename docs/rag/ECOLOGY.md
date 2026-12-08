# Living microcosms ecology

The eight ecology scenes share the same fixed 16×16 `World`, transport/heat engine, normalized input contract and output limiter as the firmware's other scenes. Their biological state lives in `EcologyScene`, independently of GPIO, IMU drivers, the browser evaluator and presentation history.

These are open, deliberately stylized ecosystems. Rain, nutrient seeps and daylight provide explicit environmental inputs. Feeding, growth, excitation and evaporation consume or redistribute bounded stores. The model is intended to make resource dependence, damage and recovery legible on 64 LEDs; its units are not calibrated biological, chemical or hydrodynamic quantities.

## State and work bounds

`EcologyScene` contains four 256-byte fields: nutrient, moisture, activity and maturity. Activity means actual physiological uptake in ordinary biomass and actual excitation/refractory state in the metabolic reef. Maturity controls turnover and reproductive eligibility. A fixed eight-slot organism array stores Q8 position, integer velocity memory, age, energy, recovery cooldown, species and active/dormant state. Carbon and mineral reserves are independently capped at 1024 units.

The measured host layout is 1148 bytes for the scene/snapshot and 14 bytes per organism. The common cell remains 8 bytes and the world remains 2048 bytes. No ecology tick allocates heap memory. The native test also requires the scene to remain at or below 1280 bytes; target ABI/build results are reported separately by firmware qualification.

All non-empty materials remain below the accepted 16-cell presentation threshold: the shared scene cap is **15 logical cells per material**. Eight fixed organism slots are separate from material cells. Dormant cysts and spores still occupy slots; a dormant population is not silently counted as free capacity. Event budgets gate growth, reproduction, germination, predation and direct interventions. Fixed-grid scans, at most eight organisms and finite-neighbour loops bound the remaining intrinsic work.

Field diffusion runs every eight simulation ticks. Each right/down pair contributes an integer flux to a fixed scratch array; this transport is conservative before explicit sources, sinks and clamp limits. There is no iterative solver, dynamic work queue or recursive growth. Hot-path random starts use a power-of-two range; scatter uses one-draw multiply-high selection, so neither adds a rejection loop to the ecology tick. Nutrient sensing for filament extension has a Manhattan radius of three cells.

Ecology schema 2 includes recovery cooldowns, dormancy hysteresis and the revised resource-recovery contract. The scene hash explicitly serializes every future-affecting field, organism property, reserve and cooldown. It does not hash object padding, wall-clock time, display history or host UI state. `Model` separately hashes the world, PRNG, tick/configuration and scene discriminator.

## The eight scene mechanisms

| Scene | Characteristic evolution | Resource and lifetime control | Physical intervention |
| --- | --- | --- | --- |
| **Rainshadow** | Two moss islands grow around an irregular ridge and undergo wet/dry transitions. | A 256-phase environmental cycle alternates a rainy half with stronger evaporation. Anchors can remain dormant; leaf turnover creates room for regrowth. | Touch adds spatial rain. Shake damages at most two biomass cells per admitted disturbance. |
| **Root Wells** | A small green canopy develops a sparse ochre root network toward local moisture/nutrient opportunity, with gravity-biased extension. | Connected root/canopy tissue conducts absorbed moisture faster than bare substrate. Roots retain a dormant hydraulic skeleton; old terminal growth can retire. | Tilt changes extension preference and ordinary water transport. Rain changes the substrate; damage reduces active growth. |
| **Mycelial Exchange** | Pale fungal strands extend toward nearby nutrient stores rather than filling a rectangle. | One-neighbour extension favours filaments. Substrate uptake charges a shared carbon reserve; terminal senescence permits continued exploration at the material cap. | Rain and disturbance change which paths remain useful. The evaluator exposes the depleted nutrient field. |
| **Predator / Prey** | Gold grazers seek and consume teal algae while a red hunter pursues them. Grazers evade nearby hunters and turn along boundaries when cornered. | Feeding depletes biomass. Full algae reduce uptake to maintenance demand so dissolved nutrients remain available to resting grazers. Reproduction requires sufficient stored energy and a vacant fixed slot. Predated or starved organisms become dormant cysts, with a real recovery interval before resource/cue-dependent awakening. | Tilt changes habitat moisture. Shake visibly scatters organisms and damages their food. |
| **Floating Colonies** | Cyan colonies gather, separate at close range and drift against gravity while well fed. Hungry colonies steer back toward wet nutrient stores. | Feeding, daylight, energy loss and capped budding determine population. Dormant colonies settle instead of remaining permanently stranded at a dry surface. | Tilt changes group motion. Tap/shake disperses a group; touch adds moisture. |
| **Lichen Mutualism** | Green phototrophs and pale fungal growth form neighbouring patches. | Phototrophs generate carbon but cannot extract substrate minerals directly. Fungi extract minerals and consume shared carbon. Removing a partner changes the measurable exchange and growth. | Rain supports recovery; disturbance changes local resource demand and subsequent growth. |
| **Spore Succession** | A mobile spore band settles into moist nutrient-rich sites, establishing moss or fungal growth. Mature biomass later releases new spores. | Germination consumes 32 nutrient and 16 moisture units. Mature release spends biomass. Unsuccessful spores have a finite 1440-tick seed-bank lifetime and return a small nutrient store, freeing their slot. | Tilt changes settling direction. Shake lifts/disturbs spores; rain changes germination opportunity. |
| **Metabolic Reef** | A connected magenta biofilm carries a pale excitation front and then becomes refractory. | Excitation consumes local nutrient and moisture. Neighbours activate only from an excited neighbour or a resource-qualified anchor, and only after their own activity has decayed to zero. | A touch feeds/excites the nearest patch; a tap can initiate a resource-qualified local pulse. |

Carbon and mineral reserves are scene-level stores, not a claim of cell-resolved vascular or fungal transport. Root **moisture** conduction is explicitly restricted to connected biological neighbours. Nutrient seeps are fixed environmental features of the authored substrate, while free water continues to use the common gravity transport.

## Dormancy, recovery and readable timing

Ordinary biomass uses moisture hysteresis: active tissue remains active at 14 units or above; dormant tissue requires 28 units to reactivate. This prevents a cell near one threshold from alternating bright/dim every physiology tick. Dry tissue loses biomass; protected anchors and roots retain a small dormant remainder. Heat above the stylized damage threshold causes faster loss.

Predation imposes a 72-tick organism recovery period, while energy starvation imposes 120 ticks. A later slot therefore cannot be consumed and immediately wake again in the same iteration. After the cooldown, a grazer requires nearby food or at least 24 local nutrient units in wet substrate; the resource-based wake condition matches the 24-unit reactivation draw. A hunter requires a nearby active prey cue. These periods are simulation ticks, not measured target-device wall time.

Maturity, finite spore life, local depletion and leaf retirement prevent the cap from becoming a permanently full static display. A quiet scene is permitted, but the long-run regression requires actual late-run feeding, growth, turnover, exchange or excitation appropriate to each retained scene. Merely retaining coloured pixels does not pass that regression.

## Interaction contract

Hardware acquisition stays outside the ecology core. It consumes sanitized `InputFrame` values. Non-finite inputs become neutral through the same sanitizer used by `Model`.

The admitted bare-board slider remains coarse and pinch-gated. In ecology it adds water near the chosen X after the shared physics pass, so the direct placement is visible before the next tick transports it. The metabolic scene also feeds/excites its nearest existing biofilm patch. Broad combo contact hydrates and supplies nutrients to one existing weak colony; it does not add agents. Unsupported independent A/B touch zones are not introduced.

Strong motion has a 36-tick scene cooldown. A disturbance damages at most two biomass cells. Moving organisms receive a deterministic bounded displacement of at most 384 Q8 units (1.5 logical cells) per axis, avoiding walls, crust, lava and fire. This gives a readable response that a velocity-only perturbation did not provide. Spores additionally receive their existing bounded lift response. All disturbance state and PRNG use are replayable.

Short BOOT reset and long BOOT scene advance remain owned by the product runtime. Ecology itself never changes scenes because of touch or motion. Missing IMU/touch handling remains in the shared input/runtime layer.

## Rendering boundary

Biomass uses material identity plus actual uptake/excitation and dormant flags. Q8 organisms become bounded presentation markers; active hunter, grazer, colony and spore colours are distinct. Dormant markers are subdued. The renderer may smooth motion and reduce dormant brightness, but it cannot create resources, advance agents or consume PRNG.

All rendering remains behind the central output limiter. The 4096-unit aggregate load budget, physical orientation, board profile and admitted touch pins remain unchanged. Native RGB captures demonstrate software output and scene separation; they are not physical LED, current, temperature or IMU observations.

## Reproducible host qualification

Run the focused suite with the pinned development tools:

```text
python -m platformio test -e native -f test_ecology_scenes
```

The suite exercises fixed-seed duplicate replay across all eight kinds, full reinitialization after history, invalid kinds and NaN/Inf input, finite local nutrient consumption, gravity-dependent roots, connected-versus-severed root hydration, reciprocal lichen resource dependence, food-required grazing and predation, continuous Q8 motion, bounded visible scatter, spore turnover, connected refractory propagation, post-physics touch placement, zero event budgets, damage/recovery and sustained input bursts in eight orientations plus neutral gravity.

The long-run witness executes **20,000 ticks per ecology** with fixed seed 123, checks all state/material/budget invariants every tick and requires real activity in the final 10,000 ticks. At the nominal 60-Hz model rate this is about 333 seconds of simulated evolution per scene; the test does not claim 333 seconds of physical-board operation.

A controlled root fixture measures canopy moisture with and without a cut in the root path. It deliberately does not require the detached canopy to die: the model is an open rainy habitat and both leaves can reach the biomass ceiling through other moisture opportunities. The causal requirement is a measurable additional water supply through the intact path.

The complete repository campaign additionally retains legacy native tests, formatting, normal firmware compilation, minimal-bringup compilation, shared presentation/output-budget tests, evaluator replay and host performance measurements. Physical readability and sustained board behaviour remain explicit evaluation work on the actual device.

## Seed robustness and the long-horizon resource correction

A 20,000-tick aggregate activity gate initially missed a later failure: one Predator / Prey seed eventually left all eight organisms dormant at a wet lower edge. Its local nutrient values stabilized below the original wake threshold while algae continued growing elsewhere. Lowering the wake gate alone was insufficient for another seed, because already-full algae still removed nutrients at growth demand.

The correction has two causal parts. Resource-based awakening now requires the 24 units it draws, and algae at or above 200 biomass units take one maintenance nutrient unit per physiology pass instead of three growth units. Damaged or grazed algae resume the higher demand. Both corrections retain continuous organism state, the fixed population/material caps and the 72/120-tick recovery intervals.

A focused regression compares growing versus full algae and requires both finite uptake and more substrate remaining under full algae. Another executes seed 1 for 100,000 ticks and requires actual feeding, predation and awakening in every 10,000-tick window. This checks recovery repeatedly, including beyond the saturating 16-bit age boundary; permanent dormancy cannot pass just because early frames were active.

The standalone native witness in [`tools/qualify_ecology.cpp`](../../tools/qualify_ecology.cpp) runs the exact ecology and default shared dynamics with event/reaction budgets of eight. Build and run it from the repository root:

```sh
mkdir -p .build/ecology
c++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror \
  -Ilib/espsand_core/include tools/qualify_ecology.cpp \
  lib/espsand_core/src/ecology_scenes.cpp lib/espsand_core/src/dynamics.cpp \
  lib/espsand_core/src/world.cpp lib/espsand_core/src/input_frame.cpp \
  lib/espsand_core/src/prng.cpp -o .build/ecology/qualify_ecology
.build/ecology/qualify_ecology --ticks 100000 > .build/ecology/seed-sweep.csv
```

Its default seeds are 1, 123, 3842019337 and 18446744073709551615. Use repeated `--seed DECIMAL` arguments to replace them, and `--scene predator_prey` to reproduce one habitat. Each row records every-tick invariant success, scene-appropriate causal activity in the latter half of the run, explicit late-run counters, final agent counts and deterministic ecology/world/PRNG identities. It exits unsuccessfully if any scene stops its required activity or violates a bound. A 100,000-tick run represents about 27.8 minutes at the nominal 60-Hz model rate.

The measured CSV and source/compiler provenance are stored in [`docs/qualification/ecology-seed-sweep.csv`](../qualification/ecology-seed-sweep.csv) and its [metadata](../qualification/ecology-seed-sweep-metadata.json). The mean/max elapsed step columns measure only host core stepping, excluding invariant checks and CSV output. Host scheduling interruptions can inflate maxima; these are not ESP32 execution times or a worst-case target guarantee. Whole-model, renderer, sensor/runtime and firmware qualification remain separate integration gates.

On source checkpoint `5a18914`, the focused native suite passed **23/23 tests**, including the repeated 10,000-tick recovery windows. The standalone sweep passed all **32 runs**: 3.2 million ticks in total, with state, material and budget checks every tick. The four-seed range of actual events in ticks 50,000–100,000 was:

| Ecology | Measured late-run activity |
| --- | --- |
| Rainshadow | 165–172 growth events; 54–81 awakenings |
| Root Wells | 75 growth events; 94,200–94,203 nutrient units taken up |
| Mycelial Exchange | 174 growth events; 97,910–99,306 nutrient units taken up |
| Predator / Prey | 3,106–6,455 feeding events; 156–336 predations |
| Floating Colonies | 17,305–17,691 feeding events; 289,498–293,079 motion updates |
| Lichen Mutualism | 107,190 exchange events; 174 growth events |
| Spore Succession | 278 birth/germination events; 417 retirements/expirations |
| Metabolic Reef | 3,823 resource-qualified activations |
