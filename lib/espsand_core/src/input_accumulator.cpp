#include <espsand/runtime/input_accumulator.hpp>

#include <algorithm>
#include <limits>

namespace espsand::runtime {
namespace {

bool fresh(std::uint64_t timestamp, std::uint64_t now, std::uint64_t timeout) noexcept {
  return now >= timestamp && now - timestamp <= timeout;
}

void increment(std::uint32_t& counter) noexcept {
  if (counter != std::numeric_limits<std::uint32_t>::max()) {
    ++counter;
  }
}

} // namespace

InputAccumulator::InputAccumulator(InputAgePolicy policy) noexcept : policy_(policy) {
  reset();
}

void InputAccumulator::reset() noexcept {
  stats_ = {};
  motion_ = {};
  touch_ = {};
  motion_timestamp_us_ = 0;
  touch_timestamp_us_ = 0;
  tap_timestamp_us_ = 0;
  contact_timestamp_us_ = 0;
  noise_timestamp_us_ = 0;
  has_motion_ = false;
  has_touch_ = false;
  clear_events();
}

void InputAccumulator::clear_events() noexcept {
  tap_peak_ = 0.0F;
  noise_peak_ = 0.0F;
  contact_pending_ = false;
  noise_pending_ = false;
}

void InputAccumulator::submit_motion(const input::MotionSnapshot& motion,
                                     std::uint64_t timestamp_us) noexcept {
  if (!motion.ready) {
    return;
  }
  if (has_motion_ && timestamp_us <= motion_timestamp_us_) {
    increment(stats_.rejected_timestamps);
    return;
  }
  sim::InputFrame frame{};
  frame.gravity = motion.gravity;
  frame.gravity_magnitude = motion.gravity_magnitude;
  frame.gravity_confidence = motion.gravity_confidence;
  frame.shake_energy = motion.shake_energy;
  frame.motion_energy = motion.motion_energy;
  frame.tap_impulse = motion.tap_impulse;
  frame.spin_rate = motion.spin_rate;
  motion_ = sim::sanitize_input_frame(frame);
  // A new event after a stall must not give an expired stronger peak a new lifetime.
  if (!fresh(tap_timestamp_us_, timestamp_us, policy_.motion_timeout_us)) {
    tap_peak_ = 0.0F;
  }
  if (motion_.tap_impulse > 0.0F) {
    if (tap_peak_ > 0.0F) {
      increment(stats_.coalesced_taps);
    }
    tap_peak_ = std::max(tap_peak_, motion_.tap_impulse);
    tap_timestamp_us_ = timestamp_us;
  }
  has_motion_ = true;
  motion_timestamp_us_ = timestamp_us;
}

void InputAccumulator::submit_touch(const io::TouchFrame& touch) noexcept {
  if (has_touch_ && touch.timestamp_us <= touch_timestamp_us_) {
    increment(stats_.rejected_timestamps);
    return;
  }
  if (!touch.available) {
    touch_ = {};
    has_touch_ = false;
    contact_pending_ = false;
    noise_pending_ = false;
    noise_peak_ = 0.0F;
    return;
  }
  sim::InputFrame frame{};
  frame.cap_combo = touch.cap_combo;
  frame.slider_active = touch.slider_active;
  frame.slider_position = touch.slider_position;
  frame.slider_strength = touch.slider_strength;
  frame.noise_impulse = touch.noise_impulse;
  touch_ = sim::sanitize_input_frame(frame);
  if (!fresh(contact_timestamp_us_, touch.timestamp_us, policy_.touch_timeout_us)) {
    contact_pending_ = false;
  }
  if (!fresh(noise_timestamp_us_, touch.timestamp_us, policy_.touch_timeout_us)) {
    noise_peak_ = 0.0F;
    noise_pending_ = false;
  }
  if (touch.event_combo && contact_pending_) {
    increment(stats_.coalesced_contacts);
  }
  contact_pending_ = contact_pending_ || touch.event_combo;
  if (touch.event_combo) {
    contact_timestamp_us_ = touch.timestamp_us;
  }
  noise_pending_ = noise_pending_ || touch.noise_event;
  noise_peak_ = std::max(noise_peak_, touch_.noise_impulse);
  if (touch.noise_event || touch_.noise_impulse > 0.0F) {
    noise_timestamp_us_ = touch.timestamp_us;
  }
  has_touch_ = true;
  touch_timestamp_us_ = touch.timestamp_us;
}

sim::InputFrame InputAccumulator::consume(std::uint64_t now_us) noexcept {
  sim::InputFrame result{};
  result.gravity = {0.0F, 1.0F};
  result.gravity_magnitude = 1.0F;
  result.gravity_confidence = 0.5F;
  stats_.motion_stale =
      has_motion_ && !fresh(motion_timestamp_us_, now_us, policy_.motion_timeout_us);
  stats_.touch_stale = has_touch_ && !fresh(touch_timestamp_us_, now_us, policy_.touch_timeout_us);
  if (has_motion_) {
    result = motion_;
    result.tap_impulse =
        fresh(tap_timestamp_us_, now_us, policy_.motion_timeout_us) ? tap_peak_ : 0.0F;
    if (stats_.motion_stale) {
      // Hold the last plausible direction instead of introducing a sudden false board rotation.
      // Its confidence is now zero and every kinetic contribution is neutral.
      result.gravity_confidence = 0.0F;
      result.shake_energy = 0.0F;
      result.motion_energy = 0.0F;
      result.tap_impulse = 0.0F;
      result.spin_rate = 0.0F;
    }
  }
  if (has_touch_ && !stats_.touch_stale) {
    result.cap_combo = touch_.cap_combo;
    result.cap_combo_event =
        contact_pending_ && fresh(contact_timestamp_us_, now_us, policy_.touch_timeout_us);
    result.slider_active = touch_.slider_active;
    result.slider_position = touch_.slider_position;
    result.slider_strength = touch_.slider_strength;
    if (fresh(noise_timestamp_us_, now_us, policy_.touch_timeout_us)) {
      result.noise_impulse = noise_peak_;
      result.noise_event = noise_pending_;
    }
  }
  clear_events();
  return sim::sanitize_input_frame(result);
}

InputDeliveryStats InputAccumulator::stats() const noexcept {
  return stats_;
}

} // namespace espsand::runtime
