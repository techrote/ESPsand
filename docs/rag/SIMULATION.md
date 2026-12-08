# ESPsand simulation model

The firmware and native evaluator execute the same C++ world, dynamics, scene and presentation code. The product anthology contains 20 scenes: four retained scenes, eight advanced material worlds and eight new ecological systems. See [SCENES.md](SCENES.md) for the complete order and direct-control mappings.

All physical and biological rules below use deliberately stylized simulation units. Density ordering, cohesion, resource uptake, temperature and phase thresholds are visual/behavioural mechanisms, not measured material constants or quantitative chemistry/fluid mechanics.

## Fixed world and cell representation

The production world remains **16×16 logical cells**, stored as 256 fixed row-major entries. Its extent provides containment without a hidden perimeter wall. Explicit `Wall` and `Crust` remain valid obstacles where an authored interior structure or test fixture needs them. Every logical position remains addressable.

The common cell remains 8 bytes:

```text
MaterialId material
uint8      mass
int8       motion_x
int8       motion_y
int16      temperature
uint8      aux
uint8      flags
```

`World` occupies 2048 bytes. Access is bounds checked; totals expose per-material cell/mass counts and invalid-state diagnostics. Initialization, stepping and canonical state hashes use deterministic row-major storage.

The physical output remains 8×8. Projection is a separate layer: the original 2×2-block view remains available, while new presentation paths can distribute coverage and Q8 marker motion over neighbouring LEDs. Changing a projection does not change the simulation resolution. The 8/16/32 experiments in [MATERIAL_MICROCOSMS.md](MATERIAL_MICROCOSMS.md) are explicit host experiments; production dimensions stay fixed.

## Material registry and retained dynamics

The registry appends materials without renumbering accepted IDs:

| IDs | Materials |
| --- | --- |
| 0–11 | Empty, Wall, Crust, Water, Oil, Lava, Steam, Smoke, Fire, Sodium-like, Tracer, Moss |
| 12–16 | Sand, Brine, Crystal, Ice, Gel |
| 17–20 | Root, Mycelium, Algae, Biofilm |
| 21 | Wax |

`kMaterialDynamics` remains the generic authority for transport kind, stylized density, mobility, thermal behaviour, blocking, inertia, cohesion and granular identity. Scene names do not independently redefine these properties.

The accepted default `DynamicsEngine` remains responsible for gravity transport, density swaps, lateral relaxation, buoyant gas/fire, bounded motion disturbance, heat exchange, ambient loss, the centralized lava/water, sodium-like/water and oil/fire reactions, reaction impulses and finite fire-to-smoke lifetime.

Advanced physics is **opt-in**: `DynamicsConfig::advanced` defaults to false. The four physically tuned legacy scenes and the ecology module retain their original transport and thermal rules. A separate `enforce_population_limit` flag enables net product admission for all product scenes, preventing shared reactions or finite-fire expiry from creating a sixteenth material cell. Finite expired fire can leave as gas when Smoke is full; solids are never trimmed afterward. Default generic dynamics fixtures keep admission disabled. New material scenes explicitly enable the advanced path; there is no scene-local replacement fluid or chemistry solver.

## Opt-in advanced material mechanisms

The advanced path adds bounded mechanisms to the shared engine:

- **Motion memory and distinct mobility:** water, oil, lava, brine and gel carry different stylized inertia and flow rates. Gel's low mobility and strong neighbour cohesion preserve small clumps; stronger disturbance can release them.
- **Granular settling:** sand can descend or slip diagonally around obstacles, creating sparse slopes and avalanches instead of behaving as another liquid.
- **Gas lifetime and phase cycling:** steam/smoke move buoyantly; finite gas state and escape prevent permanent accumulation. Cool steam can condense to water.
- **Thermal phase transitions:** water boils/freezes, ice melts, cool lava becomes crust, wax melts into origin-tagged oil, sufficiently hot oil ignites, and cooled origin-tagged wax melt can solidify. Ordinary untagged oil does not become wax.
- **Mineral contact fronts:** brine exposure near existing crystal can deposit mineral; fresh-water contact can dissolve crystal back to brine. A fixed snapshot of material identities prevents newly formed crystal from propagating across a row through within-pass feedback.
- **Finite localized combustion:** fire lifetime, adjacent fuel and bounded shared thermal exchange govern fronts. Flame contact with wax transfers heat while the shared phase mechanism creates consumable liquid fuel.

