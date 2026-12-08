# ESPsand rendering and LED-output policy

## Purpose and shared presentation

The 64 LEDs present material identity, motion, reactions and biological activity from a deterministic world. The current anthology contains twenty product scenes; [SCENES.md](SCENES.md) defines their behaviour and interventions.

Firmware and both evaluators share the C++ presentation path:

```text
Model world + bounded organism/reaction state
  -> WorldRenderer
  -> ScenePresentation persistence and causal overlays
  -> OutputLimiter decision
  -> exact output-code preview, or MatrixOutput on the board
```

`product_presentation()` and `product_overlays()` supply shared scene settings. The native evaluator compiles the core and preview bridge directly; the standalone evaluator compiles those same files with Emscripten. JavaScript supplies controls and draws returned pixels. There is no separate simulation or palette implementation. `WorldRenderer::inspect_cell()` supplies the internal inspector colours.

Rendering never advances the model, consumes its PCG32 stream, or contributes history to `Model::state_hash()`. Each comparison mode owns a separate presenter, so selecting a comparison cannot alter the product view.

## Coverage and optional subpixel projection

The production world remains 16x16. Default `ProjectionMode::kCoverage` combines each 2x2 logical block into one LED using mass-weighted material colour, explicit one-quarter through full coverage, important-minority preservation, bounded temperature/state contributions, and deterministic structural contrast from boundaries, real motion and stable coordinates. One occupied subcell therefore projects more thinly than a filled block.

The accepted coverage path and palette behaviour for original materials are retained. The renderer comparison tool checks 16,000 deterministic frames against the accepted `fd509bf` renderer using original material IDs and applicable legacy states; this does not claim equality for newly introduced material or biological states.

`ProjectionMode::kSubpixel` is an opt-in comparison. It distributes logical-cell contributions between neighbouring LEDs, carries coverage down to zero, folds edge contributions into the visible matrix, and restricts emissive promotion to principal contributions. Half-LED motion can appear more continuous, with a wider, softer footprint. The product default remains coverage.

The 15-cell material cap applies to either projection. Under coverage, one material cell belongs to one output block; under subpixel projection it can contribute to several LEDs. Logical population and optical footprint must therefore be reported separately. Both paths use the same output limiter.

The alternative-grid study compiles the actual dynamics at 8x8, 16x16 and 32x32 through isolated header overlays. It leaves production resolution unchanged. The 32x32 variant increases memory and loses visibility under the unchanged 15-cell cap; raising its population to recover area violates that content constraint. The retained 16x16 grid and both optical projections can be examined without increasing firmware population limits.

## Ordinary and emissive code domains

Accepted physical-tuning records motivated the ordinary Beauty-domain landmarks:

```text
ordinary centre approximately 63 / 255
ordinary maximum 127 / 255
```

These are artistic code values, not measured luminance, current or temperature limits. Logical tone mapping, coverage and structural shading feed an ordinary range capped at 127 per channel. Water, oil, moss, crust, smoke and new non-hot materials remain in this range.

Values 128..255 are reserved for sparse causal accents: fire, sufficiently hot lava/steam, actual reaction highlights and eligible organism markers. This is an allocation within 8-bit RGB, called pseudo-HDR in the code; it is not calibrated photometric HDR. `RenderStats::pseudo_hdr_pixels` counts base-renderer accents; presentation statistics include final overlays.

Root/mycelium uptake colour uses actual auxiliary state. Biofilm excitation colour reflects physiological activity. The ecology dormancy flag attenuates biomass before tone mapping without altering the legacy Moss Garden flag. Dormant organisms receive reduced strength and ordinary-domain treatment. No rendering oscillator invents metabolic activity.

Structural variation remains deterministic and low amplitude. Rendering adds no random twinkle, timestamp noise or PRNG draws.

## Temporal presentation and organism motion

`ScenePresentation` supports three temporal modes:

| Mode | Behaviour |
| --- | --- |
| `kRaw` | Current material projection and causal overlays, without persistence. |
| `kLegacy` | Accepted fixed integer blending of successive base frames. |
| `kMotion` | Immediate new arrivals/material changes; persistence within the same material; finite afterglow after departure. |

The original four scenes preserve these exact settings:

