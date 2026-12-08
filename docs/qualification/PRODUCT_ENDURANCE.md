# Integrated product endurance witness

The final campaign passed **100 of 100 cases**, with every requested tick
completed and no state, replay, population, work-budget or emitted-RGB failures.
It executed **9,240,000 primary model updates and presentations**, plus the same
number on independent replay instances: **18,480,000 model updates in total**.
Canonical state equality was checked at **36,260 checkpoints**. This is native
host evidence for the shared product core; it is not ESP32 timing or physical
board qualification.

## Reproduction and source identity

Run from a checkout with committed core/runtime changes and a C++17 compiler:

```sh
python tools/qualify_product.py --source-root . --output .build/product-endurance
```

The wrapper copies committed shared-core blobs into an immutable temporary
snapshot, compiles its 23 C++ translation units once with the witness, and then
runs all 100 cases. It fingerprints the firmware runtime to verify the shipping
seed and budgets. The native witness executes `Model`, `product_presentation`,
`product_overlays` and `ScenePresentation` every tick, with event and reaction
budgets of 12 each. It does not recreate the product in JavaScript.

The qualified source commit is
`bc90f9021020dbf4e813ec6723a89080aa4733c5`. A subsequent byte-level comparison
against integrated commit `f5943a0fd4be80e34cae1b6d52b8daed3f1176d0` found that
all **56 recorded core/runtime files**, their complete path set, and both
harness files still matched. Both the committed blobs and current worktree
bytes were checked; the core/runtime worktree was clean. The later commit only
changes files outside that qualified source set. See the
[source identity record](product-endurance-source-identity.json) for the
individual hashes and the [run provenance](product-endurance-provenance.json)
for compiler flags, executable fingerprint and full source manifest.

## Cases and gates

| Trace | Cases | Ticks per case | Seed |
| --- | ---: | ---: | --- |
| Rest | All 20 scenes | 216,000 | Firmware default `0xE5007007` |
| Deterministic handling | All 20 scenes | 216,000 | Firmware default `0xE5007007` |
| Input bursts | All 20 scenes at each of three seeds | 10,000 | `1`, `9007199254740993`, `18446744073709551615` |

Each 216,000-tick case represents one nominal hour at 60 simulation ticks per
second. The host runs it without real-time waits. Handling turns through eight
gravity directions and supplies fixed shake, tap, spin, slider and combo events.
The burst trace combines maximum interventions, changes orientation every tick,
and injects missing-gravity and nonfinite inputs. Exact trace definitions are
in [the witness](../../tools/product_endurance.cpp) and the provenance JSON.

Both independent models and presenters execute on every tick. The checks cover:

- Model invariants and every material population, capped at 15 logical cells
  per material.
- Event and reaction consumption, each bounded by its configured limit of 12.
- Every emitted channel matching the driver's integer brightness transform.
- The exact sum of all emitted RGB bytes matching the reported output load and
  staying at or below 4,096.
- Identical emitted frames and brightness scalars between paired instances on
  every tick.
- Canonical state hashes at initialization, every 256 ticks and the final tick;
  rendering must leave the model hash unchanged at those checkpoints.

Observed maxima across all cases were 15 cells of one material, 60 occupied
logical cells in total, 12 events, 12 reactions and an emitted channel sum of
4,096. The RGB sum is a conservative digital output budget, not a measurement
of current at the LEDs. No universal frame-change or aesthetic threshold is
used as a pass gate.

## Failure found and corrected

The same witness first ran against
`7f44b2b5d6455da6ea842effa5f941436c2708d3` and found **14 genuine material-cap
failures** among the retained chemistry scenes. Lava exceeded the Crust limit;
Sodium exceeded the Steam or Smoke limit; Oil exceeded the Smoke limit. That
run continued through all 100 cases and retained the first failing tick for
each affected case. The original
[failure CSV](product-endurance-before-admission.csv) and
[failure provenance](product-endurance-before-admission-provenance.json)
remain part of the evidence.

Product population admission and direct Oil ignition were then corrected in
the core. The final campaign used **byte-identical harness sources, trace
definitions and gates**. All 100 cases passed. The 85 cases outside Lava,
Sodium and Oil retained identical final hashes and every non-timing CSV field
from the baseline. Thus the retained failure evidence and final result are
directly comparable; the witness was not relaxed to accommodate the fixes.

## Late evolution and mature states

The late window is the **last quarter of each uninterrupted case**: 54,000
ticks for rest/handling, or 2,500 ticks for bursts. The following measurements
are from the rest cases at the firmware seed. A changed frame means its emitted
RGB bytes differed from the immediately preceding frame; it does not mean a
new unique image or independently establish visual quality. Counts describe
stylized simulation mechanisms, not measured biology or physical chemistry.

