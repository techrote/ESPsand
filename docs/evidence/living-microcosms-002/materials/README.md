# Retained material evidence

This is a compact, validated subset of native simulation evidence for the eight
material scenes. It contains exact computed LED code values and internal material
maps, not physical photographs or target-device timing measurements.

## What each capture represents

- **Module fixtures:** shared MaterialScene, DynamicsEngine and ScenePresentation,
  event/reaction budgets 8, default exposure 256, persistence 56, brightness 255,
  aggregate output envelope 4,096. Both rest and handling run 216,000 updates per
  scene at a nominal 60 Hz: 3,456,000 updates total. These are deliberately separate
  from the integrated Model/ProductView budget 12 and exposure 300 configuration.
- **Resolution fixtures:** actual shared dynamics compiled at 8×8, 16×16 and
  32×32 through temporary header overlays. The same experimental native area
  projector is used across grids. Fixed-cap and matched-area populations, and
  fixed-60-Hz and normalized-travel schedules, are separate arms.
- **Images:** enlarged emitted RGB codes with no display gain. The resolution
  images show normalized-travel schedules. All other schedule frames remain in
  the raw archive. The Ember image samples a short real reaction front at six-tick
  intervals; a sixty-tick interval missed the event during initial curation.

The common resolution projector area-averages the shared inspector palette. It
is an experimental comparison instrument, not the production coverage/contrast
projection and not an optical calibration. The 32×32 matched-area arm uses 60
cells per fluid and deliberately exceeds the admitted product population.

## Contents

| File | Meaning |
| --- | --- |
| [manifest.json](manifest.json) | Source commits, input and artifact SHA-256 fingerprints, compile flags and total checked updates. |
| [source-history.bundle](source-history.bundle) | Exact original material-source commit objects, including both measured revisions; requires existing base fd509bf. |
| [module-configs.json](module-configs.json) | Exact parameters for both module campaigns. |
| [module-rest-metrics.csv](module-rest-metrics.csv) | One-hour rest measurements, final-minute counters and final world hashes for all eight scenes. |
| [module-handling-metrics.csv](module-handling-metrics.csv) | Corresponding repeated tilt/shake/tap/touch measurements. |
| [module-native-frames.zip](module-native-frames.zip) | Sixteen JSONL sequences with emitted RGB, load, scalar brightness and internal material IDs. |
| [resolution-report.json](resolution-report.json) | All twelve resolution variants, complete source fingerprints, compiler/host metadata and limitations. |
| [resolution-native-frames.zip](resolution-native-frames.zip) | Twelve JSONL sequences from actual alternate-grid native dynamics. |
| [resolution-fixed-cap.png](resolution-fixed-cap.png) | Equal 15-cell-per-fluid population across three grid sizes. |
| [resolution-matched-area.png](resolution-matched-area.png) | Approximately equal occupied area: 4, 15 and 60 cells per fluid. |
| [module-ember-front.png](module-ember-front.png) | Event-near staged wax melt/combustion release and fade. |
| host-dynamics-stack-{8,16,32}.tsv | Host compiler stack reports for individual dynamic functions; not target call-chain peaks. |

## Reproduce

Compile/run the probes as described in
[MATERIAL_MICROCOSMS.md](../../../rag/MATERIAL_MICROCOSMS.md). Package completed
outputs with:

```sh
python3 tools/package_material_evidence.py \
  --rest .build/material-rest \
  --handling .build/material-handling \
  --resolution .build/resolution-experiment \
  --rest-source REST_SOURCE_COMMIT \
  --handling-source HANDLING_SOURCE_COMMIT
```

Use the exact commits that produced those runs. The retained rest source is
2a49b2409f9034a0ba00b6b2065e343e8bbfe094; handling and resolution use
b5d1648533db56614d967941723dbb8004847571. The difference between those two commits
is fail-fast file-persistence checking in the host probe; shared simulation and
presentation behavior are identical.

The small Git bundle preserves those exact original commits even when the
integration uses cherry-picks with different commit identities. In a clone that
contains base fd509bfdd3e1a84e9cf097635d3f25a98a345759:

```sh
git bundle verify docs/evidence/living-microcosms-002/materials/source-history.bundle
git fetch docs/evidence/living-microcosms-002/materials/source-history.bundle HEAD:refs/heads/material-evidence-source
```

The fetched source head is 2a49b2409f9034a0ba00b6b2065e343e8bbfe094 with tree
8e5f55d7c2fcf57ca3fe7bd0910bf4d2d19adcca; b5d1648 is in its ancestry. This
source snapshot qualifies the direct module fixture. The integrated anthology,
firmware and ProductView evidence have their own exact integration source identity.

The packager checks all final ticks, dimensions, material bounds, RGB code ranges
and exact equality between recorded load and the sum of captured emitted channels.
It writes deterministic ZIP member timestamps and a SHA-256 manifest. Pillow is
required for packaging the Ember PNG. No earlier partial disk-full artifacts are
included in this retained bundle.

## Interpretation

These are accelerated host executions of nominal simulation time. Host wall-clock
timing contains shared-host scheduling effects and is reported separately from
simulation time. The CSV retains maxima as well as median and p99; no observed
percentile is presented as a worst-case target bound. The 4,096 envelope is a
dimensionless PWM/code policy, not a measured current or thermal rating.
