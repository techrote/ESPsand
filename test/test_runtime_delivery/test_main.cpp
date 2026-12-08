#include <unity.h>

#include <cmath>
#include <cstdint>
#include <limits>

#include <espsand/runtime/input_accumulator.hpp>
#include <espsand/runtime/periodic_deadline.hpp>

namespace {

using espsand::input::MotionSnapshot;
using espsand::io::TouchFrame;
using espsand::runtime::InputAccumulator;
using espsand::runtime::PeriodicDeadline;

MotionSnapshot motion() {
  MotionSnapshot state{};
  state.ready = true;
  state.gravity = {0.3F, 0.8F};
  state.gravity_magnitude = 0.9F;
  state.gravity_confidence = 0.9F;
  return state;
}

void test_tap_survives_later_samples_and_is_consumed_once() {
  InputAccumulator input;
  auto state = motion();
  state.tap_impulse = 0.7F;
  input.submit_motion(state, 5000U);
  state.tap_impulse = 0.0F;
  state.gravity.x = 0.4F;
  input.submit_motion(state, 10000U);
  const auto first = input.consume(16667U);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.7F, first.tap_impulse);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.4F, first.gravity.x);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, input.consume(33334U).tap_impulse);
}

void test_touch_bursts_coalesce_without_losing_position() {
  InputAccumulator input;
  TouchFrame touch{};
  touch.available = true;
  touch.timestamp_us = 1000U;
  touch.event_combo = true;
  touch.noise_event = true;
  touch.noise_impulse = 0.6F;
  touch.slider_active = true;
  touch.slider_strength = 0.8F;
  touch.slider_position = 0.2F;
  input.submit_touch(touch);
  touch.timestamp_us = 2000U;
  touch.event_combo = false;
  touch.noise_event = false;
  touch.noise_impulse = 0.0F;
  touch.slider_position = 0.7F;
  input.submit_touch(touch);
  const auto first = input.consume(17000U);
  TEST_ASSERT_TRUE(first.cap_combo_event);
  TEST_ASSERT_TRUE(first.noise_event);
  TEST_ASSERT_TRUE(first.slider_active);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.6F, first.noise_impulse);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.7F, first.slider_position);
  const auto second = input.consume(34000U);
  TEST_ASSERT_FALSE(second.cap_combo_event);
  TEST_ASSERT_FALSE(second.noise_event);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, second.noise_impulse);
  TEST_ASSERT_TRUE(second.slider_active);
}

void test_stale_sensor_stops_disturbance_without_false_rotation() {
  InputAccumulator input;
  auto state = motion();
  state.shake_energy = 1.0F;
  state.motion_energy = 0.8F;
  state.tap_impulse = 0.6F;
  state.spin_rate = -0.7F;
  input.submit_motion(state, 1000U);
  const auto stale = input.consume(251001U);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, state.gravity.x, stale.gravity.x);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, state.gravity.y, stale.gravity.y);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, stale.gravity_confidence);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, stale.shake_energy);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, stale.motion_energy);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, stale.tap_impulse);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, stale.spin_rate);
  TEST_ASSERT_TRUE(input.stats().motion_stale);
  state.shake_energy = 0.0F;
  state.tap_impulse = 0.0F;
  input.submit_motion(state, 255000U);
  TEST_ASSERT_TRUE(input.consume(260000U).gravity_confidence > 0.0F);
  TEST_ASSERT_FALSE(input.stats().motion_stale);
}

void test_touch_loss_and_reset_do_not_repeat_events() {
  InputAccumulator input;
  TouchFrame touch{};
  touch.available = true;
  touch.timestamp_us = 1000U;
  touch.event_combo = true;
  touch.slider_active = true;
  touch.slider_strength = 1.0F;
  input.submit_touch(touch);
  const auto expired = input.consume(151001U);
  TEST_ASSERT_FALSE(expired.cap_combo_event);
  TEST_ASSERT_FALSE(expired.slider_active);
  TEST_ASSERT_TRUE(input.stats().touch_stale);
  touch.timestamp_us = 200000U;
  input.submit_touch(touch);
  input.clear_events();
  TEST_ASSERT_FALSE(input.consume(200001U).cap_combo_event);
  touch.timestamp_us = 210000U;
  touch.available = false;
  input.submit_touch(touch);
  TEST_ASSERT_FALSE(input.consume(210001U).slider_active);
  input.reset();
  const auto reset = input.consume(0U);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, reset.gravity.x);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 1.0F, reset.gravity.y);
}

void test_duplicate_and_out_of_order_samples_cannot_replay_events() {
  InputAccumulator input;
  auto state = motion();
  state.tap_impulse = 0.9F;
  input.submit_motion(state, 20000U);
  input.consume(20001U);
  input.submit_motion(state, 20000U);
  input.submit_motion(state, 15000U);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, input.consume(22000U).tap_impulse);
  TEST_ASSERT_EQUAL_UINT32(2U, input.stats().rejected_timestamps);
}

