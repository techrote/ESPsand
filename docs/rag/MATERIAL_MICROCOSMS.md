# Material microcosms: mechanisms, curation and measured limits

The material anthology retains a 16×16 shared simulation projected onto 8×8 LEDs.
It adds eight scenes with different transport, phase and intervention histories,
rather than treating each LED as one independently animated pixel. The implementation
is deliberately stylized. Temperature, density, heat capacity, viscosity and source
reserves are dimensionless parameters, not calibrated physical quantities.

The production world remains 2,048 bytes: 256 cells of eight bytes each. New material
scene state adds six bytes for the kind, source reserve and thermal charge. No material
simulation update allocates on the heap. Host probes use vectors to retain timing
samples and files to retain evidence; those probe allocations are not firmware paths.

## Retained scenes and interventions

| Scene | Characteristic process | Local touch consequence | Meaning of handling |
| --- | --- | --- | --- |
| Hydrothermal Vent | Water meets a maintained hot vent; heat, condensation and finite gas escape produce a continuing open system. | Adds cool water near the selected X. | Tilt changes the plume/flow direction; disturbance mixes mobile material around static crust. |
| Density Tumbler | Sand, water, viscous gel and oil reorder within a narrow open vial. | Adds water near the selected X. | Tilt can spill the open vessel; shake mixes layers before density and different mobility separate them again. |
| Fluorescent Vapour | A heated lower patch and cooled upper patch sustain visible gas transport and condensation. | Adds a cool droplet. | Tilt redirects buoyancy; tap/shake supplies bounded stirring. “Fluorescent” is an artistic name, not a chemical fluorescence model. |
| Crystal Geode | Brine nucleates beside existing mineral seeds; sustained wet contact dissolves crystals back to brine. | Places solvent beside a nearby crystal when possible, then lets the contact-duration rule act. | Tilt changes where brine and solvent meet the elevated seeds. |
| Granular Tide | Grains descend diagonally from staggered shelves; a bounded source recirculates grains and water. | Adds water. | Tilt changes the downhill direction and releases avalanches; shake can loosen resting grains. |
| Thawing Spring | A moving warm/cold patch crosses the initial ice and the settled basin, producing repeated freeze/thaw transitions. | Adds warm water. | Tilt changes contact surfaces; the pinch event briefly heats the upper spring region. |
| Cohesive Drops | Slow magenta gel clusters share a stepped support with fast blue water and a little oil. | Adds water. | Gentle tilt shows slower descent and resistance to lateral separation; strong shaking breaks the cohesion hold. |
| Ember Vein | Solid wax melts into fuel, burns through a local contact front, then releases finite rising fire/smoke. | Heats existing nearby wax/oil, without creating a remote flame. | Tilt moves the melt; shake can detach an attached flame. Quiet refill periods separate releases. |

The ordinary slider action is applied after shared dynamics so its immediate effect
stays near the selected X. Placement searches are bounded, material populations stay
at or below 15 cells each, and unsuccessful actions do not exceed the fixed event
budget. Touch is not scene navigation. The existing board profile, touch admission,
orientation transform and BOOT interaction remain authoritative.

The Density vial uses 14 authored internal wall cells at X=4 and X=11, Y=9…15.
It is open above the walls. It is not a reserved external perimeter, and the four
legacy product scenes retain their accepted zero-wall layout. A dissolving crystal
vessel was unsuitable for this scene because water contact would erase the vessel.

Source: [material scene module](../../lib/espsand_core/src/material_scenes.cpp).

## Shared mechanisms and compatibility

Advanced transport and phases are opt-in through DynamicsConfig. Legacy scenes keep
their accepted physics with separate product-population admission enabled. Appended IDs
preserve all previous identities: Sand=12, Brine=13,
Crystal=14, Ice=15, Gel=16 and Wax=21; ecology owns Root/Mycelium/Algae/Biofilm=17…20.
The advanced dynamics and material scene schemas are version 2 after the visual
refinements. The original generic dynamics schema and fixture hashes are unchanged.
Lava/Sodium/Oil advance from scene schema 4 to 5 because the long-running witness
exposed overfull reaction products and direct ignition; the cap correction changes
those futures. Moss remains schema 2. No advanced physics is enabled in legacy scenes.

The advanced mechanisms are small, bounded local rules:

- **Mobility and inertia.** Independent deterministic mobility gates give water,
  oil and gel different movement rates. Short motion memory can carry a cell
  briefly after gravity changes, but an inertial step retains the decayed impulse
  instead of refreshing it.
- **Density ordering.** Sand 210 > Brine 136 > Water 120 > Gel 104 > Oil 80. Gel is
  more viscous than water and denser than oil; it is not denser than water.
