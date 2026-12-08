#pragma once

#include <cstdint>

#include <espsand/input/motion_interpreter.hpp>
#include <espsand/io/touch_types.hpp>
#include <espsand/sim/input_frame.hpp>

namespace espsand::runtime {

struct InputAgePolicy {
  std::uint64_t motion_timeout_us = 250000U;
  std::uint64_t touch_timeout_us = 150000U;
};

struct InputDeliveryStats {
  std::uint32_t coalesced_taps = 0;
  std::uint32_t coalesced_contacts = 0;
  std::uint32_t rejected_timestamps = 0;
  bool motion_stale = false;
  bool touch_stale = false;
};

// Acquisition may run several times between model ticks. Keep the newest continuous values and
// latch bounded one-shot events until exactly one tick consumes them. No queue or clock read.
class InputAccumulator {
public:
  explicit InputAccumulator(InputAgePolicy policy = {}) noexcept;
  void reset() noexcept;
  void clear_events() noexcept;
  void submit_motion(const input::MotionSnapshot& motion, std::uint64_t timestamp_us) noexcept;
  void submit_touch(const io::TouchFrame& touch) noexcept;
  sim::InputFrame consume(std::uint64_t now_us) noexcept;
  InputDeliveryStats stats() const noexcept;

private:
  InputAgePolicy policy_{};
  InputDeliveryStats stats_{};
  sim::InputFrame motion_{};
  sim::InputFrame touch_{};
  std::uint64_t motion_timestamp_us_ = 0;
  std::uint64_t touch_timestamp_us_ = 0;
  std::uint64_t tap_timestamp_us_ = 0;
  std::uint64_t contact_timestamp_us_ = 0;
  std::uint64_t noise_timestamp_us_ = 0;
  float tap_peak_ = 0.0F;
  float noise_peak_ = 0.0F;
  bool contact_pending_ = false;
  bool noise_pending_ = false;
  bool has_motion_ = false;
  bool has_touch_ = false;
};

} // namespace espsand::runtime