| Scene | Exposure, Q8 | Previous-frame weight | Mode |
| --- | ---: | ---: | --- |
| Lava + Water | 320 | 56 | Legacy |
| Sodium-like + Water | 340 | 48 | Legacy |
| Oil + Fire | 300 | 64 | Legacy |
| Moss Garden | 300 | 96 | Legacy |

New material scenes use exposure 300 and motion persistence 56. New ecology scenes use exposure 300 and motion persistence 72. Every product scene requests scalar 255 behind the mandatory limiter.

The ordinary ceiling describes current base shading. Accepted legacy blending can briefly retain an earlier energetic contribution when ordinary material enters the same LED block. Its original blend remains unchanged; the final aggregate limiter still applies.

Motion presentation admits fresh material, identity changes and new energetic state immediately. It caps history weight at 192, floors departing-pixel decay so the last code step reaches black, and limits afterglow to ordinary codes. Base-material history excludes reaction flashes and organism overlays.

Up to eight organism markers use bounded Q8 model positions. Bilinear LED contributions reveal subcell motion while material projection remains coverage based. Legacy Moss Garden mites retain their crisp placement and original colour formula.

Repeated rendering at the same tick is idempotent. Callers reset the presenter on scene, seed or mode changes; backward seeking or a gap greater than eight model ticks also clears history. History uses fixed storage and never feeds simulation state.

## Exact output arithmetic and the 4096 envelope

The accepted product request and default scalar ceiling are both 255. The mandatory aggregate policy remains **4096 dimensionless output-code load units**. Dense frames are reduced automatically; sparse accents can retain requested code values when their aggregate fits the envelope.

The pinned Adafruit NeoPixel driver stores brightness internally as `b + 1`, using zero as the unscaled sentinel:

```text
output_channel(c, b) = c                         when b == 255
output_channel(c, b) = (c * (b + 1)) >> 8        otherwise
```

`OutputLimiter` retains the earlier rounded aggregate estimate and also sums these exact emitted RGB codes. A bounded binary search tightens the scalar when necessary until both measures satisfy policy. `OutputDecision::emitted_frame_load` reports the exact code sum; `estimated_frame_load` preserves the previous diagnostic. Zero load budget remains fail-dark.

For example, 184 channels at code 227 with scalar 25 have an aggregate estimate of 4095, but actual quantized channels sum to 4232. The corrected limiter selects scalar 24, producing 4048 emitted code units. The policy itself has not increased.

`ScenePresentation::frame` contains requested codes. Firmware submits it and the requested scalar to `MatrixOutput`, the sole physical driver gateway. `limited_frame` is the evaluator's exact driver-code preview; submitting that to the physical gateway would incorrectly apply brightness twice.

The 4096 envelope remains a conservative software development policy. Arithmetic checks do not measure current, thermal margin or optical response. [POWER_POLICY.md](../hardware/POWER_POLICY.md), the board profile and accepted calibration records remain authoritative; this work claims no new physical qualification.

## Diagnostics and evidence

Material ID, Temperature and Mass are deterministic tooling views, outside the ordinary Beauty-domain artistic convention. The evaluator identifies its before-limiter comparison as diagnostic; normal product/comparison frames use the shared limiter.

Tests cover ordinary/HDR separation, low-coverage visibility, minority preservation, history reset, finite afterglow, Q8 motion, dormancy/activity contrast and independence from model hashes. Limiter tests enumerate all channel/scalar pairs and exercise adversarial mixed frames against the actual driver transform. Native/WebAssembly qualification compares complete deterministic snapshots and all six returned LED frames, excluding only measured execution timings.

Reproduce the renderer comparison with:

```sh
python tools/renderer_benchmark.py --output .build/renderer-comparison.json
```

The result records source identity, compiler, semantic equivalence and interleaved host CPU timings. Dense mixed-material worlds can trade extra work for sparse-scene savings; host measurements must be labelled as such. Firmware builds and bounded storage establish a runnable candidate, not measured ESP32 frame times.

Actual native captures are output-code evidence. Short releases need closely spaced frames: Ember Vein's first front can rise and fade between tick 0 and tick 30, so tick-60 sampling can miss it. Subjective LED readability, sensor sensitivity, current and temperature require an attended owner-board session under the existing safeguards.