void test_non_finite_input_is_neutral_and_bursts_stay_bounded() {
  InputAccumulator input;
  auto state = motion();
  state.gravity.x = std::numeric_limits<float>::infinity();
  state.tap_impulse = std::numeric_limits<float>::quiet_NaN();
  state.shake_energy = 100.0F;
  input.submit_motion(state, 1000U);
  auto frame = input.consume(1001U);
  TEST_ASSERT_TRUE(std::isfinite(frame.gravity.x));
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, frame.tap_impulse);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 1.0F, frame.shake_energy);
  state.tap_impulse = 0.9F;
  for (std::uint64_t i = 0; i < 10000U; ++i) {
    input.submit_motion(state, 2000U + i);
  }
  frame = input.consume(13000U);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.9F, frame.tap_impulse);
  TEST_ASSERT_EQUAL_UINT32(9999U, input.stats().coalesced_taps);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, input.consume(14000U).tap_impulse);
}

void test_events_expire_even_if_continuous_samples_are_fresh() {
  InputAccumulator input;
  auto state = motion();
  state.tap_impulse = 0.9F;
  input.submit_motion(state, 1000U);
  state.tap_impulse = 0.0F;
  input.submit_motion(state, 300000U);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, input.consume(300001U).tap_impulse);
}

void test_new_events_cannot_refresh_expired_pending_peaks() {
  InputAccumulator input;
  auto state = motion();
  state.tap_impulse = 0.9F;
  input.submit_motion(state, 1000U);
  TouchFrame touch{};
  touch.available = true;
  touch.timestamp_us = 1000U;
  touch.event_combo = true;
  touch.noise_event = true;
  touch.noise_impulse = 0.8F;
  input.submit_touch(touch);

  // Acquisition resumes after both pending events expired, before a model tick consumed them.
  state.tap_impulse = 0.2F;
  input.submit_motion(state, 300000U);
  touch.timestamp_us = 200000U;
  touch.noise_event = false;
  touch.noise_impulse = 0.1F;
  input.submit_touch(touch);
  const auto frame = input.consume(300001U);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.2F, frame.tap_impulse);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.1F, frame.noise_impulse);
  TEST_ASSERT_FALSE(frame.noise_event);
  TEST_ASSERT_TRUE(frame.cap_combo_event);
  TEST_ASSERT_EQUAL_UINT32(0U, input.stats().coalesced_taps);
  TEST_ASSERT_EQUAL_UINT32(0U, input.stats().coalesced_contacts);
  const auto consumed = input.consume(300002U);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, consumed.tap_impulse);
  TEST_ASSERT_FLOAT_WITHIN(0.0001F, 0.0F, consumed.noise_impulse);
  TEST_ASSERT_FALSE(consumed.cap_combo_event);
}

void test_periodic_deadline_preserves_phase_and_skips_backlog() {
  PeriodicDeadline gate(16667U);
  gate.reset(100U);
  TEST_ASSERT_TRUE(gate.poll(100U).due);
  TEST_ASSERT_FALSE(gate.poll(101U).due);
  TEST_ASSERT_TRUE(gate.poll(17000U).due);
  TEST_ASSERT_EQUAL_UINT64(33434U, gate.next_us());
  const auto late = gate.poll(1000000U);
  TEST_ASSERT_TRUE(late.due);
  TEST_ASSERT_EQUAL_UINT64(57U, late.skipped);
  TEST_ASSERT_FALSE(gate.poll(1000000U).due);
  TEST_ASSERT_TRUE(gate.next_us() > 1000000U);
}

void test_deadline_handles_zero_period_and_uint64_limits() {
  PeriodicDeadline gate(0U);
  gate.reset(0U);
  const auto result = gate.poll(std::numeric_limits<std::uint64_t>::max());
  TEST_ASSERT_TRUE(result.due);
  TEST_ASSERT_EQUAL_UINT64(std::numeric_limits<std::uint64_t>::max(), result.skipped);
  TEST_ASSERT_FALSE(gate.poll(std::numeric_limits<std::uint64_t>::max()).due);
  gate.reset(std::numeric_limits<std::uint64_t>::max(), false);
  TEST_ASSERT_FALSE(gate.poll(std::numeric_limits<std::uint64_t>::max()).due);
}

} // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_tap_survives_later_samples_and_is_consumed_once);
  RUN_TEST(test_touch_bursts_coalesce_without_losing_position);
  RUN_TEST(test_stale_sensor_stops_disturbance_without_false_rotation);
  RUN_TEST(test_touch_loss_and_reset_do_not_repeat_events);
  RUN_TEST(test_duplicate_and_out_of_order_samples_cannot_replay_events);
  RUN_TEST(test_non_finite_input_is_neutral_and_bursts_stay_bounded);
  RUN_TEST(test_events_expire_even_if_continuous_samples_are_fresh);
  RUN_TEST(test_new_events_cannot_refresh_expired_pending_peaks);
  RUN_TEST(test_periodic_deadline_preserves_phase_and_skips_backlog);
  RUN_TEST(test_deadline_handles_zero_period_and_uint64_limits);
  return UNITY_END();
}
