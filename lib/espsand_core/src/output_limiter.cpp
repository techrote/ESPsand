#include <espsand/render/output_limiter.hpp>

#include <algorithm>
#include <cstdint>

namespace espsand::render {
namespace {

std::uint32_t frame_channel_sum(const io::Frame8x8& frame) noexcept {
  std::uint32_t sum = 0;
  for (const io::Rgb& pixel : frame) {
    sum += pixel.r;
    sum += pixel.g;
    sum += pixel.b;
  }
  return sum;
}

std::uint32_t estimate_load(std::uint32_t channel_sum, std::uint8_t brightness) noexcept {
  return (channel_sum * static_cast<std::uint32_t>(brightness) + 127U) / 255U;
}

std::uint32_t emitted_load(const io::Frame8x8& frame, std::uint8_t brightness) noexcept {
  std::uint32_t sum = 0;
  for (const auto& pixel : frame) {
    sum += output_channel(pixel.r, brightness);
    sum += output_channel(pixel.g, brightness);
    sum += output_channel(pixel.b, brightness);
  }
  return sum;
}

} // namespace

io::Frame8x8 apply_output_brightness(const io::Frame8x8& frame,
                                    std::uint8_t brightness) noexcept {
  io::Frame8x8 output{};
  for (std::size_t i = 0; i < frame.size(); ++i) {
    output[i] = {output_channel(frame[i].r, brightness), output_channel(frame[i].g, brightness),
                 output_channel(frame[i].b, brightness)};
  }
  return output;
}

OutputLimiter::OutputLimiter(OutputPolicy policy) noexcept : policy_(policy) {}

void OutputLimiter::set_policy(OutputPolicy policy) noexcept {
  policy_ = policy;
}

const OutputPolicy& OutputLimiter::policy() const noexcept {
  return policy_;
}

OutputDecision OutputLimiter::limit(const io::Frame8x8& frame,
                                    std::uint8_t requested_brightness) const noexcept {
  OutputDecision decision{};
  decision.requested_brightness = requested_brightness;
  decision.frame_channel_sum = frame_channel_sum(frame);

  std::uint8_t applied = std::min(requested_brightness, policy_.brightness_ceiling);
  decision.ceiling_limited = applied != requested_brightness;

  if (decision.frame_channel_sum != 0U && policy_.frame_load_limit != 0U) {
    const std::uint32_t current_load = estimate_load(decision.frame_channel_sum, applied);
    if (current_load > policy_.frame_load_limit) {
      const std::uint64_t allowed_numerator =
          static_cast<std::uint64_t>(policy_.frame_load_limit) * 255U;
      const std::uint32_t allowed =
          static_cast<std::uint32_t>(allowed_numerator / decision.frame_channel_sum);
      applied = static_cast<std::uint8_t>(std::min<std::uint32_t>(applied, allowed));
      decision.load_limited = true;
    }
  } else if (policy_.frame_load_limit == 0U && decision.frame_channel_sum != 0U) {
    applied = 0;
    decision.load_limited = true;
  }

  // The aggregate estimate alone is insufficient: NeoPixel's (b+1)/256 quantization can
  // exceed b/255 for some channel mixtures. Keep the existing estimate envelope and tighten
  // the scalar only when the exact emitted RGB codes would also exceed the same limit.
  if (emitted_load(frame, applied) > policy_.frame_load_limit) {
    std::uint16_t low = 0;
    std::uint16_t high = applied;
    while (low < high) {
      const auto mid = static_cast<std::uint16_t>((low + high + 1U) / 2U);
      if (emitted_load(frame, static_cast<std::uint8_t>(mid)) <= policy_.frame_load_limit) {
        low = mid;
      } else {
        high = static_cast<std::uint16_t>(mid - 1U);
      }
    }
    applied = static_cast<std::uint8_t>(low);
    decision.load_limited = true;
  }

  decision.applied_brightness = applied;
  decision.estimated_frame_load = estimate_load(decision.frame_channel_sum, applied);
  decision.emitted_frame_load = emitted_load(frame, applied);
  return decision;
}

} // namespace espsand::render
