#include <espsand/sim/material_scenes.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include <espsand/sim/scene_limits.hpp>

namespace espsand::sim {
namespace {
constexpr std::uint64_t kTouchCadence = 12U;

Cell material_cell(MaterialId material, std::int16_t temperature = 0, std::uint8_t mass = 176U,
                   std::uint8_t aux = 0U) noexcept {
  Cell result{};
  result.material = material;
  result.mass = mass;
  result.temperature = temperature;
  result.aux = aux;
  return result;
}

void place(World& world, int x, int y, MaterialId material, std::int16_t temperature = 0,
           std::uint8_t mass = 176U, std::uint8_t aux = 0U) noexcept {
  if (can_add_product_material(world, material)) {
    static_cast<void>(world.set_cell(x, y, material_cell(material, temperature, mass, aux)));
  }
}

int slider_x(const InputFrame& input) noexcept {
  return static_cast<int>(input.slider_position * static_cast<float>(kWorldWidth - 1U) + 0.5F);
}

bool vacant(const Cell& cell) noexcept {
  return cell.material == MaterialId::kEmpty || cell.mass == 0U;
}

std::uint32_t source_choice(Pcg32& prng, std::uint32_t choices) noexcept {
  // Exactly one random draw, including non-power-of-two choices. Tiny range bias
  // is harmless for authored source placement; rejection sampling is unnecessary
  // in an embedded path with a strict worst-case work bound.
  const std::uint32_t draw = prng.next_u32();
  if (choices != 0U && (choices & (choices - 1U)) == 0U) {
    return draw & (choices - 1U);
  }
  return static_cast<std::uint32_t>((static_cast<std::uint64_t>(draw) * choices) >> 32U);
}

} // namespace

void MaterialScene::initialize(World& world, Pcg32& prng, MaterialSceneKind kind) noexcept {
  world.clear();
  state_ = MaterialSceneState{};
  state_.kind = kind < MaterialSceneKind::kCount ? kind : MaterialSceneKind::kHydrothermal;
  const int seed_shift = static_cast<int>(source_choice(prng, 2U));
  switch (state_.kind) {
  case MaterialSceneKind::kHydrothermal:
    for (int x : {2, 3, 4, 10, 11, 12}) {
      place(world, x, 12 + (x % 2), MaterialId::kCrust, 120);
    }
    for (int y = 12; y <= 14; ++y) {
      place(world, 7 + (y % 2), y, MaterialId::kLava, 1300);
    }
    for (int i = 0; i < 9; ++i) {
      place(world, 3 + ((i * 5 + seed_shift) % 10), 2 + i, MaterialId::kWater, 20);
    }
    place(world, 7, 11, MaterialId::kSteam, 700, 132);
    place(world, 8, 9, MaterialId::kSteam, 500, 120);
    place(world, 3, 11, MaterialId::kCrystal);
    place(world, 11, 11, MaterialId::kCrystal);
    place(world, 3, 10, MaterialId::kBrine, 80, 180, 20);
    place(world, 11, 10, MaterialId::kBrine, 80, 180, 20);
    break;
  case MaterialSceneKind::kDensityTumbler:
    // An open, six-cell-wide vial gives the three fluids enough vertical extent to
    // remain separate LED-sized layers. These are authored internal obstacles;
    // there is no second containment ring around the world.
    for (int i = 0; i < 10; ++i) {
      place(world, 5 + (i % 5), 4 + (i / 5), MaterialId::kWater);
      place(world, 5 + (i % 5), 12 + (i / 5), MaterialId::kOil, 20);
    }
    for (int i = 0; i < 8; ++i) {
      place(world, 6 + (i % 3), 6 + (i / 3), MaterialId::kGel, 20);
    }
    for (int i = 0; i < 5; ++i) {
      place(world, 5 + i, 0, MaterialId::kSand);
    }
    for (int y = 9; y <= 15; ++y) {
      place(world, 4, y, MaterialId::kWall);
      place(world, 11, y, MaterialId::kWall);
    }
    break;
  case MaterialSceneKind::kVapourChamber:
    for (int i = 0; i < 6; ++i) {
      place(world, 3 + (i % 2), 5 + i, MaterialId::kSteam, static_cast<std::int16_t>(720 - 60 * i),
            140);
      place(world, 10 + (i % 2), 3 + i, MaterialId::kSmoke, 100, 112);
    }
    for (int i = 0; i < 8; ++i) {
      place(world, 4 + i, 13 + (i % 2), MaterialId::kWater, 240);
    }
    for (int i = 0; i < 5; ++i) {
      place(world, 6 + i, 1 + (i % 2), MaterialId::kCrystal, -160);
    }
    break;
  case MaterialSceneKind::kCrystalGeode:
    for (const auto& point : {std::array<int, 2>{3, 10}, {4, 8}, {10, 7}, {11, 10}, {8, 13}}) {
      place(world, point[0], point[1], MaterialId::kCrystal, 20, 210);
    }
    for (int i = 0; i < 12; ++i) {
      constexpr std::array<int, 3> kColumns{{4, 8, 11}};
      const int x = kColumns[static_cast<std::size_t>((i + seed_shift) % 3)];
      place(world, x, 2 + (i / 3), MaterialId::kBrine, 20, 190, 16);
    }
    for (int x : {1, 5, 9, 13}) {
      place(world, x, 2 + (x % 3), MaterialId::kWater, 40);
    }
    break;
  case MaterialSceneKind::kTidalSand:
    for (int i = 0; i < 14; ++i) {
      place(world, 5 + (i % 4), 4 + (i / 4), MaterialId::kSand, 0, 210);
    }
    for (int i = 0; i < 9; ++i) {
      place(world, 1 + ((i * 3) % 14), 11 + (i % 3), MaterialId::kWater);
    }
    // Staggered shelves expose a grain's diagonal descent at multiple optical heights.
    for (int i = 0; i < 9; ++i) {
      place(world, 2 + i, 10 + (i / 3) * 2, MaterialId::kCrust);
    }
    place(world, 2, 14, MaterialId::kCrystal);
    break;
  case MaterialSceneKind::kThawSpring:
    for (int i = 0; i < 12; ++i) {
      place(world, 3 + (i % 6), 4 + (i / 6), MaterialId::kIce, -180, 190);
    }
    for (int i = 0; i < 7; ++i) {
      place(world, 7 + (i % 4), 9 + (i / 4), MaterialId::kWater, 160);
    }
    for (int i = 0; i < 4; ++i) {
      place(world, 3 + i * 2, 13 + (i % 2), MaterialId::kCrystal, -100);
    }
    place(world, 11, 12, MaterialId::kLava, 900);
    break;
  case MaterialSceneKind::kCohesiveDrops:
    for (int i = 0; i < 12; ++i) {
      place(world, 4 + (i % 3), 1 + (i / 3), MaterialId::kGel, 20, 200);
    }
    for (int i = 0; i < 8; ++i) {
      place(world, 10 + (i % 2), 3 + i, MaterialId::kWater, 20);
    }
    for (int i = 0; i < 5; ++i) {
      place(world, 3 + i, 10 + (i % 2), MaterialId::kCrystal);
    }
    place(world, 8, 14, MaterialId::kOil, 20);
    place(world, 9, 14, MaterialId::kOil, 20);
    break;
  case MaterialSceneKind::kEmberVein:
    for (int i = 0; i < 12; ++i) {
      const int x = i < 6 ? 4 : 10;
      const int y = (i < 6 ? 13 : 10) - (i % 6);
      place(world, x, y, MaterialId::kWax, i == 0 ? 700 : 100, 200);
    }
    // The small refractory cups keep the initial hot cells in contact with the
    // contiguous wax columns. Melting and ignition still occur in shared dynamics.
    for (const auto& point :
         {std::array<int, 2>{3, 14}, {5, 14}, {4, 15}, {9, 11}, {11, 11}, {10, 12}}) {
      place(world, point[0], point[1], MaterialId::kCrust, 100);
    }
    place(world, 4, 14, MaterialId::kFire, 1100, 128, 24);
    place(world, 10, 11, MaterialId::kOil, 400);
    place(world, 1, 3, MaterialId::kWater, 20);
    place(world, 14, 5, MaterialId::kWater, 20);
    break;
  case MaterialSceneKind::kCount:
    break;
  }
}

bool MaterialScene::inject(MaterialSceneTickContext context, int x, int y, MaterialId material,
                           std::int16_t temperature, MaterialSceneStats& stats,
                           std::uint8_t mass) noexcept {
  Cell* target = context.world.try_cell(x, y);
  if (target == nullptr || !vacant(*target) || state_.source_reserve < mass ||
      !can_add_product_material(context.world, material) || !context.event_budget.try_consume()) {
    return false;
  }
  *target = material_cell(material, temperature, mass);
  state_.source_reserve = static_cast<std::uint16_t>(state_.source_reserve - mass);
  ++stats.injections;
  stats.injected_mass = static_cast<std::uint16_t>(stats.injected_mass + mass);
  stats.last_injection_x = static_cast<std::uint8_t>(x);
  return true;
}

bool MaterialScene::inject_near(MaterialSceneTickContext context, int x, int low_y, int high_y,
                                MaterialId material, std::int16_t temperature,
                                MaterialSceneStats& stats) noexcept {
  constexpr std::array<int, 5> kOffsets{{0, -1, 1, -2, 2}};
  for (int offset : kOffsets) {
    for (int y = low_y; y <= high_y; ++y) {
      if (inject(context, x + offset, y, material, temperature, stats)) {
        return true;
      }
    }
  }
  return false;
}

bool MaterialScene::drain(MaterialSceneTickContext context, MaterialId material,
                          MaterialSceneStats& stats) noexcept {
  const auto start = static_cast<std::size_t>((context.tick / 16U) % kWorldWidth);
  for (std::size_t offset = 0; offset < kWorldWidth; ++offset) {
    const int x = static_cast<int>((start + offset) % kWorldWidth);
    Cell* cell = context.world.try_cell(x, static_cast<int>(kWorldHeight) - 1);
    if (cell->material != material || !context.event_budget.try_consume()) {
      continue;
    }
    stats.drained_mass = static_cast<std::uint16_t>(stats.drained_mass + cell->mass);
    *cell = Cell{};
    return true;
  }
  return false;
}

bool MaterialScene::heat_region(MaterialSceneTickContext context, int center_x, int center_y,
                                int radius, std::int16_t delta,
                                MaterialSceneStats& stats) noexcept {
  if (state_.thermal_charge < 16U || !context.event_budget.try_consume()) {
    return false;
  }
  // Local environmental coupling is bounded to a 5x5 patch. It changes temperature only;
  // phase identity and propagation remain the responsibility of shared dynamics.
  const int bounded_radius = std::clamp(radius, 0, 2);
  for (int y = center_y - bounded_radius; y <= center_y + bounded_radius; ++y) {
    for (int x = center_x - bounded_radius; x <= center_x + bounded_radius; ++x) {
      Cell* cell = context.world.try_cell(x, y);
      if (cell == nullptr) {
        continue;
      }
      const int temperature = static_cast<int>(cell->temperature) + delta;
      cell->temperature = static_cast<std::int16_t>(std::clamp(temperature, -640, 1600));
    }
  }
  state_.thermal_charge = static_cast<std::uint16_t>(state_.thermal_charge - 16U);
  ++stats.thermal_drives;
  return true;
}

bool MaterialScene::warm_fuel_near(MaterialSceneTickContext context, int x,
                                   MaterialSceneStats& stats) noexcept {
  constexpr std::array<int, 7> kOffsets{{0, -1, 1, -2, 2, -3, 3}};
  for (int offset : kOffsets) {
    for (int y = 15; y >= 0; --y) {
      Cell* cell = context.world.try_cell(x + offset, y);
      if (cell == nullptr ||
          (cell->material != MaterialId::kWax && cell->material != MaterialId::kOil)) {
        continue;
      }
      if (state_.thermal_charge < 64U || !context.event_budget.try_consume()) {
        return false;
      }
      cell->temperature = 800;
      state_.thermal_charge = static_cast<std::uint16_t>(state_.thermal_charge - 64U);
      stats.last_injection_x = static_cast<std::uint8_t>(x + offset);
      ++stats.thermal_drives;
      return true;
    }
  }
  return false;
}

MaterialSceneStats MaterialScene::before_dynamics(MaterialSceneTickContext context) noexcept {
  MaterialSceneStats stats{};
  const InputFrame input = sanitize_input_frame(context.input);
  state_.source_reserve = static_cast<std::uint16_t>(
      std::min<unsigned>(kMaterialSourceReserveLimit, state_.source_reserve + 3U));
  state_.thermal_charge = static_cast<std::uint16_t>(
      std::min<unsigned>(kMaterialThermalChargeLimit, state_.thermal_charge + 4U));
  const std::uint64_t tick = context.tick;

  switch (state_.kind) {
  case MaterialSceneKind::kHydrothermal:
    if (tick % 8U == 0U) {
      heat_region(context, 7, 13, 2, 96, stats);
    }
    if (tick % 80U == 0U) {
      inject_near(context, 4 + static_cast<int>(source_choice(context.prng, 8U)), 0, 1,
                  MaterialId::kWater, 20, stats);
    }
    if (tick % 192U == 0U) {
      inject_near(context, 7, 13, 14, MaterialId::kLava, 1400, stats);
    }
    if (tick % 96U == 0U) {
      drain(context, MaterialId::kWater, stats);
    }
    break;
  case MaterialSceneKind::kDensityTumbler:
    if (tick % 160U == 0U) {
      drain(context, MaterialId::kWater, stats);
    }
    if (tick % 160U == 80U) {
      inject_near(context, 6 + static_cast<int>(source_choice(context.prng, 4U)), 0, 1,
                  MaterialId::kWater, 20, stats);
    }
    break;
  case MaterialSceneKind::kVapourChamber:
    if (tick % 6U == 0U) {
      heat_region(context, 5, 13, 2, 180, stats);
      heat_region(context, 8, 2, 2, -80, stats);
    }
    if (tick % 64U == 0U) {
      inject_near(context, 5, 12, 14, MaterialId::kWater, 240, stats);
    }
    if (tick % 120U == 0U) {
      inject_near(context, 11, 13, 14, MaterialId::kSmoke, 200, stats);
    }
    break;
  case MaterialSceneKind::kCrystalGeode:
    if (tick % 96U == 0U) {
      constexpr std::array<int, 3> kColumns{{4, 8, 11}};
      inject_near(context, kColumns[source_choice(context.prng, 3U)], 0, 1, MaterialId::kBrine, 20,
                  stats);
    }
    if (tick % 360U == 180U) {
      inject_near(context, 3 + static_cast<int>(source_choice(context.prng, 9U)), 0, 1,
                  MaterialId::kWater, 40, stats);
    }
    if (tick % 120U == 0U) {
      drain(context, MaterialId::kBrine, stats);
      drain(context, MaterialId::kWater, stats);
    }
    break;
  case MaterialSceneKind::kTidalSand:
    if (tick % 192U == 0U) {
      drain(context, MaterialId::kSand, stats);
      inject_near(context, 3 + static_cast<int>(source_choice(context.prng, 4U)), 0, 1,
                  MaterialId::kSand, 20, stats);
    }
    if (tick % 96U == 0U) {
      const int inlet_x = (tick / 240U) % 2U == 0U ? 0 : 15;
      inject_near(context, inlet_x, 8, 10, MaterialId::kWater, 20, stats);
    }
    if (tick % 96U == 48U) {
      drain(context, MaterialId::kWater, stats);
    }
    break;
  case MaterialSceneKind::kThawSpring:
    if (tick % 6U == 0U) {
      const bool warm = (tick / 360U) % 2U == 0U;
      const int thermal_x = 2 + static_cast<int>((tick % 360U) / 60U) * 2;
      // Warm seasons reach both the suspended ice and the settled basin. The
      // alternating patches preserve the same bounded heat budget per tick.
      const int thermal_y = warm && (tick / 6U) % 2U == 0U ? 5 : 13;
      heat_region(context, thermal_x, thermal_y, 2, warm ? 72 : -72, stats);
    }
    if (tick % 180U == 90U) {
      inject_near(context, 4 + static_cast<int>(source_choice(context.prng, 8U)), 0, 1,
                  MaterialId::kWater, 80, stats);
    }
    if (tick % 90U == 0U &&
        context.world.totals().cell_count[material_index(MaterialId::kWater)] >= 14U) {
      drain(context, MaterialId::kWater, stats);
    }
    break;
  case MaterialSceneKind::kCohesiveDrops:
    if (tick % 168U == 0U) {
      drain(context, MaterialId::kGel, stats);
      inject_near(context, 5, 0, 2, MaterialId::kGel, 20, stats);
    }
    if (tick % 120U == 60U) {
      drain(context, MaterialId::kWater, stats);
      inject_near(context, 10, 0, 1, MaterialId::kWater, 20, stats);
    }
    break;
  case MaterialSceneKind::kEmberVein:
    if (tick % 120U == 0U) {
      drain(context, MaterialId::kWax, stats);
      warm_fuel_near(context, (tick / 240U) % 2U == 0U ? 4 : 10, stats);
    }
    if (tick % 72U == 0U) {
      const int i = static_cast<int>(source_choice(context.prng, 12U));
      inject(context, i < 6 ? 4 : 10, (i < 6 ? 13 : 10) - (i % 6), MaterialId::kWax, 80, stats,
             200U);
    }
    if (tick % 180U == 0U) {
      drain(context, MaterialId::kWater, stats);
    }
    break;
  case MaterialSceneKind::kCount:
    break;
  }

  if (input.cap_combo_event) {
    bool changed = false;
    switch (state_.kind) {
    case MaterialSceneKind::kHydrothermal:
      changed = heat_region(context, 7, 13, 2, 320, stats);
      break;
    case MaterialSceneKind::kVapourChamber:
      changed = heat_region(context, 5, 13, 2, 240, stats);
      break;
    case MaterialSceneKind::kCrystalGeode:
      changed = inject_near(context, 7, 9, 11, MaterialId::kBrine, 20, stats);
      break;
    case MaterialSceneKind::kThawSpring:
      changed = heat_region(context, 7, 5, 2, 320, stats);
      break;
    case MaterialSceneKind::kEmberVein:
      changed = warm_fuel_near(context, input.slider_active ? slider_x(input) : 7, stats);
      break;
    case MaterialSceneKind::kTidalSand:
      changed = inject_near(context, 7, 0, 1, MaterialId::kSand, 20, stats);
      break;
    case MaterialSceneKind::kDensityTumbler:
    case MaterialSceneKind::kCohesiveDrops:
      changed = inject_near(context, 7, 0, 1, MaterialId::kWater, 20, stats);
      break;
    case MaterialSceneKind::kCount:
      break;
    }
    stats.disturbance_events = changed ? 1U : 0U;
  }
  return stats;
}

void MaterialScene::after_dynamics(MaterialSceneTickContext context,
                                   MaterialSceneStats& stats) noexcept {
  const InputFrame input = sanitize_input_frame(context.input);
  if (!input.slider_active || input.slider_strength < 0.25F || context.tick % kTouchCadence != 0U) {
    return;
  }
  const int x = slider_x(input);
  bool changed = false;
  if (state_.kind == MaterialSceneKind::kEmberVein) {
    changed = warm_fuel_near(context, x, stats);
  } else if (state_.kind == MaterialSceneKind::kCrystalGeode) {
    // Fresh solvent is placed beside an existing crystal near the touched X. It then
    // dissolves through the ordinary contact-duration phase rule, not a scripted eraser.
    for (int dx : {0, -1, 1, -2, 2}) {
      for (int y = 0; y < static_cast<int>(kWorldHeight) && !changed; ++y) {
        const Cell* crystal = context.world.try_cell(x + dx, y);
        if (crystal == nullptr || crystal->material != MaterialId::kCrystal) {
          continue;
        }
        changed = inject(context, x + dx, y - 1, MaterialId::kWater, 40, stats) ||
                  inject(context, x + dx + 1, y, MaterialId::kWater, 40, stats) ||
                  inject(context, x + dx - 1, y, MaterialId::kWater, 40, stats);
      }
      if (changed) {
        break;
      }
    }
    if (!changed) {
      changed = inject_near(context, x, 0, 2, MaterialId::kWater, 40, stats);
    }
  } else {
    const auto temperature =
        static_cast<std::int16_t>(state_.kind == MaterialSceneKind::kThawSpring      ? 240
                                  : state_.kind == MaterialSceneKind::kVapourChamber ? -80
                                                                                     : 20);
    changed = inject_near(context, x, 0, 2, MaterialId::kWater, temperature, stats);
  }
  if (changed) {
    ++stats.touch_actions;
  }
}

bool MaterialScene::invariants_hold(const World& world) const noexcept {
  if (state_.kind >= MaterialSceneKind::kCount ||
      state_.source_reserve > kMaterialSourceReserveLimit ||
      state_.thermal_charge > kMaterialThermalChargeLimit || !world.invariants_hold()) {
    return false;
  }
  const auto totals = world.totals();
  for (std::size_t index = 1; index < kMaterialCount; ++index) {
    if (totals.cell_count[index] > kProductMaterialCellLimit) {
      return false;
    }
  }
  return true;
}

} // namespace espsand::sim