- **Cohesion.** A proposed lateral move can be held when it would reduce the
  count of neighboring cells of the same material. Strong disturbance disables
  that hold. This is a surface-like visual effect, not a surface-tension solver.
- **Granular repose.** A supported grain requires a downhill diagonal vacancy.
  It cannot skate sideways across a flat bottom as a liquid can. Rotating gravity
  rotates the rule.
- **Thermal fronts.** Pairwise heat exchange writes a fixed delta array and
  applies it in a separate pass. Phase decisions use a snapshot of material
  identities, so a fresh crystal cannot cause an entire row to nucleate through
  iteration order in one step.
- **Separated phase thresholds.** Water freezes at or below −120 and ice melts
  at or above 40; water becomes steam at 320; mature cool steam condenses. Wax
  melts at 180, its marked oil can solidify below 70, and sufficiently hot oil
  ignites at 400. These values provide readable hysteresis in stylized units.
- **Finite combustion.** A flame blocked by wax can remain attached while
  thermal contact melts the fuel. A paired flame/fuel heat coupling transfers
  opposite heat deltas. The separate oil/fire reaction releases heat only while
  consuming fuel. Fire has a finite lifetime, smoke can escape, and handling
  can detach the flame.
- **Finite gas and cap-aware reactions.** Gas has a bounded lifetime and
  up-gravity escape. Products respect the per-material cap; a saturated product
  population defers a phase/reaction instead of overflowing storage.

There are no particle lists that grow at runtime. Transport/reaction claim maps,
the phase snapshot and heat deltas are fixed arrays sized to the world. Each source
choice consumes exactly one PRNG draw, including choices among 3, 9 or 12 positions.
This avoids a theoretically unbounded rejection loop in the new scene hot path;
the legacy PRNG API and legacy call sites are unchanged.

The environment is an open system with explicit sources and drains, not a mass-
conserving closed vessel. MaterialSceneState bounds source reserve at 4,096 and
thermal charge at 1,024. The source reserve recharges three mass units per update;
thermal charge recharges four. Actions consume those reserves and event budget.
The module statistics report injected and drained mass separately.

Mechanism source: [advanced dynamics](../../lib/espsand_core/src/dynamics.cpp) and
[material dynamics registry](../../lib/espsand_core/include/espsand/sim/dynamics.hpp).

## Visual curation and counterevidence

Rendered output drove several changes:

- A broad Density reservoir flattened its three fluids into one LED row.
  The open six-cell-wide interior now gives the layers several optical heights.
- Geode seeds placed along the bottom became a nearly continuous violet bar.
  Elevated seeds and aligned inlet columns preserve separate mineral structures.
- A flat sand floor left most grains in one quiet row. Staggered shelves plus
  reserve-balanced grain recirculation expose repeated diagonal descent.
- A fixed Thaw heater missed some initial ice and the later frozen basin.
  Warm patches now visit both heights, and drainage occurs only near the water
  population limit, preserving a continuing cycle.
- Disconnected diagonal wax cells did not support a thermal front. Contiguous
  wax columns and real finite flame contact now produce a staged release.
  Samples separated by 60 ticks missed that entire subsecond event; an event-near
  strip at ticks 0, 6, 12, 18, 24, 30 reveals the moving release and subsequent fade.

This evidence is native simulation output, not a photograph or measurement of the
physical LEDs. A bounded long-running state is not by itself proof of visual quality.
Density can settle and Geode can reach a quiet mineral shape; their purpose includes
observing the subsequent response to handling and solvent. The paired rest/handling
traces and near-event captures are therefore more informative than one final image.

## Actual 8×8, 16×16 and 32×32 dynamics experiment

The resolution runner builds the actual shared World, input and DynamicsEngine
sources three times. A temporary include overlay changes only the explicit world
width/height constants. The production header is checked afterward and remains
unchanged. This is an alternate-grid dynamics experiment, not a projection ablation.

Two population arms answer different questions:

- **Fixed cap:** 15 cells of each of water, oil and gel at every grid. Occupancy
  is 45/64, 45/256 and 45/1024. This preserves the admitted per-material population,
  while intentionally showing how its represented area changes.
- **Matched area:** round(15×N²/256), giving 4, 15 and 60 cells per fluid. This approximately
  preserves occupied area. The 32×32 arm deliberately exceeds the product's
  15-cell admission and is not a candidate firmware configuration.

