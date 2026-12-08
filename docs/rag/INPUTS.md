# ESPsand input model and delivery contract

## Physical handling and deterministic input

Physical handling is the product interface. Acquisition, conditioning, delivery and simulation remain separate:

```text
IMU / admitted touch hardware / BOOT
  -> board adapters
  -> MotionInterpreter and touch semantics
  -> InputAccumulator
  -> one sanitized InputFrame per model tick
```

An ordered `InputFrame` sequence is deterministic simulation data. Electrical variation, polling jitter and wall-clock timing do not become hidden model entropy. `Model::step()` neither reads a clock nor polls hardware.

Accepted orientation and pins are defined by [BOARD_PROFILE.md](../hardware/BOARD_PROFILE.md) and its board adapter. The reference pose remains USB up with the LED face toward the viewer. This work introduces no alternative axis transform, undocumented connection or touch pin.

## BOOT lifecycle across twenty scenes

Short BOOT resets the current scene at its existing seed. Long BOOT advances one entry in the stable twenty-scene catalogue and increments the unsigned 64-bit seed, wrapping at its range boundary. The ambiguous duration between established short/long thresholds triggers neither action. [SCENES.md](SCENES.md) lists the current order; the original four scenes remain first, and cold boot starts at Lava + Water.

`SceneRuntime` owns lifecycle changes. The model's generic `BootEvent` field does not independently change scenes. Reset/advance clears pending delivered events and presentation history. Tilt, shake, tap, slider contact and touch noise never select another scene.

## Gravity and motion conditioning

`MotionInterpreter` is the pure board-independent conditioner between `ImuSample` and delivery. It sanitizes acceleration/gyro, maintains low-pass gravity, applies the existing board-to-matrix transform, and produces bounded shake, motion, tap and spin separately. Tap detection has an explicit cooldown; consuming a model tick clears its transient output.

Transient disturbance does not become a new low-frequency gravity direction. Gravity controls material transport. Shake, motion, tap and spin affect bounded mobility, avalanches, mixing, damage or organism displacement through actual scene mechanisms. Ecological responses also depend on moisture, resources, maturity and recovery state.

Invalid IMU samples decay the conditioner's transient state but are not submitted as fresh observations. Acquisition failure must never refresh the accumulator's last-valid timestamp.

## Bounded accumulation and freshness

`runtime::InputAccumulator` bridges acquisition rates and model ticks with fixed storage. It keeps newest continuous values and coalesces one-shots until one tick consumes them. No event queue grows during a stall.

| Input | Delivery rule |
| --- | --- |
| Gravity, confidence, shake, motion, spin | Newest admitted motion sample while fresh. |
| Tap | Peak pending impulse, delivered to one tick and then cleared. |
| Slider active/position/strength and broad contact level | Newest admitted touch frame while fresh. |
| Common-contact event | Boolean pending event, delivered once. |
| Noise impulse/event | Bounded pending peak/event, delivered once. |

Motion remains fresh through 250,000 microseconds after the last admitted sample; touch remains fresh through 150,000 microseconds. One-shots have their own timestamps, so newer continuous samples cannot keep an old tap/contact alive. Expired pending peaks are discarded before a later event is merged, preventing an old strong impulse from inheriting a new event's freshness.

Before any valid IMU sample, the startup fallback is downward gravity, magnitude 1 and confidence 0.5, with neutral kinetics. After a previously valid sample becomes stale, its last direction is retained but confidence becomes zero and shake, motion, tap and spin are neutral. Stale touch is neutral. An explicitly unavailable touch frame clears held contact and noise state.

Duplicate/out-of-order timestamps are rejected. Future-dated samples are not fresh at consumption. Coalesced tap/contact and rejected-timestamp counters are saturating diagnostics, outside model hashes. `reset()` clears delivery for a new scene/seed; `clear_events()` clears one-shots without inventing a sensor sample.

Firmware consumes against a fresh clock **after** acquisition. The QMI8658 adapter timestamps after its I2C read; an earlier loop-start consumption time would falsely classify a successful new sample as future-dated. Deadline checks can still use loop-start time because they decide scheduling rather than sample freshness.

## Scheduling without catch-up bursts

Four pure `PeriodicDeadline` instances schedule the runtime:

