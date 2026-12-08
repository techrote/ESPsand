#include <espsand/render/scene_presentation.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include <espsand/render/scene_effects.hpp>

namespace espsand::render {
namespace {

bool lit(const io::Rgb& colour) noexcept {
  return colour.r != 0U || colour.g != 0U || colour.b != 0U;
}

bool hdr(const io::Rgb& colour) noexcept {
  return colour.r > kOrdinaryDisplayCeiling || colour.g > kOrdinaryDisplayCeiling ||
         colour.b > kOrdinaryDisplayCeiling;
}

std::uint8_t decay(std::uint8_t value, std::uint8_t weight) noexcept {
  // Floor, rather than round-to-nearest, guarantees that the last code step decays to black.
  return static_cast<std::uint8_t>((static_cast<std::uint32_t>(value) * weight) / 255U);
}

std::uint8_t blend(std::uint8_t current, std::uint8_t previous, std::uint8_t weight) noexcept {
  return static_cast<std::uint8_t>((static_cast<std::uint32_t>(current) * (255U - weight) +
                                    static_cast<std::uint32_t>(previous) * weight + 127U) /
                                   255U);
}

sim::MaterialId dominant(const sim::World& world, std::size_t output_index) noexcept {
  const auto x = static_cast<int>((output_index % io::kMatrixWidth) * 2U);
  const auto y = static_cast<int>((output_index / io::kMatrixWidth) * 2U);
  std::array<std::uint16_t, sim::kMaterialCount> mass{};
  for (int dy = 0; dy < 2; ++dy) {
    for (int dx = 0; dx < 2; ++dx) {
      const auto* cell = world.try_cell(x + dx, y + dy);
      if (cell != nullptr && sim::is_valid_material(cell->material)) {
        mass[sim::material_index(cell->material)] = static_cast<std::uint16_t>(
            mass[sim::material_index(cell->material)] + cell->mass);
      }
    }
  }
  sim::MaterialId result = sim::MaterialId::kEmpty;
  std::uint16_t most = 0;
  for (std::size_t i = 1U; i < mass.size(); ++i) {
    if (mass[i] > most) {
      result = static_cast<sim::MaterialId>(i);
      most = mass[i];
    }
  }
  return result;
}

void clamp_ordinary(io::Rgb& colour) noexcept {
  colour.r = std::min(colour.r, kOrdinaryDisplayCeiling);
  colour.g = std::min(colour.g, kOrdinaryDisplayCeiling);
  colour.b = std::min(colour.b, kOrdinaryDisplayCeiling);
}

void reaction_highlight(io::Frame8x8& frame, const sim::World& world,
                        std::uint16_t reactions_applied) noexcept {
  if (reactions_applied == 0U) {
    return;
  }
  const sim::Cell* hottest = nullptr;
  std::size_t hottest_index = 0;
  for (std::size_t i = 0; i < sim::kWorldCapacity; ++i) {
    const auto& cell = world.cells()[i];
    if (cell.mass == 0U || (cell.material != sim::MaterialId::kSteam &&
                            cell.material != sim::MaterialId::kFire)) {
      continue;
    }
    if (hottest == nullptr || cell.temperature > hottest->temperature) {
      hottest = &cell;
      hottest_index = i;
    }
  }
  if (hottest != nullptr) {
    const auto x = (hottest_index % sim::kWorldWidth) / 2U;
    const auto y = (hottest_index / sim::kWorldWidth) / 2U;
    auto& pixel = frame[y * io::kMatrixWidth + x];
    pixel.r = std::max<std::uint8_t>(pixel.r, 240U);
    pixel.g = std::max<std::uint8_t>(pixel.g, 220U);
    pixel.b = std::max<std::uint8_t>(pixel.b, 180U);
  }
}

void apply_marker(io::Frame8x8& frame, const OverlayMarker& marker) noexcept {
  if (!marker.active || marker.strength == 0U ||
      marker.x_q8 > (sim::kWorldWidth - 1U) * 256U ||
      marker.y_q8 > (sim::kWorldHeight - 1U) * 256U) {
    return;
  }
  io::Rgb colour = marker.colour;
  if (!marker.emissive) {
    clamp_ordinary(colour);
  }
  if (!marker.subpixel) {
    const auto x = static_cast<std::size_t>(marker.x_q8 / 512U);
    const auto y = static_cast<std::size_t>(marker.y_q8 / 512U);
    auto& pixel = frame[y * io::kMatrixWidth + x];
    pixel.r = std::max(pixel.r, decay(colour.r, marker.strength));
    pixel.g = std::max(pixel.g, decay(colour.g, marker.strength));
    pixel.b = std::max(pixel.b, decay(colour.b, marker.strength));
    return;
  }
  // Logical centres map onto physical LED centres. Clamp at the physical border so a marker
  // never loses brightness merely because it reaches an edge or corner.
  const int px = std::clamp(static_cast<int>(marker.x_q8) / 2 - 64, 0,
                            static_cast<int>((io::kMatrixWidth - 1U) * 256U));
  const int py = std::clamp(static_cast<int>(marker.y_q8) / 2 - 64, 0,
                            static_cast<int>((io::kMatrixHeight - 1U) * 256U));
  const auto base_x = static_cast<std::size_t>(px / 256);
  const auto base_y = static_cast<std::size_t>(py / 256);
  const auto fraction_x = static_cast<std::uint16_t>(px % 256);
  const auto fraction_y = static_cast<std::uint16_t>(py % 256);
  for (std::size_t dy = 0; dy < 2U; ++dy) {
    const std::uint32_t wy = dy == 0U ? 256U - fraction_y : fraction_y;
    for (std::size_t dx = 0; dx < 2U; ++dx) {
      const std::uint32_t wx = dx == 0U ? 256U - fraction_x : fraction_x;
      const std::uint32_t weight = (wx * wy * marker.strength + 32768U) / 65536U;
      if (weight == 0U) {
        continue;
      }
      const auto x = std::min(base_x + dx, io::kMatrixWidth - 1U);
      const auto y = std::min(base_y + dy, io::kMatrixHeight - 1U);
      auto& pixel = frame[y * io::kMatrixWidth + x];
      pixel.r = std::max(pixel.r, static_cast<std::uint8_t>((colour.r * weight + 127U) / 255U));
      pixel.g = std::max(pixel.g, static_cast<std::uint8_t>((colour.g * weight + 127U) / 255U));
      pixel.b = std::max(pixel.b, static_cast<std::uint8_t>((colour.b * weight + 127U) / 255U));
    }
  }
}

} // namespace

void ScenePresentation::reset() noexcept {
  previous_ = {};
  current_ = {};
  previous_material_ = {};
  current_material_ = {};
  tick_ = 0;
  has_current_ = false;
  has_previous_ = false;
}

PresentationResult ScenePresentation::render(const sim::World& world, std::uint64_t tick,
                                              const PresentationConfig& config,
                                              const OverlayFrame& overlays) noexcept {
  if (has_current_ && (tick < tick_ || tick - tick_ > 8U)) {
    // Seeking across a replay or a long presentation gap must not smear unrelated states.
    reset();
  }
  if (has_current_ && tick != tick_) {
    previous_ = current_;
    previous_material_ = current_material_;
    has_previous_ = true;
  }
  tick_ = tick;
  const auto projected = renderer_.render(world, config.projection);
  PresentationResult result{};
  result.frame = projected.frame;
  result.render_stats = projected.stats;
  for (std::size_t i = 0; i < io::kMatrixPixels; ++i) {
    current_material_[i] = dominant(world, i);
  }
  if (has_previous_ && config.projection.mode == RenderMode::kBeauty) {
    if (config.mode == PresentationMode::kLegacy) {
      blend_with_previous(result.frame, previous_, config.persistence_q8);
    } else if (config.mode == PresentationMode::kMotion) {
      const auto weight = std::min<std::uint8_t>(config.persistence_q8, 192U);
      for (std::size_t i = 0; i < io::kMatrixPixels; ++i) {
        auto& colour = result.frame[i];
        if (!lit(colour)) {
          colour = {decay(previous_[i].r, weight), decay(previous_[i].g, weight),
                    decay(previous_[i].b, weight)};
          if (lit(colour)) {
            ++result.stats.afterglow_pixels;
          }
          clamp_ordinary(colour);
        } else if (hdr(colour) || !lit(previous_[i]) ||
                   current_material_[i] != previous_material_[i]) {
          // New matter, reactions and identity changes arrive immediately. Do not muddy a
          // blue-to-orange reaction front or attenuate a newly arrived one-cell particle.
          ++result.stats.fresh_pixels;
        } else {
          colour = {blend(colour.r, previous_[i].r, weight),
                    blend(colour.g, previous_[i].g, weight),
                    blend(colour.b, previous_[i].b, weight)};
          clamp_ordinary(colour);
        }
      }
    }
  }
  // History contains base material only. Moving organisms and reaction flashes never trail.
  current_ = result.frame;
  has_current_ = true;
  if (config.projection.mode == RenderMode::kBeauty) {
    reaction_highlight(result.frame, world, overlays.reactions_applied);
    for (const auto& marker : overlays.markers) {
      apply_marker(result.frame, marker);
    }
  }
  for (std::size_t i = 0; i < io::kMatrixPixels; ++i) {
    const auto& colour = result.frame[i];
    if (colour.r != current_[i].r || colour.g != current_[i].g || colour.b != current_[i].b) {
      ++result.stats.overlay_pixels;
    }
    if (lit(colour)) {
      ++result.stats.lit_pixels;
    }
    if (hdr(colour)) {
      ++result.stats.hdr_pixels;
    }
  }
  result.output = limiter_.limit(result.frame, config.brightness);
  result.limited_frame = apply_output_brightness(result.frame, result.output.applied_brightness);
  return result;
}

} // namespace espsand::render