Both use seed 7, 180 mass units per cell, ambient temperature and three disjoint
normalized quadrants. Locations are matched in distribution, not cell-for-cell.
Each run repeats a four-second trace: down, left tilt, a brief shake, right tilt,
then down. Each trace resets its initial fixture so the benchmark does not measure
only a permanently settled state.

The fixed schedule updates every grid at 60 Hz. The normalized-travel schedule uses
30/60/120 Hz at 8/16/32 so a one-cell step has the same maximum normalized travel
per second. Mobility probabilities, heat rules and per-step event budgets are not
a continuum discretization. The ambient transport fixture avoids thermal scaling
claims, and the study is not evidence of physically converged fluid mechanics.

For comparison, every grid uses the same native experimental projector: shared
inspect_cell colors, area averaging in code space and the real output limiter.
It is deliberately not the tuned production coverage/contrast projection. This
keeps projection treatment common while exposing coverage loss. It does not
constitute optical calibration.

Measured on clean source b5d1648533db56614d967941723dbb8004847571 with g++ -O2,
12 variants each ran 12,000 display frames. Every variant preserved material counts,
mass, state validity, work budgets and the 4,096 output code envelope.

| Grid | Population arm | Cells/fluid | Updates/s | Host step median / p99, µs | Mean output code sum | Mean lit LEDs |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 8×8 | Fixed cap | 15 | 30 | 10.468 / 166.545 | 4035.000 | 45.000 |
| 8×8 | Matched area | 4 | 30 | 5.938 / 97.255 | 1528.000 | 12.000 |
| 16×16 | Fixed cap | 15 | 60 | 20.596 / 146.428 | 1415.558 | 18.017 |
| 16×16 | Matched area | 15 | 60 | 20.333 / 151.158 | 1415.558 | 18.017 |
| 32×32 | Fixed cap | 15 | 120 | 38.834 / 310.718 | 342.800 | 10.292 |
| 32×32 | Matched area | 60 | 120 | 52.516 / 399.162 | 1405.858 | 20.296 |

These rows use normalized travel. The complete report also includes fixed 60 Hz.
Host wall-clock timings include scheduling noise; identical 16×16 population arms
produce identical deterministic output/counters but timing varies across runs.
They do not establish ESP32 execution time or a real-time deadline guarantee.

| Grid | World storage | Largest heat-delta array | Largest individual host compiler function frame |
| --- | ---: | ---: | ---: |
| 8×8 | 512B | 256B | 656B |
| 16×16 | 2048B | 1024B | 1424B |
| 32×32 | 8192B | 4096B | 4240B |

Compiler stack records are host g++ reports for individual functions, not complete
call-chain peaks and not ESP32 stack measurements.

The fixed-cap 32×32 captures lose considerable code-domain signal and settle toward
a thin faint band. Matched-area 32×32 recovers coverage by admitting four times as
many cells, but the observed 8×8 projection does not provide a compelling improvement
over 16×16 for this fixture. The 8×8 matched-area arm is visibly coarser, while its
fixed-cap arm is much denser and output-limited. These results support retaining
16×16 for this anthology. They do not prove 16×16 is universally optimal, nor rule out
a differently designed 32×32 simulation and projector with different constraints.

## Long-running module qualification

The direct material probe is a **module fixture**, not integrated ProductView.
It uses seed 7,60 nominal simulation updates/s, event and reaction budgets 8,
exposure 256, motion presentation with persistence 56, brightness 255 and the mandatory
4,096 aggregate output envelope. The product integration uses its own Model budget
and ProductView configuration, so canonical product captures are generated separately.

The completed rest and handling campaigns each ran all eight scenes for 216,000
updates: one hour of nominal simulation per scene and input mode, 3,456,000 module
updates total. Persisted CSV and every captured JSONL frame were read back, including
all final ticks, dimensions, population bounds and equality between captured RGB
channel sum and recorded emitted load. The last-window counters below cover the
final 3,600 updates, not startup activity.

### Repeated physical handling trace

| Scene | Occupied cells over hour | Transport moves in final minute | Phase changes in final minute | Changed emitted-code frames in final minute |
| --- | ---: | ---: | ---: | ---: |
| Hydrothermal | 20…55 | 34660 | 526 | 3600 |
| Density | 47…52 | 31547 | 0 | 3545 |
| Vapour | 18…42 | 39628 | 882 | 3600 |
| Geode | 21…45 | 34957 | 19 | 3590 |
| Granular Tide | 34…40 | 25670 | 0 | 3548 |
| Thaw | 20…35 | 27869 | 84 | 3594 |
| Cohesive Drops | 28…37 | 22646 | 0 | 3446 |
| Ember | 6…22 | 1660 | 71 | 1466 |

