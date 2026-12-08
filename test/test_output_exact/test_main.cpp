#include <unity.h>

#include <cstdint>

#include <espsand/render/output_limiter.hpp>

namespace {

using espsand::io::Frame8x8;
using espsand::render::OutputLimiter;
using espsand::render::OutputPolicy;
using espsand::render::apply_output_brightness;
using espsand::render::output_channel;

std::uint32_t sum(const Frame8x8& frame) {
  std::uint32_t total = 0;
  for (const auto& pixel : frame) {
    total += pixel.r + pixel.g + pixel.b;
  }
  return total;
}

void test_output_transform_matches_pinned_driver_for_all_channel_scalars() {
  for (unsigned brightness = 0; brightness < 256U; ++brightness) {
    const auto stored = static_cast<std::uint8_t>(brightness + 1U);
    for (unsigned value = 0; value < 256U; ++value) {
      const unsigned expected = stored == 0U ? value : ((value * stored) >> 8U);
      TEST_ASSERT_EQUAL_UINT8(expected, output_channel(static_cast<std::uint8_t>(value),
                                                      static_cast<std::uint8_t>(brightness)));
    }
  }
}

void test_exact_emission_closes_estimate_rounding_hole() {
  Frame8x8 frame{};
  for (std::size_t i = 0; i < 61U; ++i) {
    frame[i] = {227U, 227U, 227U};
  }
  frame[61U] = {227U, 0U, 0U};
  // The old estimate admitted scalar25: estimated4095, actual184*23=4232 code units.
  TEST_ASSERT_EQUAL_UINT32(4232U, sum(apply_output_brightness(frame, 25U)));
  const auto decision = OutputLimiter{}.limit(frame, 255U);
  TEST_ASSERT_TRUE(decision.applied_brightness < 25U);
  TEST_ASSERT_TRUE(decision.load_limited);
  TEST_ASSERT_TRUE(decision.estimated_frame_load <= 4096U);
  TEST_ASSERT_TRUE(decision.emitted_frame_load <= 4096U);
  TEST_ASSERT_EQUAL_UINT32(decision.emitted_frame_load,
                           sum(apply_output_brightness(frame, decision.applied_brightness)));
}

void test_uniform_and_partial_channel_populations_respect_exact_budget() {
  OutputLimiter limiter;
  for (unsigned value = 1; value < 256U; ++value) {
    for (unsigned channels = 1; channels <= 192U; ++channels) {
      Frame8x8 frame{};
      for (unsigned i = 0; i < channels; ++i) {
        auto& pixel = frame[i / 3U];
        if (i % 3U == 0U) {
          pixel.r = static_cast<std::uint8_t>(value);
        } else if (i % 3U == 1U) {
          pixel.g = static_cast<std::uint8_t>(value);
        } else {
          pixel.b = static_cast<std::uint8_t>(value);
        }
      }
      const auto decision = limiter.limit(frame, 255U);
      TEST_ASSERT_TRUE(decision.emitted_frame_load <= 4096U);
      TEST_ASSERT_TRUE(decision.estimated_frame_load <= 4096U);
      TEST_ASSERT_EQUAL_UINT32(decision.emitted_frame_load,
                               sum(apply_output_brightness(frame, decision.applied_brightness)));
    }
  }
}

void test_random_output_policies_and_dense_frames_are_bounded() {
  std::uint32_t state = 0x1538A11U;
  const auto next = [&state]() {
    state = state * 1664525U + 1013904223U;
    return state;
  };
  for (unsigned run = 0; run < 5000U; ++run) {
    Frame8x8 frame{};
    for (auto& pixel : frame) {
      pixel = {static_cast<std::uint8_t>(next() >> 24U),
               static_cast<std::uint8_t>(next() >> 24U),
               static_cast<std::uint8_t>(next() >> 24U)};
    }
    const auto ceiling = static_cast<std::uint8_t>(next() >> 24U);
    const auto requested = static_cast<std::uint8_t>(next() >> 24U);
    const auto budget = next() % 50000U;
    const auto decision = OutputLimiter(OutputPolicy{ceiling, budget}).limit(frame, requested);
    TEST_ASSERT_TRUE(decision.applied_brightness <= ceiling);
    TEST_ASSERT_TRUE(decision.applied_brightness <= requested);
    TEST_ASSERT_TRUE(decision.emitted_frame_load <= budget);
    TEST_ASSERT_TRUE(decision.estimated_frame_load <= budget);
  }
}

void test_sparse_full_code_and_fail_dark_behavior_are_preserved() {
  Frame8x8 frame{};
  frame[1] = {255U, 32U, 17U};
  const auto full = OutputLimiter{}.limit(frame, 255U);
  TEST_ASSERT_EQUAL_UINT8(255U, full.applied_brightness);
  TEST_ASSERT_EQUAL_UINT32(304U, full.emitted_frame_load);
  const auto dark = OutputLimiter(OutputPolicy{255U, 0U}).limit(frame, 255U);
  TEST_ASSERT_EQUAL_UINT8(0U, dark.applied_brightness);
  TEST_ASSERT_EQUAL_UINT32(0U, dark.emitted_frame_load);
}

} // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_output_transform_matches_pinned_driver_for_all_channel_scalars);
  RUN_TEST(test_exact_emission_closes_estimate_rounding_hole);
  RUN_TEST(test_uniform_and_partial_channel_populations_respect_exact_budget);
  RUN_TEST(test_random_output_policies_and_dense_frames_are_bounded);
  RUN_TEST(test_sparse_full_code_and_fail_dark_behavior_are_preserved);
  return UNITY_END();
}