Reaction/phase creation checks the configured per-material ceiling and consumes the reaction budget. Scene policies separately manage environmental heat and replacement sources. The thresholds, update order and measured host experiments are documented in [MATERIAL_MICROCOSMS.md](MATERIAL_MICROCOSMS.md).

## Sparse scene policy and environmental reserves

Product content retains `kProductMaterialCellLimit = 15`: at most fifteen logical cells of any non-empty material. `material_cell_count()` and `can_add_product_material()` supply common scene checks. Creation includes autonomous replenishment, direct touch, biological extension and advanced phase products.

This logical cap constrains material population and resting composition. It is not a literal promise that one material can illuminate only fifteen LEDs: coverage, markers and persistence can affect adjacent outputs. Diagnostic fixtures may deliberately use denser content; the product cap is a content rule rather than a universal material law.

The eight advanced material scenes carry only a kind discriminator, a source reserve capped at 4096 units and thermal charge capped at 1024. Their open environments replenish bounded reserve amounts; injection spends actual mass from the source reserve, and thermal interventions spend charge. Sources, drains and small thermal patches explain the authored environment while the common engine performs all resulting motion, contact, heat propagation and phase changes.

The four retained scenes keep their accepted mechanisms: sparse lava/water, sodium-like/water, finite oil/fire cycles, and moisture-gated moss with one initially active mite. Their fixed three-slot mite state remains part of deterministic future state. Touch does not create extra legacy mites.

## Ecology state and causality

The eight new ecologies share `EcologyScene`, whose measured host layout is 1148 bytes. It contains four 256-byte fields—nutrient, moisture, activity and maturity—and a fixed array of eight microorganisms. Each organism holds Q8 logical position, integer motion memory, age, energy, recovery ticks, species and active/dormant state. Carbon and mineral reserves are independently capped at 1024.

The fields are explicit model state, accessible to the evaluator rather than hidden decorative parameters. Pairwise substrate diffusion is conservative before authored seeps, rainfall, evaporation, uptake and clamp limits. Feeding consumes biomass or local nutrients. Growth and germination require local resources; maturity and retirement permit later replacement at the material cap.

The scene mechanisms are different: seasonal moss, connected root hydration, resource-seeking fungal strands, feeding/predation, cohesive floating colonies, reciprocal lichen exchange, finite spore succession and refractory biofilm excitation. [ECOLOGY.md](ECOLOGY.md) defines their exact rules and causal test fixtures.

Ordinary tissue has active/dormant moisture hysteresis. Predation and starvation impose distinct recovery periods, so a consumed later-slot organism cannot wake again in the same loop. Dormant organisms retain occupied slots. Age saturates rather than wrapping. The model is an open ecosystem with explicit rainfall/light/seeps; longevity is not presented as proof of a closed energy or mass balance.

No scene reads GPIOs, IMU registers, wall time or display history. Biological material identity, uptake, dormancy and excitation feed the renderer; the renderer cannot create a resource, move an organism or advance the PRNG.

## Determinism, lifecycle and tick ordering

`Model` owns the scene ID, exact 64-bit seed, PCG32, world, tick, work budgets and fixed scene state. There is no hidden entropy, `rand()`, timestamp-driven rule or browser-only simulation approximation.

The product order is the explicit 20-entry `kProductSceneOrder` in [`model.hpp`](../../lib/espsand_core/include/espsand/sim/model.hpp). IDs 0 and 1 remain diagnostic fixtures. Short BOOT resets the current scene at the same seed; long BOOT advances one catalogue entry and increments the deterministic seed. Initialization clears the corresponding future-affecting state; presentation history is reset separately by the runtime/evaluator.