| Work | Requested period |
| --- | ---: |
| IMU acquisition | 5,000 microseconds |
| Simulation | 16,667 microseconds |
| Presentation | 16,667 microseconds |
| Telemetry | 1,000,000 microseconds |

These are requested periods, not measured device rates. Each deadline preserves phase, reports missed periods and permits at most one action per poll. A long stall cannot trigger an unbounded simulation/render catch-up loop. Overflow disarms the deadline safely. Telemetry exposes skipped simulation periods and measured loop/model durations for device qualification.

Skipping wall-clock periods does not fabricate missing inputs. Replay is defined by actual logical ticks and delivered frames, independently of playback speed.

## InputFrame and replay boundary

One sanitized frame contains gravity direction/magnitude/confidence, kinetics, lifecycle intent, broad contact, coarse slider semantics and explicit touch noise. Unit-like fields clamp to 0..1, signed fields to -1..1, and non-finite values become neutral at the core boundary. Evaluator transport additionally rejects malformed/non-finite data and validates an entire trace chunk before advancing it.

Browser seed handling preserves all 64 bits using strings and `BigInt`; large seeds must not pass through a JavaScript floating-point number. Replay records seed, scene, C++ source fingerprint and every logical input frame, then checks the final model hash. Changed-source replay is not silently treated as equivalent.

## Capacitive edge input: accepted board capability

ES-003/003A physically established deliberately coarse bare-board semantics on GPIO1..GPIO7:

- `cap_a = 0` and `event_a = false`;
- `cap_b = 0` and `event_b = false`;
- `cap_combo` / `event_combo` represent broad common-mode contact;
- the pinch-gated slider exposes active, position and strength;
- isolated local excursions may emit bounded noise impulse/event data.

Independent A/B touch buttons were not reliable and remain unavailable. Delivery exposes only the admitted common-contact/slider/noise semantics. [TOUCH_CHARACTERIZATION.md](../hardware/TOUCH_CHARACTERIZATION.md) retains physical evidence and conditioning authority.

The accepted four scene mappings are:

| Scene | Held coarse slider | Common-contact event |
| --- | --- | --- |
| Lava + Water | Add water near selected X after physics. | Request a bounded lava/water contact pair. |
| Sodium-like + Water | Add water near selected X after physics. | Request a bounded reactant/water pair. |
| Oil + Fire | Ignite nearby existing oil after physics. | Ignite one existing oil cell. |
| Moss Garden | Add bounded rain near selected X after physics. | Seed moss near water; agent count is unchanged. |

These reflect the merged physical-tuning implementation. Earlier claims that sliders add lava, sodium-like material or oil, or that Moss touch creates mites, are obsolete.

New scenes retain spatially meaningful bounded interventions: rain and nutrients alter living habitats; cool water changes thermal contact; solvent can dissolve contacted crystals; Ember Vein warms existing fuel. [SCENES.md](SCENES.md) describes each response. Actions respect work budgets, population caps and state-dependent eligibility. All scenes remain autonomous and usable with BOOT/IMU when touch is unavailable.

## Logical preview versus sensor qualification

Native and standalone WebAssembly evaluators deliver logical frames to the same simulation core. Tilt, shake/tap and held coarse-touch controls make interventions repeatable. They do not emulate electrical IMU timing or electrode measurements.

The unavailable-IMU control represents the **post-timeout semantic state**: last chosen gravity direction, zero confidence and neutral kinetics. It differs from the initial no-sample downward fallback. Accumulator tests exercise timestamps/expiry; `MotionInterpreter` tests exercise conditioning. Neither substitutes for attended sensor-failure or sensitivity tests on the board.

The separate diagnostic/minimal-bringup target continues to expose raw, baseline, noise, local/common-mode and slider data. Product scenes see semantic values only. Host evaluation does not perform unattended flashing or establish new physical qualification.

## Evidence and scope

Delivery tests cover a 10,000-sample burst, one-shot coalescing/consumption, event expiry, stale/recovery transitions, duplicate/out-of-order timestamps, invalid floating-point data and long-stall/overflow scheduling. Scene tests check meaningful subsequent reactions, growth, damage and recovery under deterministic handling. The original Moss Garden replay and other accepted regressions remain.

Explicit noise is replayable external data, not hidden randomness. Stochastic model choices use model-owned PCG32 state. Actual orientation, electrode sensitivity, missed hardware samples and achievable ESP32 rates require the established board characterization process.
