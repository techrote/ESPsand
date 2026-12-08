#include <espsand/render/world_renderer.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include <espsand/sim/ecology_scenes.hpp>
#include <espsand/sim/materials.hpp>

namespace espsand::render {
namespace {

struct LinearRgb {
  std::uint32_t r = 0;
  std::uint32_t g = 0;
  std::uint32_t b = 0;
};

struct MaterialStyle {
  LinearRgb base{};
  std::uint8_t priority = 0;
};

constexpr std::array<MaterialStyle, sim::kMaterialCount> kStyles{{
    {{0, 0, 0}, 0},
    {{520, 520, 580}, 48},
    {{240, 70, 25}, 112},
    {{50, 520, 1700}, 72},
    {{760, 360, 70}, 64},
    {{3200, 780, 70}, 232},
    {{1050, 1500, 1900}, 192},
    {{280, 230, 360}, 104},
    {{3800, 1900, 260}, 255},
    {{1900, 1550, 620}, 216},
    {{1350, 2100, 260}, 200},
    {{160, 1450, 180}, 176},
    {{1650, 900, 220}, 104},   // sand: granular ochre
    {{60, 1500, 1250}, 80},    // brine: teal, separate from blue water
    {{1250, 520, 2200}, 136},  // crystal: violet facets
    {{480, 1250, 1850}, 116},  // ice: pale blue
    {{1500, 180, 1000}, 128},  // gel: cohesive magenta
    {{1600, 560, 120}, 128},   // root: ochre
    {{1250, 1000, 1750}, 144}, // mycelium: pale violet
    {{80, 1800, 900}, 144},    // algae: green/cyan
    {{950, 100, 900}, 144},    // biofilm: quiet magenta, real aux activity below
    {{1550, 1150, 440}, 96},   // wax: unburned cream
}};

constexpr MaterialStyle kUnknownStyle{{380, 0, 380}, 80};
constexpr std::uint32_t kToneKnee = 1024U;
constexpr std::int16_t kHotLavaPseudoHdrTemperature = 600;
constexpr std::int16_t kHotSteamPseudoHdrTemperature = 300;

const MaterialStyle& style_for(sim::MaterialId material, bool& valid) noexcept {
  valid = sim::is_valid_material(material);
  if (!valid) {
    return kUnknownStyle;
  }
  return kStyles[sim::material_index(material)];
}

bool cell_uses_pseudo_hdr(const sim::Cell& cell) noexcept {
  if (cell.mass == 0U) {
    return false;
  }
  if (cell.material == sim::MaterialId::kFire) {
    return true;
  }
  if (cell.material == sim::MaterialId::kLava) {
    return cell.temperature >= kHotLavaPseudoHdrTemperature;
  }
  if (cell.material == sim::MaterialId::kSteam) {
    return cell.temperature >= kHotSteamPseudoHdrTemperature;
  }
  return false;
}

LinearRgb shade_cell(const sim::Cell& cell, const MaterialStyle& style) noexcept {
  LinearRgb color = style.base;

  if (cell.material == sim::MaterialId::kTracer) {
    const std::uint32_t concentration = cell.aux;
    color.r += concentration * 4U;
    color.g += concentration * 2U;
    color.b = color.b > concentration ? color.b - concentration : 0U;
  }

  if (cell.material == sim::MaterialId::kMoss || cell.material == sim::MaterialId::kAlgae) {
    color.g += static_cast<std::uint32_t>(cell.aux) * 3U;
  }

  if (cell.material == sim::MaterialId::kBiofilm) {
    // aux is physiological excitation supplied by ecology, never a renderer oscillator.
    color.r += static_cast<std::uint32_t>(cell.aux) * 3U;
    color.g += static_cast<std::uint32_t>(cell.aux) * 5U;
    color.b += static_cast<std::uint32_t>(cell.aux) * 6U;
  }

  if (cell.material == sim::MaterialId::kRoot || cell.material == sim::MaterialId::kMycelium) {
    // aux records real recent resource uptake. Keep this restrained and inside the ordinary
    // domain; a root is not an emissive source merely because it is metabolically active.
    color.g += static_cast<std::uint32_t>(cell.aux) * 2U;
  }

  const std::uint32_t heat =
      cell.temperature > 0 ? std::min<std::uint32_t>(cell.temperature, 2048U) : 0U;
  color.r += heat;
  color.g += heat / 2U;
  color.b += heat / 8U;
  const auto* material = sim::material_info(cell.material);
  if (material != nullptr && material->category == sim::MaterialCategory::kBiomass &&
      (cell.flags & sim::kEcologyDormantFlag) != 0U) {
    color.r /= 4U;
    color.g /= 4U;
    color.b /= 4U;
  }
  return color;
}

std::uint8_t importance_for(const sim::Cell& cell, const MaterialStyle& style) noexcept {
  const std::uint32_t heat =
      cell.temperature > 0 ? std::min<std::uint32_t>(cell.temperature / 16, 63U) : 0U;
  const std::uint32_t aux_bonus =
      (cell.material == sim::MaterialId::kTracer || cell.material == sim::MaterialId::kMoss)
          ? cell.aux / 8U
          : 0U;
  return static_cast<std::uint8_t>(
      std::min<std::uint32_t>(255U, static_cast<std::uint32_t>(style.priority) + heat + aux_bonus));
}

std::uint8_t accent_weight(std::uint8_t importance) noexcept {
  if (importance >= 240U) {
    return 192U;
  }
  if (importance >= 210U) {
    return 160U;
  }
  if (importance >= 175U) {
    return 128U;
  }
  if (importance >= 145U) {
    return 96U;
  }
  return 0U;
}

std::uint32_t lerp_channel(std::uint32_t base, std::uint32_t accent, std::uint8_t weight) noexcept {
  const std::uint32_t inverse = 255U - weight;
  return (base * inverse + accent * weight + 127U) / 255U;
}

void scale_color_q8(LinearRgb& color, std::uint16_t scale_q8) noexcept {
  color.r = (color.r * scale_q8 + 128U) / 256U;
  color.g = (color.g * scale_q8 + 128U) / 256U;
  color.b = (color.b * scale_q8 + 128U) / 256U;
}

// clang-format off
std::uint16_t coverage_scale_q8(std::uint8_t occupied_samples) noexcept {
  // A partially occupied logical 2x2 block must not project as a fully filled physical LED.
  // Keep thin one-cell structures visible while preserving a clear difference between 1/4 and 4/4 fill.
  constexpr std::array<std::uint16_t, 5> kCoverageScale{{0U, 136U, 176U, 216U, 256U}};
  return kCoverageScale[std::min<std::size_t>(occupied_samples, 4U)];
}

bool structural_material(sim::MaterialId material) noexcept {
  return material == sim::MaterialId::kWater || material == sim::MaterialId::kOil ||
         material == sim::MaterialId::kLava || material == sim::MaterialId::kMoss ||
         material == sim::MaterialId::kBrine || material == sim::MaterialId::kGel ||
         material == sim::MaterialId::kRoot || material == sim::MaterialId::kMycelium ||
         material == sim::MaterialId::kAlgae || material == sim::MaterialId::kBiofilm;
}

sim::MaterialId dominant_material_for_block(const sim::World& world, std::size_t out_x,
                                            std::size_t out_y) noexcept {
  std::array<std::uint16_t, sim::kMaterialCount> mass{};
  const std::size_t base_x = out_x * 2U;
  const std::size_t base_y = out_y * 2U;
  for (std::size_t local_y = 0; local_y < 2U; ++local_y) {
    for (std::size_t local_x = 0; local_x < 2U; ++local_x) {
      const sim::Cell* cell = world.try_cell(static_cast<int>(base_x + local_x),
                                             static_cast<int>(base_y + local_y));
      if (cell == nullptr || cell->material == sim::MaterialId::kEmpty || cell->mass == 0U ||
          !sim::is_valid_material(cell->material)) {
        continue;
      }
      const std::size_t index = sim::material_index(cell->material);
      mass[index] = static_cast<std::uint16_t>(mass[index] + cell->mass);
    }
  }

  sim::MaterialId dominant = sim::MaterialId::kEmpty;
  std::uint16_t dominant_mass = 0;
  for (std::size_t index = 1; index < sim::kMaterialCount; ++index) {
    if (mass[index] > dominant_mass) {
      dominant_mass = mass[index];
      dominant = static_cast<sim::MaterialId>(index);
    }
  }
  return dominant;
}

sim::MaterialId cached_dominant(
    const sim::World& world, std::array<sim::MaterialId, io::kMatrixPixels>& dominant,
    std::size_t out_x, std::size_t out_y) noexcept {
  auto& entry = dominant[out_y * io::kMatrixWidth + out_x];
  if (entry == sim::MaterialId::kCount) {
    entry = dominant_material_for_block(world, out_x, out_y);
  }
  return entry;
}

std::uint8_t same_material_neighbors(
    const sim::World& world, std::array<sim::MaterialId, io::kMatrixPixels>& dominant, std::size_t out_x,
                                     std::size_t out_y, sim::MaterialId material) noexcept {
  constexpr std::array<std::array<int, 2>, 4> kDirections{{
      {{1, 0}},
      {{-1, 0}},
      {{0, 1}},
      {{0, -1}},
  }};
  std::uint8_t count = 0;
  for (const auto& direction : kDirections) {
    const int neighbor_x = static_cast<int>(out_x) + direction[0];
    const int neighbor_y = static_cast<int>(out_y) + direction[1];
    if (neighbor_x < 0 || neighbor_y < 0 ||
        neighbor_x >= static_cast<int>(io::kMatrixWidth) ||
        neighbor_y >= static_cast<int>(io::kMatrixHeight)) {
      continue;
    }
    if (cached_dominant(world, dominant, static_cast<std::size_t>(neighbor_x),
                         static_cast<std::size_t>(neighbor_y)) == material) {
      ++count;
    }
  }
  return count;
}

std::uint16_t motion_for_block(const sim::World& world, std::size_t out_x, std::size_t out_y,
                               sim::MaterialId material) noexcept {
  const std::size_t base_x = out_x * 2U;
  const std::size_t base_y = out_y * 2U;
  std::uint16_t motion = 0;
  for (std::size_t local_y = 0; local_y < 2U; ++local_y) {
    for (std::size_t local_x = 0; local_x < 2U; ++local_x) {
      const sim::Cell* cell = world.try_cell(static_cast<int>(base_x + local_x),
                                             static_cast<int>(base_y + local_y));
      if (cell == nullptr || cell->material != material || cell->mass == 0U) {
        continue;
      }
      motion = static_cast<std::uint16_t>(
          motion + std::abs(static_cast<int>(cell->motion_x)) +
          std::abs(static_cast<int>(cell->motion_y)));
    }
  }
  return motion;
}

std::uint16_t structural_scale_q8(const sim::World& world,
    std::array<sim::MaterialId, io::kMatrixPixels>& dominant, std::size_t out_x,
                                  std::size_t out_y, sim::MaterialId material) noexcept {
  if (!structural_material(material)) {
    return 256U;
  }
  constexpr std::array<std::uint16_t, 4> kGrainScale{{238U, 248U, 258U, 268U}};
  const std::size_t phase =
      (out_x * 3U + out_y * 5U + sim::material_index(material) * 7U) % kGrainScale.size();
  const std::uint8_t same_neighbors = same_material_neighbors(world, dominant, out_x, out_y, material);
  const std::uint16_t edge_bonus = static_cast<std::uint16_t>((4U - same_neighbors) * 5U);
  const std::uint16_t motion_bonus =
      std::min<std::uint16_t>(18U, motion_for_block(world, out_x, out_y, material) / 3U);
  return static_cast<std::uint16_t>(
      std::min<std::uint16_t>(292U, kGrainScale[phase] + edge_bonus + motion_bonus));
}
// clang-format on

std::uint8_t tone_map(std::uint32_t linear, std::uint16_t exposure_q8) noexcept {
  const std::uint64_t scaled = (static_cast<std::uint64_t>(linear) * exposure_q8 + 128U) / 256U;
  if (scaled == 0U) {
    return 0;
  }
  const std::uint64_t mapped = (scaled * 255U) / (scaled + kToneKnee);
  return static_cast<std::uint8_t>(std::min<std::uint64_t>(255U, mapped));
}

io::Rgb tone_map(const LinearRgb& color, std::uint16_t exposure_q8) noexcept {
  return {tone_map(color.r, exposure_q8), tone_map(color.g, exposure_q8),
          tone_map(color.b, exposure_q8)};
}

std::uint8_t ordinary_channel(std::uint8_t value) noexcept {
  const std::uint16_t half = static_cast<std::uint16_t>(value + 1U) / 2U;
  return static_cast<std::uint8_t>(std::min<std::uint16_t>(kOrdinaryDisplayCeiling, half));
}

io::Rgb apply_display_domain(io::Rgb color, bool pseudo_hdr) noexcept {
  if (pseudo_hdr) {
    return color;
  }
  color.r = ordinary_channel(color.r);
  color.g = ordinary_channel(color.g);
  color.b = ordinary_channel(color.b);
  return color;
}

bool reaches_pseudo_hdr(const io::Rgb& color) noexcept {
  return color.r >= kPseudoHdrFloor || color.g >= kPseudoHdrFloor || color.b >= kPseudoHdrFloor;
}

std::uint32_t temperature_magnitude(std::int16_t temperature) noexcept {
  const std::int32_t value = temperature;
  return static_cast<std::uint32_t>(value < 0 ? -value : value);
}

LinearRgb temperature_color(std::int16_t temperature) noexcept {
  if (temperature == 0) {
    return {};
  }
  if (temperature < 0) {
    const std::uint32_t magnitude =
        std::min<std::uint32_t>(temperature_magnitude(temperature), 2048U);
    return {0, magnitude / 3U, magnitude + 400U};
  }
  const std::uint32_t heat = std::min<std::uint32_t>(temperature, 2048U);
  return {heat + 800U, heat / 2U + 120U, heat / 12U};
}

struct SubpixelAccumulator {
  LinearRgb sum{};
  std::uint16_t weighted_mass = 0;
  std::uint16_t coverage = 0;
  std::uint8_t maximum_importance = 0;
  bool emissive = false;
};

std::uint16_t fractional_coverage(std::uint16_t coverage) noexcept {
  // Extend the accepted 1/4..4/4 occupancy curve continuously down to zero. A spill from one
  // subcell cannot acquire the brightness of a full LED merely by being the only contributor.
  if (coverage <= 256U) {
    return static_cast<std::uint16_t>((coverage * 136U + 128U) / 256U);
  }
  return static_cast<std::uint16_t>(std::min<std::uint32_t>(
      256U, 136U + ((static_cast<std::uint32_t>(coverage) - 256U) * 40U + 128U) / 256U));
}

RenderResult render_subpixel(const sim::World& world, const RenderConfig& config) noexcept {
  RenderResult result{};
  std::array<SubpixelAccumulator, io::kMatrixPixels> accumulation{};
  for (std::size_t y = 0; y < sim::kWorldHeight; ++y) {
    for (std::size_t x = 0; x < sim::kWorldWidth; ++x) {
      const sim::Cell& cell = world.cells()[y * sim::kWorldWidth + x];
      bool valid = false;
      const MaterialStyle& style = style_for(cell.material, valid);
      if (!valid) {
        ++result.stats.unknown_material_cells;
      }
      if (cell.material == sim::MaterialId::kEmpty || cell.mass == 0U) {
        continue;
      }
      const LinearRgb colour = shade_cell(cell, style);
      const int base_x = x == 0U ? -1 : static_cast<int>((x - 1U) / 2U);
      const int base_y = y == 0U ? -1 : static_cast<int>((y - 1U) / 2U);
      const std::uint16_t fraction_x = x % 2U == 0U ? 192U : 64U;
      const std::uint16_t fraction_y = y % 2U == 0U ? 192U : 64U;
      for (int dy = 0; dy < 2; ++dy) {
        const auto output_y = static_cast<std::size_t>(
            std::clamp(base_y + dy, 0, static_cast<int>(io::kMatrixHeight) - 1));
        const std::uint16_t wy = dy == 0 ? 256U - fraction_y : fraction_y;
        for (int dx = 0; dx < 2; ++dx) {
          const auto output_x = static_cast<std::size_t>(
              std::clamp(base_x + dx, 0, static_cast<int>(io::kMatrixWidth) - 1));
          const std::uint16_t wx = dx == 0 ? 256U - fraction_x : fraction_x;
          const auto weight = static_cast<std::uint16_t>((wx * wy) / 256U);
          const auto mass = static_cast<std::uint16_t>((cell.mass * weight + 127U) / 255U);
          auto& block = accumulation[output_y * io::kMatrixWidth + output_x];
          block.sum.r += colour.r * mass;
          block.sum.g += colour.g * mass;
          block.sum.b += colour.b * mass;
          block.weighted_mass = static_cast<std::uint16_t>(block.weighted_mass + mass);
          block.coverage = static_cast<std::uint16_t>(block.coverage + weight);
          // Only the principal contribution owns an emissive exemption; a faint neighbouring
          // spill never promotes ordinary substrate into the high code domain.
          if (weight >= 128U && cell_uses_pseudo_hdr(cell)) {
            block.emissive = true;
          }
          block.maximum_importance = std::max(block.maximum_importance, style.priority);
        }
      }
    }
  }
  for (std::size_t i = 0; i < io::kMatrixPixels; ++i) {
    const auto& block = accumulation[i];
    if (block.weighted_mass == 0U) {
      continue;
    }
    LinearRgb colour{block.sum.r / block.weighted_mass, block.sum.g / block.weighted_mass,
                     block.sum.b / block.weighted_mass};
    scale_color_q8(colour, fractional_coverage(block.coverage));
    result.frame[i] = apply_display_domain(tone_map(colour, config.exposure_q8), block.emissive);
    if (block.emissive && reaches_pseudo_hdr(result.frame[i])) {
      ++result.stats.pseudo_hdr_pixels;
    }
  }
  return result;
}

} // namespace

RenderResult WorldRenderer::render(const sim::World& world,
                                   const RenderConfig& config) const noexcept {
  if (config.mode == RenderMode::kBeauty && config.projection == ProjectionMode::kSubpixel) {
    return render_subpixel(world, config);
  }
  RenderResult result{};
  std::array<sim::MaterialId, io::kMatrixPixels> dominant_materials{};
  dominant_materials.fill(sim::MaterialId::kCount);

  for (std::size_t out_y = 0; out_y < io::kMatrixHeight; ++out_y) {
    for (std::size_t out_x = 0; out_x < io::kMatrixWidth; ++out_x) {
      const std::size_t base_x = out_x * 2U;
      const std::size_t base_y = out_y * 2U;
      LinearRgb aggregate{};
      std::uint32_t total_mass = 0;
      LinearRgb accent{};
      std::uint8_t accent_importance = 0;
      std::uint32_t accent_mass = 0;
      const sim::Cell* diagnostic_cell = nullptr;
      std::uint8_t diagnostic_mass = 0;
      std::int16_t diagnostic_temperature = 0;
      std::uint32_t block_mass = 0;
      std::uint8_t occupied_samples = 0;
      bool pseudo_hdr = false;

      for (std::size_t local_y = 0; local_y < 2U; ++local_y) {
        for (std::size_t local_x = 0; local_x < 2U; ++local_x) {
          const sim::Cell* cell = world.try_cell(static_cast<int>(base_x + local_x),
                                                 static_cast<int>(base_y + local_y));
          if (cell == nullptr ||
              (config.mode == RenderMode::kBeauty && cell->material == sim::MaterialId::kEmpty)) {
            continue;
          }

          bool valid = false;
          const MaterialStyle& style = style_for(cell->material, valid);
          if (!valid) {
            ++result.stats.unknown_material_cells;
          }

          block_mass += cell->mass;
          if (diagnostic_cell == nullptr || cell->mass > diagnostic_mass) {
            diagnostic_cell = cell;
            diagnostic_mass = cell->mass;
          }
          if (temperature_magnitude(cell->temperature) >
              temperature_magnitude(diagnostic_temperature)) {
            diagnostic_temperature = cell->temperature;
          }

          if (cell->material == sim::MaterialId::kEmpty || cell->mass == 0U) {
            continue;
          }

          pseudo_hdr = pseudo_hdr || cell_uses_pseudo_hdr(*cell);
          ++occupied_samples;
          const LinearRgb shaded = shade_cell(*cell, style);
          aggregate.r += shaded.r * cell->mass;
          aggregate.g += shaded.g * cell->mass;
          aggregate.b += shaded.b * cell->mass;
          total_mass += cell->mass;

          const std::uint8_t importance = importance_for(*cell, style);
          if (importance > accent_importance) {
            accent_importance = importance;
            accent = shaded;
            accent_mass = cell->mass;
          }
        }
      }

      const std::size_t output_index = out_y * io::kMatrixWidth + out_x;
      if (config.mode == RenderMode::kMaterialId) {
        if (diagnostic_cell != nullptr) {
          bool valid = false;
          const MaterialStyle& style = style_for(diagnostic_cell->material, valid);
          result.frame[output_index] = tone_map(style.base, config.exposure_q8);
        }
        continue;
      }

      if (config.mode == RenderMode::kTemperature) {
        result.frame[output_index] =
            tone_map(temperature_color(diagnostic_temperature), config.exposure_q8);
        continue;
      }

      if (config.mode == RenderMode::kMass) {
        const std::uint32_t average_mass = block_mass / 4U;
        const LinearRgb mass_color{average_mass * 3U, average_mass * 5U, average_mass * 6U};
        result.frame[output_index] = tone_map(mass_color, config.exposure_q8);
        continue;
      }

      if (total_mass == 0U) {
        continue;
      }

      aggregate.r /= total_mass;
      aggregate.g /= total_mass;
      aggregate.b /= total_mass;
      scale_color_q8(aggregate, coverage_scale_q8(occupied_samples));

      const sim::MaterialId dominant = cached_dominant(world, dominant_materials, out_x, out_y);
      scale_color_q8(aggregate,
                     structural_scale_q8(world, dominant_materials, out_x, out_y, dominant));

      const std::uint8_t weight = accent_weight(accent_importance);
      if (weight != 0U) {
        if (accent_mass * 2U < total_mass) {
          ++result.stats.minority_preserved_pixels;
        }
        aggregate.r = lerp_channel(aggregate.r, accent.r, weight);
        aggregate.g = lerp_channel(aggregate.g, accent.g, weight);
        aggregate.b = lerp_channel(aggregate.b, accent.b, weight);
      }

      const io::Rgb mapped = tone_map(aggregate, config.exposure_q8);
      result.frame[output_index] = apply_display_domain(mapped, pseudo_hdr);
      if (pseudo_hdr && reaches_pseudo_hdr(result.frame[output_index])) {
        ++result.stats.pseudo_hdr_pixels;
      }
    }
  }

  return result;
}

io::Rgb WorldRenderer::inspect_cell(const sim::Cell& cell,
                                    const RenderConfig& config) const noexcept {
  bool valid = false;
  const MaterialStyle& style = style_for(cell.material, valid);
  if (config.mode == RenderMode::kTemperature) {
    return tone_map(temperature_color(cell.temperature), config.exposure_q8);
  }
  if (config.mode == RenderMode::kMass) {
    return tone_map({cell.mass * 3U, cell.mass * 5U, cell.mass * 6U}, config.exposure_q8);
  }
  if (cell.material == sim::MaterialId::kEmpty || cell.mass == 0U) {
    return {};
  }
  if (config.mode == RenderMode::kMaterialId) {
    return tone_map(style.base, config.exposure_q8);
  }
  return apply_display_domain(tone_map(shade_cell(cell, style), config.exposure_q8),
                              cell_uses_pseudo_hdr(cell));
}

} // namespace espsand::render