The product tick retains the physical-tuning seam:

```text
sanitize InputFrame
reset event and reaction work counters
scene.before_dynamics(...)
DynamicsEngine::step(...)
scene.after_dynamics(...)
increment model tick
```

`before_dynamics` performs autonomous/lifecycle policy and non-direct events. Advanced material scenes pass their explicit advanced configuration; legacy and ecology scenes use retained physics with product population admission enabled.

`after_dynamics` performs direct spatial slider actions and the ecology combo intervention. A selected secondary material/event therefore exists near the touched X in the rendered model state before the next tick can move or react it. Cadence, site occupancy, resource availability, event limits and material caps can prevent an action. The created state then obeys the same ordinary dynamics/ecology rules as autonomous state.

Non-finite or out-of-range input is sanitized into the common normalized contract. Missing sensors are handled by the input/runtime layer. Simulation does not infer undocumented connections or introduce new gesture-to-scene-selection behaviour.

## Hash and schema boundaries

State hashing remains FNV-1a 64 over explicit canonical fields. It is a deterministic replay/regression identity, not cryptographic integrity. Numeric fields are serialized deliberately; object padding is excluded.

| Boundary | Current version / policy |
| --- | --- |
| Core state hash | 1 |
| Common cell | 1 |
| Generic retained dynamics | 1 |
| Material registry | 2; appended entries preserve original numeric IDs |
| Lava + Water / Sodium-like + Water / Oil + Fire | 5 / 5 / 5 |
| Moss Garden | 2 |
| Advanced dynamics / material scenes | 2 / 2 |
| Ecology scenes | 2 |

The original ES-004 golden fixture remains unchanged, and legacy scenes retain registry discriminator 1. Lava/Sodium/Oil schema 5 explicitly records the product-admission correction after endurance exposed overfull reaction products under schema 4; their hashes intentionally change. Moss remains schema 2. New scene hashes incorporate the expanded registry and the appropriate advanced/ecology schema. Ecology schema 2 records the added recovery state, hysteresis and resource-qualified wake correction after the initial pre-release schema-1 implementation; earlier evaluator snapshots should not be compared as if they were the same replay contract.

Ecology hashing includes every substrate field, organism property, reserve, phase and cooldown. `Model` also hashes the world, seed, PRNG state/sequence, tick, budgets and scene discriminator. Material scene hashes include their source reserve and thermal charge. Renderer exposure, RGB history, coverage errors and host UI state remain outside model hashes because they cannot affect future simulation.

## Work bounds and verification

Core hot paths use fixed arrays and finite loops; no heap allocation, recursive reaction processing or dynamic work queue is required for a model tick. Default event/reaction capacities are eight each and remain configurable. Budgets are distinct from fixed intrinsic grid work: a diffusion pass or finite organism scan still has bounded work even when it is not a discrete event.

Ecology scans at most 256 substrate sites and eight organism slots. Filament growth inspects a fixed Manhattan radius of three. Diffusion uses fixed integer scratch storage. Disturbance has a 36-tick cooldown and bounded displacement/damage. One-draw hot-path random selection avoids a rejection loop in new authored ecology/material choices. The accepted legacy PRNG interface remains unchanged.

The integrated product suite checks all 20 entries for unique cycling, deterministic reset after scene transitions, allocation-free model/presentation hot paths, invariant preservation and emitted RGB load. Dedicated dynamics and material suites exercise transport, phase/contact causality, reaction ceilings and long mixed-input replay. Ecology qualification includes resource removal, severed root paths, absent food, partner removal, refractory connectivity, invalid inputs, zero budgets, all orientations, sustained bursts and long-horizon causal activity across seeds.

The shared native evaluator is the inspection tool for actual rendered output and deterministic input traces. Host elapsed times include the execution environment and must be reported separately from ESP32-S3 measurements. Ordinary firmware and minimal-bringup builds remain required; neither compilation nor native RGB captures establish physical LED readability, electrical current, IMU correctness or sustained device timing. Board-profile and physical-tuning authorities remain unchanged.
