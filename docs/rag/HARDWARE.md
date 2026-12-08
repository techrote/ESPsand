# Hardware authority and preserved behavior

## Identified target

[BOARD_PROFILE.md](../hardware/BOARD_PROFILE.md) is the field-by-field authority for facts, assumptions and remaining evidence. Accepted identification/bringup established Waveshare ESP32-S3-Matrix SKU 27119, ESP32-S3FH4R2, 4 MB flash and approximately 2 MB PSRAM. Exact PCB revision/lot markings remain an outstanding observation.

The generic esp32-s3-devkitc-1 definition supplies the framework/compiler base. FH4R2 overrides remain required: qio_qspi memory type, quad flash/PSRAM, 4 MB flash size, existing partitions and USB flags. The previous 8 MB default caused a recorded boot failure.

## Accepted corrections

| Function | Preserved behavior |
| --- | --- |
| Matrix | GPIO14; RGB order; row-major index=y*8+x |
| Orientation | USB up, LEDs facing observer; +x right, +y down |
| IMU | QMI8658 family; SDA11/SCL12; address 0x6B; accepted WHO_AM_I 0x05 / revision 0x7C |
| Gravity | matrix_x=-imu_y; matrix_y=+imu_x |
| BOOT | GPIO0 active-low; <=600 ms short; >=800 ms long; no event in the gap |
| USB | GPIO19/20 reserved; native serial/JTAG retained |
| Touch | GPIO1–7 coarse common-mode contact and pinch-gated slider; A/B disabled |
| Radios | Wi-Fi/Bluetooth off; no networking dependency |

Approximately 180 Hz successful IMU polling belongs to existing physical captures. This anthology has not acquired new board timing or sensor measurements. Three-dimensional pose mapping, sustained current/thermal evidence and recurrence assessment for the historical watchdog reset remain in the profile.

## Hardware interfaces

IMatrixOutput accepts prepared RGB and a scalar request. IImu supplies timestamped accel/gyro and health. IButton supplies debounced duration events; ITouchZones supplies normalized semantics/availability. Clock and diagnostics keep acquisition/orchestration outside the pure model.

Material/ecology behavior, input sanitation, delivery, deadlines, projection and code-domain limiting are host-testable. Missing sensors follow explicit degraded paths. BOOT and IMU alone operate the anthology.

## LED policy

PR #38 already admitted scalar 255 for sparse highlights and an ordinary Beauty base-shading ceiling of 127. This campaign retains that policy and 4096 dimensionless aggregate code-load units, while correcting accounting for the pinned driver's exact scaling: unscaled at 255; otherwise channel*(brightness+1)>>8. A proportional estimate alone could undercount some emitted frames.

This is software policy, not milliamps, measured brightness or thermal certification. The regulator rating is not an LED budget. [POWER_POLICY.md](../hardware/POWER_POLICY.md) preserves no-radio startup behavior; [RENDERING.md](RENDERING.md) explains the gateway/tests. Earlier 32/255 descriptions are historical provisional policy, not current product code.

Any future relaxation needs owner-led physical evidence. Short diagnostics cannot establish a sustained electrical limit. This mission performs compilation, simulation and host/browser qualification.

## Capacitive admission

GPIO1–7 are exposed otherwise-unused native-touch candidates admitted by schematic and captures. GPIO10–14 serve IMU/matrix functions; GPIO19/20 serve USB. No undocumented connections or added electrodes are introduced.

Broad common-mode contact gates the coarse slider together with at least two local channels. Isolated excursions enter only as explicit bounded noise input, never hidden model entropy. Independent A/B buttons remain unavailable. [TOUCH_CHARACTERIZATION.md](../hardware/TOUCH_CHARACTERIZATION.md) retains physical procedures, telemetry definitions and observations.