| Scene | Changed frames out of 54,000 | Selected late-window activity |
| --- | ---: | --- |
| Lava + Water | 54,000 | 272,946 transport moves; 0 further reactions |
| Sodium + Water | 54,000 | 444,645 transport moves; 0 further reactions |
| Oil + Fire | 54,000 | 340,614 transport moves; 4 reactions; 104 scene ignitions |
| Moss Garden | 35,653 | 84,375 transport moves; 0 newly grown cells |
| Hydrothermal | 53,987 | 5,821 phase changes; 252,820 transport moves |
| Density Tumbler | 53,969 | 221,731 transport moves; 338 source injections |
| Vapour Chamber | 54,000 | 22,836 phase changes; 668,758 transport moves |
| Crystal Geode | 53,526 | 1 crystal growth and 1 dissolution; 238,279 transport moves |
| Tidal Sand | 49,371 | 192,509 transport moves; 761 source injections |
| Thaw Spring | 50,075 | 2,848 phase changes; 188,444 transport moves |
| Cohesive Drops | 53,756 | 262,611 transport moves; 771 source injections |
| Ember Vein | 20,935 | 999 phase changes; 299 reactions |
| Rainshadow | 50,205 | 183 growth and 183 retirement/death events; 67 awakenings |
| Root Wells | 53,033 | 81 growth and 81 retirement/death events; 101,825 resource units taken up |
| Mycelial Exchange | 52,987 | 187 growth and 187 retirement/death events; 107,248 resource units taken up |
| Predator/Prey | 53,288 | 4,191 feeding events; 345 predations |
| Floating Colonies | 53,996 | 19,994 feeding events; 71 dormancy entries and 71 awakenings |
| Lichen Mutualism | 52,819 | 116,100 exchange events; 187 growth events |
| Spore Succession | 53,765 | 300 birth/germination events; 150 growth and 450 retirement/death events |
| Metabolic Reef | 53,692 | 4,129 metabolic activations |

The retained Lava scene reaches a bounded mature state: its Crust does not
recycle, so reaching the cap defers further Crust-producing reactions. Sodium
also has no additional chemical reactions in this final rest or handling
window. Both continue transporting material: handling records 448,623 and
766,626 late transport moves respectively. These observations support bounded
mature scenes, not a claim of perpetual chemical turnover. Hydrothermal has its
own ongoing phase cycle and records 5,821 late rest-window transitions.

Crystal Geode is likewise slow at rest: one deposition and one dissolution in
the final 54,000 ticks. Handling increases these to 62 of each. Its numerous
changed frames should not be described as equally frequent mineral growth.
The retained Moss Garden also has no late new growth in these two traces;
transport and presentation continue. The full
[100-case CSV](product-endurance.csv) preserves these quiet mechanisms alongside
all handling, burst, resource, population and frame counters.

## Host timings and storage

The compiler was Debian GCC 14.2.0 with `-std=c++17 -O2` and strict warnings, on
an x86-64 Linux host. Wall time for the native campaign was **672.183 seconds**;
child CPU time was **593.654 seconds**. These totals include paired execution,
validation and recording. The primary step and render intervals below exclude
replay, validation, sorting and CSV writes. Render intervals include product
configuration and ecological overlays.

Each table entry is the **minimum–maximum of per-case statistics**, across all
100 cases. They are not quantiles of pooled samples. Values are microseconds.
The CSV carries every individual case's mean, p50, p95, p99 and maximum.

| Component | Per-case p50 range | Per-case p95 range | Per-case p99 range | Per-case observed-maximum range |
| --- | ---: | ---: | ---: | ---: |
| `Model::step` | 9.080–26.433 | 14.758–67.839 | 69.427–353.395 | 438.812–2,586,808.540 |
| Product presentation | 3.595–11.390 | 5.688–15.046 | 23.382–114.433 | 305.371–1,985,285.713 |

The largest step sample was **2,586,808.540 microseconds (2.586809 seconds)**;
the largest render sample was **1,985,285.713 microseconds (1.985286 seconds)**.
Both occurred in Ember Vein's handling case. These are raw elapsed host samples
and remain in the record. They include any host interruptions within the timed
interval; this campaign does not isolate or prove the cause of each outlier.
Neither these maxima nor the percentile timings establish ESP32 worst-case
execution time or guarantee a target frame rate.

| Native `sizeof` measurement | Bytes |
| --- | ---: |
| `Model` | 3,416 |
| `World` | 2,048 |
| `ScenePresentation` | 544 |
| `PresentationResult` | 424 |

These are overlapping object sizes, not numbers to sum: `Model` contains a
`World`. They use the host ABI and do not substitute for linker RAM/flash
figures, stack high-water measurements or a target heap-allocation audit.

## Recording failures and limits

CSV and native summary streams enable write exceptions and explicit flush/close
checks. Python provenance writes use checked flush, `fsync` and replacement.
Independent failure injections sent CSV and summary output to `/dev/full`:
both terminated with exit code 2 and an I/O exception. Writing provenance
under a regular file raised `NotADirectoryError`. The
[failure-injection record](product-endurance-io-failures.json) confirms all
three errors were detected; these small checks did not alter the full campaign.

The witness qualifies deterministic shared-core behavior and digital output
limits. It does not execute GPIO/IMU acquisition or the firmware's wall-clock
scheduler, emulate optical LED behaviour, or perform sensor, electrical,
thermal or physical interaction measurements on the owner's board. Those
boundaries remain explicit even when host tests and firmware builds pass.
