#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <espsand/render/output_limiter.hpp>
#include <espsand/render/world_renderer.hpp>

namespace espsand::render {

enum class PresentationMode : std::uint8_t {
  kRaw = 0,
  kLegacy,
  kMotion,
};

struct PresentationConfig {
  RenderConfig projection{};
  PresentationMode mode = PresentationMode::kMotion;
  std::uint8_t persistence_q8 = 56;
  std::uint8_t brightness = 255;
};

inline constexpr std::size_t kMaxOverlayMarkers = 8;

struct OverlayMarker {
  // Logical cell centres in Q8, matching ecology's bounded fixed-point coordinates.
  std::uint16_t x_q8 = 0;
  std::uint16_t y_q8 = 0;
  io::Rgb colour{};
  std::uint8_t strength = 255;
  bool active = false;
  bool emissive = true;
  bool subpixel = true;
};

struct OverlayFrame {
  std::array<OverlayMarker, kMaxOverlayMarkers> markers{};
  std::uint16_t reactions_applied = 0;
};

struct PresentationStats {
  std::uint16_t afterglow_pixels = 0;
  std::uint16_t fresh_pixels = 0;
  std::uint16_t overlay_pixels = 0;
  std::uint16_t hdr_pixels = 0;
  std::uint16_t lit_pixels = 0;
};

struct PresentationResult {
  // frame is the requested code frame; limited_frame includes the exact central scalar decision.
  io::Frame8x8 frame{};
  io::Frame8x8 limited_frame{};
  RenderStats render_stats{};
  OutputDecision output{};
  PresentationStats stats{};
};

// Host and firmware share this presentation path. Repeated calls at a tick are idempotent;
// presentation is never Model state. Reset explicitly on scene/seed reset or mode changes.
class ScenePresentation {
public:
  void reset() noexcept;
  PresentationResult render(const sim::World& world, std::uint64_t tick,
                            const PresentationConfig& config = {},
                            const OverlayFrame& overlays = {}) noexcept;

private:
  WorldRenderer renderer_{};
  OutputLimiter limiter_{};
  io::Frame8x8 previous_{};
  io::Frame8x8 current_{};
  std::array<sim::MaterialId, io::kMatrixPixels> previous_material_{};
  std::array<sim::MaterialId, io::kMatrixPixels> current_material_{};
  std::uint64_t tick_ = 0;
  bool has_current_ = false;
  bool has_previous_ = false;
};

} // namespace espsand::render