Every material stayed within 15 cells, event/reaction limits held and emitted code
sum stayed within 4,096 at every checked update. Geode accumulated 1,526 growth and
1,516 dissolution events under repeated intervention. Ember had fire present for
40,791 of 216,000 updates, with a peak of seven fire cells: it remained intermittent
rather than continuously bright.

### Constant downward gravity

| Scene | Occupied cells over hour | Transport moves in final minute | Phase changes in final minute | Changed emitted-code frames in final minute |
| --- | ---: | ---: | ---: | ---: |
| Hydrothermal | 20…52 | 35725 | 879 | 3600 |
| Density | 47…48 | 15923 | 0 | 3599 |
| Vapour | 18…33 | 44538 | 1530 | 3600 |
| Geode | 19…35 | 11914 | 0 | 3343 |
| Granular Tide | 34…40 | 11581 | 0 | 3007 |
| Thaw | 20…27 | 12555 | 193 | 3302 |
| Cohesive Drops | 28…28 | 17938 | 0 | 3589 |
| Ember | 6…22 | 1619 | 67 | 1453 |

The mature Geode stops changing crystal phase under this rest trace while water
continues to move. Its handling result demonstrates subsequent dissolution and
growth rather than requiring constant mineral flashing. At rest, Ember had fire
present for 34,010 updates, again with a peak of seven cells. Occupancy and frame
change counts describe activity; they are not a perceptual-quality score.

The complete module CSVs retain host wall-clock timings. Across the rest scenes,
step medians ranged from 12.151 to 26.098 µs and p99 from 122.904 to 197.418 µs.
Under handling, medians ranged from 9.643 to 14.716 µs and p99 from 85.083 to
464.876 µs. The largest individual measured step was 79,218.967 µs in this shared
host environment. That maximum is retained rather than substituted with a percentile;
these measurements cannot qualify a target-device scheduling deadline.

An earlier rest run lost files during host disk exhaustion and was excluded. The
retained rest run used the corrected probe, which fails on configuration, capture
or metrics write errors. An injected full-device write failure returned exit code 3
before simulation, and the complete rerun passed the subsequent readback validation.

Causal native tests separately check viscous descent, finite inertia, cohesion
release, granular support, thermal hysteresis, seed-dependent crystal growth,
wet-contact dissolution, finite gas, capped products and a finite wax flame front.
The material scene suite runs paired 7,200-update mixed-input replays for every
scene, local touch, invalid/non-finite input, zero-budget behavior, phase activity,
exact output limiting and fixed random-draw work.

Tests: [advanced materials](../../test/test_advanced_materials/test_main.cpp) and
[material scene anthology](../../test/test_material_scenes/test_main.cpp).

## Reproduction and evidence interpretation

From the repository root:

```sh
mkdir -p .build/material-rest .build/material-handling
g++ -O2 -std=c++17 -Wall -Wextra -Wpedantic -Werror \
  -Ilib/espsand_core/include tools/material_probe.cpp \
  lib/espsand_core/src/*.cpp -o .build/material_probe
.build/material_probe 216000 .build/material-rest
.build/material_probe 216000 .build/material-handling handling
python3 tools/resolution_experiment.py --frames 12000 --output .build/resolution-experiment
```

The module directories receive fixture-config.json, metrics.csv and native RGB
plus internal-material JSONL captures. No JavaScript simulation is involved.

Run tools/resolution_experiment.py with --frames 12000 and an output directory to
rebuild all 12 alternate-grid variants. It records compiler flags, source hashes,
source commit/dirty state, unchanged production header, timing/counter CSVs and
native frame JSONL. Pillow is optional for contact-sheet export. The separately
reproducible [packager](../../tools/package_material_evidence.py) validates persisted
output before making the compact retained bundle.

The [evidence manifest and reproduction notes](../evidence/living-microcosms-002/materials/README.md)
link raw native frame archives, fixture configuration, source fingerprints and the
complete measured CSVs. The following two strips use the common experimental
area projector; the Ember strip uses the direct module fixture described above.

![Fixed population resolution comparison](../evidence/living-microcosms-002/materials/resolution-fixed-cap.png)

![Matched area resolution comparison](../evidence/living-microcosms-002/materials/resolution-matched-area.png)

![Finite wax flame front in the direct module fixture](../evidence/living-microcosms-002/materials/module-ember-front.png)

The 4,096 envelope is a conservative dimensionless aggregate PWM/code policy.
These probes do not measure milliamps, LED temperature, optical luminance,
IMU accuracy, touch electrical thresholds, frame timing on the target board or
battery behavior. Those require the owner's hardware and the established physical
qualification process. No unattended flashing is part of this work.
