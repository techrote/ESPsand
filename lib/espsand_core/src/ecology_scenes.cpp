#include <espsand/sim/ecology_scenes.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include <espsand/sim/scene_limits.hpp>

namespace espsand::sim {
namespace {

constexpr std::uint16_t kMaximumPositionQ8 = 15U * 256U;
constexpr std::uint8_t kMaximumOrganismEnergy = 220;
constexpr std::array<std::array<int, 2>, 4> kDirections{{
    {{1, 0}},
    {{0, 1}},
    {{-1, 0}},
    {{0, -1}},
}};

int sign(int value) noexcept {
  return value > 0 ? 1 : (value < 0 ? -1 : 0);
}

std::uint8_t add_byte(std::uint8_t value, unsigned amount) noexcept {
  return static_cast<std::uint8_t>(std::min<unsigned>(255U, value + amount));
}

std::uint8_t subtract_byte(std::uint8_t value, unsigned amount) noexcept {
  return value > amount ? static_cast<std::uint8_t>(value - amount) : 0U;
}

void add_reserve(std::uint16_t& reserve, unsigned amount) noexcept {
  reserve = static_cast<std::uint16_t>(
      std::min<unsigned>(kEcologyReserveLimit, static_cast<unsigned>(reserve) + amount));
}

std::size_t index_of(int x, int y) noexcept {
  return static_cast<std::size_t>(y) * kWorldWidth + static_cast<std::size_t>(x);
}

int x_of(std::size_t index) noexcept {
  return static_cast<int>(index % kWorldWidth);
}

int y_of(std::size_t index) noexcept {
  return static_cast<int>(index / kWorldWidth);
}

int cell_coordinate(std::uint16_t position) noexcept {
  return std::min(15, static_cast<int>((position + 128U) / 256U));
}

std::size_t organism_index(const Microorganism& organism) noexcept {
  return index_of(cell_coordinate(organism.x_q8), cell_coordinate(organism.y_q8));
}

bool biological(MaterialId material) noexcept {
  return material == MaterialId::kMoss || material == MaterialId::kRoot ||
         material == MaterialId::kMycelium || material == MaterialId::kAlgae ||
         material == MaterialId::kBiofilm;
}

bool empty(const Cell* cell) noexcept {
  return cell != nullptr && (cell->material == MaterialId::kEmpty || cell->mass == 0U);
}

Cell living_cell(MaterialId material, std::uint8_t mass = 110, std::uint8_t flags = 0) noexcept {
  Cell cell{};
  cell.material = material;
  cell.mass = mass;
  cell.aux = 96;
  cell.flags = flags;
  return cell;
}

void place(World& world, int x, int y, MaterialId material, std::uint8_t mass = 110,
           std::uint8_t flags = 0) noexcept {
  if (empty(world.try_cell(x, y)) && can_add_product_material(world, material)) {
    static_cast<void>(world.set_cell(x, y, living_cell(material, mass, flags)));
  }
}

void seed_patch(World& world, MaterialId material, int x, int y) noexcept {
  place(world, x, y, material, 144, kEcologyAnchorFlag);
  place(world, x + 1, y, material);
  place(world, x, y - 1, material);
}

void add_organism(EcologyStateSnapshot& state, std::size_t slot, MicroorganismKind kind, int x,
                  int y, std::uint8_t energy) noexcept {
  state.organisms[slot] = {};
  Microorganism& organism = state.organisms[slot];
  organism.kind = kind;
  organism.x_q8 = static_cast<std::uint16_t>(std::clamp(x, 0, 15) * 256);
  organism.y_q8 = static_cast<std::uint16_t>(std::clamp(y, 0, 15) * 256);
  organism.energy = energy;
  organism.active = true;
}

void recount_organisms(EcologyStateSnapshot& state) noexcept {
  state.active_organisms = 0;
  for (const Microorganism& organism : state.organisms) {
    if (organism.active) {
      ++state.active_organisms;
    }
  }
}

void resource_lobe(std::array<std::uint8_t, kWorldCapacity>& field, int center_x, int center_y,
                   unsigned peak, unsigned falloff) noexcept {
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    const unsigned distance =
        static_cast<unsigned>(std::abs(x_of(index) - center_x) + std::abs(y_of(index) - center_y));
    const unsigned cost = distance * falloff;
    if (cost < peak) {
      field[index] = std::max(field[index], static_cast<std::uint8_t>(peak - cost));
    }
  }
}

std::array<std::array<int, 2>, 2> resource_seep_positions(EcologyKind kind) noexcept {
  switch (kind) {
  case EcologyKind::kRootWells:
    return {{{{3, 12}}, {{12, 13}}}};
  case EcologyKind::kMycelialExchange:
    return {{{{3, 4}}, {{12, 11}}}};
  case EcologyKind::kPredatorPrey:
    return {{{{4, 12}}, {{11, 6}}}};
  case EcologyKind::kFloatingColonies:
    return {{{{4, 10}}, {{12, 8}}}};
  case EcologyKind::kLichenMutualism:
    return {{{{4, 11}}, {{11, 9}}}};
  case EcologyKind::kSporeSuccession:
    return {{{{3, 13}}, {{12, 10}}}};
  case EcologyKind::kMetabolicReef:
    return {{{{3, 11}}, {{10, 9}}}};
  case EcologyKind::kRainshadow:
  case EcologyKind::kCount:
    return {{{{3, 12}}, {{12, 10}}}};
  }
  return {{{{3, 12}}, {{12, 10}}}};
}

// Pairwise flux is conservative before explicit seeps, evaporation and consumption.
// Divisor >=8 and four neighbours bound every update without convergence loops.
void diffuse(std::array<std::uint8_t, kWorldCapacity>& field, int divisor) noexcept {
  std::array<std::int16_t, kWorldCapacity> delta{};
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    if (x_of(index) < 15) {
      const int flux = (static_cast<int>(field[index]) - field[index + 1U]) / divisor;
      delta[index] = static_cast<std::int16_t>(delta[index] - flux);
      delta[index + 1U] = static_cast<std::int16_t>(delta[index + 1U] + flux);
    }
    if (y_of(index) < 15) {
      const int flux = (static_cast<int>(field[index]) - field[index + kWorldWidth]) / divisor;
      delta[index] = static_cast<std::int16_t>(delta[index] - flux);
      delta[index + kWorldWidth] = static_cast<std::int16_t>(delta[index + kWorldWidth] + flux);
    }
  }
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    field[index] = static_cast<std::uint8_t>(
        std::clamp(static_cast<int>(field[index]) + delta[index], 0, 255));
  }
}

// Connected root/canopy tissue conducts absorbed water faster than bare soil.
// Transfer conserves moisture and stops at a severed root; no free water is created.
void conduct_root_water(const World& world, EcologyStateSnapshot& state) noexcept {
  constexpr std::array<std::array<int, 2>, 2> forward{{{{1, 0}}, {{0, 1}}}};
  for (unsigned pass = 0; pass < 4U; ++pass) {
    for (std::size_t index = 0; index < kWorldCapacity; ++index) {
      if (!biological(world.cells()[index].material)) {
        continue;
      }
      for (const auto& direction : forward) {
        const int nx = x_of(index) + direction[0];
        const int ny = y_of(index) + direction[1];
        const Cell* neighbor = world.try_cell(nx, ny);
        if (neighbor == nullptr || !biological(neighbor->material)) {
          continue;
        }
        const std::size_t next = index_of(nx, ny);
        const int flux = (static_cast<int>(state.moisture[index]) - state.moisture[next]) / 4;
        state.moisture[index] = static_cast<std::uint8_t>(state.moisture[index] - flux);
        state.moisture[next] = static_cast<std::uint8_t>(state.moisture[next] + flux);
      }
    }
  }
}

bool rain(World& world, int x) noexcept {
  constexpr std::array<int, 5> offsets{{0, -1, 1, -2, 2}};
  if (!can_add_product_material(world, MaterialId::kWater)) {
    return false;
  }
  for (int offset : offsets) {
    for (int y = 0; y < 2; ++y) {
      Cell* cell = world.try_cell(x + offset, y);
      if (empty(cell)) {
        *cell = living_cell(MaterialId::kWater, 180);
        cell->aux = 0;
        return true;
      }
    }
  }
  return false;
}

unsigned same_neighbors(const World& world, std::size_t index, MaterialId material) noexcept {
  unsigned count = 0;
  for (const auto& direction : kDirections) {
    const Cell* neighbor = world.try_cell(x_of(index) + direction[0], y_of(index) + direction[1]);
    if (neighbor != nullptr && neighbor->material == material && neighbor->mass != 0U) {
      ++count;
    }
  }
  return count;
}

int nearest_resource_score(const EcologyStateSnapshot& state, int x, int y) noexcept {
  int best = 0;
  // Fixed-radius chemotropism cannot see a remote resource on the other side of the world.
  for (int dy = -3; dy <= 3; ++dy) {
    for (int dx = -3; dx <= 3; ++dx) {
      const int distance = std::abs(dx) + std::abs(dy);
      if (distance > 3 || x + dx < 0 || x + dx > 15 || y + dy < 0 || y + dy > 15) {
        continue;
      }
      const std::size_t index = index_of(x + dx, y + dy);
      best = std::max(best, static_cast<int>(state.nutrient[index]) - distance * 12);
    }
  }
  return best;
}

std::array<int, 2> gravity_direction(const InputFrame& input) noexcept {
  if (input.gravity_confidence < 0.2F || input.gravity_magnitude < 0.05F) {
    return {{0, 0}};
  }
  if (std::fabs(input.gravity.x) > std::fabs(input.gravity.y)) {
    return {{input.gravity.x < 0.0F ? -1 : 1, 0}};
  }
  return {{0, input.gravity.y < 0.0F ? -1 : 1}};
}

void retire_leaf(World& world, EcologyStateSnapshot& state, MaterialId material,
                 EcologySceneStats& stats) noexcept {
  std::size_t choice = kWorldCapacity;
  unsigned oldest = 0;
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    const Cell& cell = world.cells()[index];
    if (cell.material != material || (cell.flags & kEcologyAnchorFlag) != 0U ||
        ((material == MaterialId::kRoot || material == MaterialId::kMycelium) &&
         same_neighbors(world, index, material) > 1U) ||
        state.maturity[index] < 32U) {
      continue;
    }
    const unsigned priority = state.maturity[index] + (255U - state.nutrient[index]) / 4U;
    if (priority > oldest) {
      oldest = priority;
      choice = index;
    }
  }
  if (choice != kWorldCapacity) {
    Cell* cell = world.try_cell_index(choice);
    state.nutrient[choice] = add_byte(state.nutrient[choice], cell->mass / 4U);
    *cell = Cell{};
    state.maturity[choice] = 0;
    state.activity[choice] = 0;
    ++stats.deaths;
  }
}

bool grow(World& world, EcologyStateSnapshot& state, Pcg32& prng, const InputFrame& input,
          MaterialId material, WorkBudget& budget, EcologySceneStats& stats) noexcept {
  if (!can_add_product_material(world, material) || state.carbon_reserve < 12U) {
    return false;
  }
  const auto gravity = gravity_direction(input);
  const std::size_t start = prng.bounded(static_cast<std::uint32_t>(kWorldCapacity));
  std::size_t target_index = kWorldCapacity;
  int best_score = std::numeric_limits<int>::min();
  for (std::size_t offset = 0; offset < kWorldCapacity; ++offset) {
    const std::size_t index = (start + offset) % kWorldCapacity;
    const Cell& source = world.cells()[index];
    if (source.material != material || (source.flags & kEcologyDormantFlag) != 0U ||
        source.mass < 64U) {
      continue;
    }
    for (const auto& direction : kDirections) {
      const int x = x_of(index) + direction[0];
      const int y = y_of(index) + direction[1];
      if (!empty(world.try_cell(x, y))) {
        continue;
      }
      const std::size_t candidate = index_of(x, y);
      if (state.moisture[candidate] < 12U || state.nutrient[candidate] < 8U) {
        continue;
      }
      const unsigned neighbors = same_neighbors(world, candidate, material);
      int score = state.nutrient[candidate] + state.moisture[candidate] / 2;
      if (material == MaterialId::kRoot || material == MaterialId::kMycelium) {
        if (neighbors > 1U) {
          continue;
        }
        score += nearest_resource_score(state, x, y);
        if (material == MaterialId::kRoot) {
          score += 24 * (gravity[0] * direction[0] + gravity[1] * direction[1]);
        } else {
          score += static_cast<int>(state.maturity[index] < 12U ? 14U : 0U);
        }
      } else {
        score += static_cast<int>(neighbors) * 12;
        if (material == MaterialId::kMoss) {
          score -= 12 * (gravity[0] * direction[0] + gravity[1] * direction[1]);
        }
      }
      if (score > best_score) {
        best_score = score;
        target_index = candidate;
      }
    }
  }
  if (target_index == kWorldCapacity || !budget.try_consume()) {
    return false;
  }
  *world.try_cell_index(target_index) = living_cell(material, 82);
  state.nutrient[target_index] = subtract_byte(state.nutrient[target_index], 8);
  state.moisture[target_index] = subtract_byte(state.moisture[target_index], 5);
  state.carbon_reserve = static_cast<std::uint16_t>(state.carbon_reserve - 12U);
  state.maturity[target_index] = 0;
  state.activity[target_index] = 112;
  ++stats.grown;
  return true;
}

std::size_t vacant_organism(const EcologyStateSnapshot& state) noexcept {
  for (std::size_t i = 0; i < state.organisms.size(); ++i) {
    if (!state.organisms[i].active) {
      return i;
    }
  }
  return state.organisms.size();
}

int distance_q8(const Microorganism& first, const Microorganism& second) noexcept {
  return std::abs(static_cast<int>(first.x_q8) - second.x_q8) +
         std::abs(static_cast<int>(first.y_q8) - second.y_q8);
}

void give_energy(Microorganism& organism, unsigned amount) noexcept {
  organism.energy = static_cast<std::uint8_t>(
      std::min<unsigned>(kMaximumOrganismEnergy, organism.energy + amount));
}

void move_organism(Microorganism& organism, const World& world, int dx, int dy,
                   EcologySceneStats& stats) noexcept {
  organism.heading_x =
      static_cast<std::int8_t>((3 * organism.heading_x + std::clamp(dx, -48, 48)) / 4);
  organism.heading_y =
      static_cast<std::int8_t>((3 * organism.heading_y + std::clamp(dy, -48, 48)) / 4);
  const auto next_x =
      static_cast<std::uint16_t>(std::clamp(static_cast<int>(organism.x_q8) + organism.heading_x, 0,
                                            static_cast<int>(kMaximumPositionQ8)));
  const auto next_y =
      static_cast<std::uint16_t>(std::clamp(static_cast<int>(organism.y_q8) + organism.heading_y, 0,
                                            static_cast<int>(kMaximumPositionQ8)));
  const Cell* target = world.try_cell(cell_coordinate(next_x), cell_coordinate(next_y));
  if (target != nullptr &&
      (target->material == MaterialId::kWall || target->material == MaterialId::kCrust ||
       target->material == MaterialId::kLava || target->material == MaterialId::kFire)) {
    organism.heading_x = static_cast<std::int8_t>(-organism.heading_y);
    organism.heading_y = static_cast<std::int8_t>(dx < 0 ? -8 : 8);
    return;
  }
  if (next_x != organism.x_q8 || next_y != organism.y_q8) {
    organism.x_q8 = next_x;
    organism.y_q8 = next_y;
    ++stats.moved;
  }
}

bool food_near_cyst(const World& world, const Microorganism& organism) noexcept {
  if (organism.kind != MicroorganismKind::kGrazer) {
    return false;
  }
  for (int dy = -2; dy <= 2; ++dy) {
    for (int dx = -2; dx <= 2; ++dx) {
      if (std::abs(dx) + std::abs(dy) > 2) {
        continue;
      }
      const Cell* food =
          world.try_cell(cell_coordinate(organism.x_q8) + dx, cell_coordinate(organism.y_q8) + dy);
      if (food != nullptr && food->material == MaterialId::kAlgae && food->mass >= 48U) {
        return true;
      }
    }
  }
  return false;
}

} // namespace

void EcologyScene::initialize(World& world, Pcg32& prng, EcologyKind kind) noexcept {
  world.clear();
  state_ = {};
  state_.kind = kind < EcologyKind::kCount ? kind : EcologyKind::kRainshadow;
  state_.carbon_reserve = 180;
  state_.mineral_reserve = 48;
  state_.nutrient.fill(14);
  state_.moisture.fill(48);
  const auto seeps = resource_seep_positions(state_.kind);
  const int seed_shift = static_cast<int>(prng.bounded(3)) - 1;
  for (const auto& seep : seeps) {
    resource_lobe(state_.nutrient, seep[0] + seed_shift, seep[1], 180, 18);
    resource_lobe(state_.moisture, seep[0], seep[1], 150, 16);
  }

  switch (state_.kind) {
  case EcologyKind::kRainshadow:
    seed_patch(world, MaterialId::kMoss, 3, 12);
    seed_patch(world, MaterialId::kMoss, 11, 10);
    place(world, 4, 10, MaterialId::kMoss);
    place(world, 12, 8, MaterialId::kMoss);
    for (int y = 7; y <= 12; ++y) {
      place(world, 7 + (y % 3 == 0 ? 1 : 0), y, MaterialId::kCrust, 170);
    }
    break;
  case EcologyKind::kRootWells:
    place(world, 7, 3, MaterialId::kRoot, 150, kEcologyAnchorFlag);
    place(world, 7, 4, MaterialId::kRoot);
    place(world, 6, 4, MaterialId::kRoot);
    place(world, 8, 4, MaterialId::kRoot);
    for (int x = 5; x <= 9; ++x) {
      place(world, x, 2, MaterialId::kMoss, 140, kEcologyAnchorFlag);
    }
    place(world, 7, 1, MaterialId::kMoss, 160, kEcologyAnchorFlag);
    resource_lobe(state_.moisture, 7, 3, 140, 14);
    resource_lobe(state_.nutrient, 7, 7, 90, 8);
    break;
  case EcologyKind::kMycelialExchange:
    seed_patch(world, MaterialId::kMycelium, 6, 8);
    place(world, 7, 7, MaterialId::kMycelium);
    place(world, 8, 7, MaterialId::kMycelium);
    place(world, 9, 7, MaterialId::kMycelium);
    place(world, 2, 5, MaterialId::kCrust, 150);
    place(world, 12, 12, MaterialId::kCrust, 160);
    break;
  case EcologyKind::kPredatorPrey:
    seed_patch(world, MaterialId::kAlgae, 3, 12);
    seed_patch(world, MaterialId::kAlgae, 11, 6);
    place(world, 4, 10, MaterialId::kAlgae);
    place(world, 12, 8, MaterialId::kAlgae);
    add_organism(state_, 0, MicroorganismKind::kGrazer, 2, 11, 120);
    add_organism(state_, 1, MicroorganismKind::kGrazer, 5, 12, 124);
    add_organism(state_, 2, MicroorganismKind::kGrazer, 10, 5, 128);
    add_organism(state_, 3, MicroorganismKind::kGrazer, 12, 7, 132);
    add_organism(state_, 4, MicroorganismKind::kHunter, 8, 9, 160);
    break;
  case EcologyKind::kFloatingColonies:
    add_organism(state_, 0, MicroorganismKind::kFloater, 5, 6, 124);
    add_organism(state_, 1, MicroorganismKind::kFloater, 6, 7, 140);
    add_organism(state_, 2, MicroorganismKind::kFloater, 7, 6, 132);
    add_organism(state_, 3, MicroorganismKind::kFloater, 11, 9, 144);
    add_organism(state_, 4, MicroorganismKind::kFloater, 12, 10, 120);
    place(world, 2, 12, MaterialId::kAlgae, 120, kEcologyAnchorFlag);
    place(world, 13, 12, MaterialId::kAlgae, 120, kEcologyAnchorFlag);
    break;
  case EcologyKind::kLichenMutualism:
    seed_patch(world, MaterialId::kMycelium, 4, 11);
    seed_patch(world, MaterialId::kMoss, 5, 9);
    seed_patch(world, MaterialId::kMycelium, 11, 9);
    seed_patch(world, MaterialId::kMoss, 12, 7);
    state_.carbon_reserve = 96;
    state_.mineral_reserve = 20;
    break;
  case EcologyKind::kSporeSuccession:
    seed_patch(world, MaterialId::kMoss, 3, 13);
    seed_patch(world, MaterialId::kMycelium, 11, 11);
    for (std::size_t i = 0; i < 4U; ++i) {
      add_organism(state_, i, MicroorganismKind::kSpore, 2 + static_cast<int>(i) * 4,
                   2 + static_cast<int>(i % 2U), 96);
    }
    break;
  case EcologyKind::kMetabolicReef: {
    constexpr std::array<std::array<int, 2>, 15> reef{{
        {{1, 11}},
        {{2, 11}},
        {{3, 11}},
        {{4, 11}},
        {{5, 11}},
        {{5, 10}},
        {{5, 9}},
        {{6, 9}},
        {{7, 9}},
        {{8, 9}},
        {{9, 9}},
        {{10, 9}},
        {{11, 9}},
        {{11, 8}},
        {{11, 7}},
    }};
    for (std::size_t i = 0; i < reef.size(); ++i) {
      const auto& point = reef[i];
      place(world, point[0], point[1], MaterialId::kBiofilm, 130,
            i == 0U ? kEcologyAnchorFlag : 0U);
      state_.nutrient[index_of(point[0], point[1])] = 180;
      state_.moisture[index_of(point[0], point[1])] = 160;
    }
    state_.activity[index_of(1, 11)] = 240;
    break;
  }
  case EcologyKind::kCount:
    break;
  }

  for (int i = 0; i < 6; ++i) {
    const int x = 1 + i * 2 + (i % 2);
    place(world, x, 14 + (i % 2), MaterialId::kWater, 176);
  }
  recount_organisms(state_);
}

void EcologyScene::update_environment(EcologyTickContext context,
                                      EcologySceneStats& stats) noexcept {
  state_.season_phase = static_cast<std::uint16_t>((context.tick / 6U) % 256U);
  if (context.tick % 8U == 0U) {
    diffuse(state_.nutrient, 16);
    diffuse(state_.moisture, 8);
    if (state_.kind == EcologyKind::kRootWells) {
      conduct_root_water(context.world, state_);
    }
    const bool dry_season = state_.kind == EcologyKind::kRainshadow && state_.season_phase >= 128U;
    for (std::size_t index = 0; index < kWorldCapacity; ++index) {
      Cell* cell = context.world.try_cell_index(index);
      // Living tissue retains water; Rainshadow has an intentionally stronger dry season.
      const bool evaporation_due = state_.kind == EcologyKind::kRainshadow ||
                                   context.tick % (biological(cell->material) ? 64U : 32U) == 0U;
      if (evaporation_due) {
        state_.moisture[index] = subtract_byte(state_.moisture[index], dry_season ? 2U : 1U);
      }
      if (cell->material == MaterialId::kWater) {
        state_.moisture[index] = add_byte(state_.moisture[index], 22U);
        if (context.tick % 24U == 0U) {
          cell->mass = subtract_byte(cell->mass, 4U);
          if (cell->mass == 0U) {
            *cell = Cell{};
          }
        }
      }
      if (!biological(cell->material)) {
        state_.maturity[index] = 0;
        state_.activity[index] = 0;
      }
    }
  }
  if (context.tick % 24U == 0U) {
    const auto seeps = resource_seep_positions(state_.kind);
    for (const auto& seep : seeps) {
      const std::size_t index = index_of(seep[0], seep[1]);
      state_.nutrient[index] = add_byte(state_.nutrient[index], 22U);
      state_.moisture[index] = add_byte(state_.moisture[index], 28U);
    }
  }
  const std::uint64_t rain_period = state_.kind == EcologyKind::kRainshadow ? 72U : 144U;
  const bool rainy_season = state_.kind != EcologyKind::kRainshadow || state_.season_phase < 128U;
  if (context.tick != 0U && context.tick % rain_period == 0U && rainy_season) {
    const int sweep = static_cast<int>((context.tick / rain_period) % 12U);
    const int x = state_.kind == EcologyKind::kRainshadow ? 2 + sweep : (sweep * 5 + 3) % 16;
    if (rain(context.world, x)) {
      ++stats.rain;
    }
  }
}

void EcologyScene::update_biomass(EcologyTickContext context, EcologySceneStats& stats) noexcept {
  if (context.tick % 12U == 0U) {
    const bool daylight = state_.season_phase < 184U;
    for (std::size_t index = 0; index < kWorldCapacity; ++index) {
      Cell* cell = context.world.try_cell_index(index);
      if (!biological(cell->material) || cell->material == MaterialId::kBiofilm) {
        continue;
      }
      state_.maturity[index] = add_byte(state_.maturity[index], 1U);
      const bool was_dormant = (cell->flags & kEcologyDormantFlag) != 0U;
      // Distinct thresholds keep a drying cell from flickering between active and dormant
      // each physiology tick. A dormant colony needs a meaningful moisture recovery.
      const bool wet = state_.moisture[index] >= (was_dormant ? 28U : 14U);
      const bool hot = cell->temperature > 420;
      if (!wet || hot) {
        cell->flags |= kEcologyDormantFlag;
        state_.activity[index] = 12;
        cell->aux = 12;
        if (!was_dormant) {
          ++stats.dormant;
        }
        cell->mass = subtract_byte(cell->mass, hot ? 9U : 1U);
        if (cell->mass < 20U) {
          if ((cell->flags & kEcologyAnchorFlag) != 0U || cell->material == MaterialId::kRoot) {
            // Dormant roots retain a hydraulic skeleton; pruning still removes old leaves.
            cell->mass = 20;
          } else {
            state_.nutrient[index] = add_byte(state_.nutrient[index], 12U);
            *cell = Cell{};
            ++stats.deaths;
          }
        }
        if (hot) {
          ++stats.damage;
        }
        continue;
      }
      cell->flags &= static_cast<std::uint8_t>(~kEcologyDormantFlag);
      if (was_dormant) {
        ++stats.awakened;
      }
      const bool fungus = cell->material == MaterialId::kMycelium;
      const bool lichen_phototroph =
          state_.kind == EcologyKind::kLichenMutualism && cell->material == MaterialId::kMoss;
      // Lichen moss relies on fungal mineral extraction; it cannot take the same substrate.
      // Full algae need maintenance intake rather than indefinite growth-rate uptake;
      // leaving dissolved resources available lets settled grazers recover and return.
      const unsigned intake_limit =
          cell->material == MaterialId::kAlgae && cell->mass >= 200U ? 1U : (fungus ? 5U : 3U);
      const unsigned uptake =
          lichen_phototroph ? 0U : std::min<unsigned>(state_.nutrient[index], intake_limit);
      state_.nutrient[index] = subtract_byte(state_.nutrient[index], uptake);
      state_.moisture[index] = subtract_byte(state_.moisture[index], 1U);
      stats.resource_uptake = static_cast<std::uint16_t>(stats.resource_uptake + uptake);
      add_reserve(state_.mineral_reserve, uptake);
      if (cell->material == MaterialId::kMoss || cell->material == MaterialId::kAlgae) {
        const bool lichen = state_.kind == EcologyKind::kLichenMutualism;
        const bool mineral_support = !lichen || state_.mineral_reserve >= 2U;
        if (daylight && mineral_support) {
          const unsigned growth = uptake != 0U ? 3U : 1U;
          cell->mass = static_cast<std::uint8_t>(std::min<unsigned>(210U, cell->mass + growth));
          add_reserve(state_.carbon_reserve, 3U);
          if (lichen) {
            state_.mineral_reserve = static_cast<std::uint16_t>(state_.mineral_reserve - 2U);
            ++stats.exchanged;
          }
        }
      } else if (fungus && state_.kind != EcologyKind::kLichenMutualism) {
        add_reserve(state_.carbon_reserve, uptake);
        cell->mass = static_cast<std::uint8_t>(std::min<unsigned>(210U, cell->mass + uptake));
      } else if (state_.carbon_reserve != 0U) {
        --state_.carbon_reserve;
        cell->mass = static_cast<std::uint8_t>(std::min<unsigned>(210U, cell->mass + 2U));
        if (fungus) {
          ++stats.exchanged;
        }
      } else {
        cell->mass = std::max<std::uint8_t>(20U, subtract_byte(cell->mass, 1U));
      }
      state_.activity[index] =
          static_cast<std::uint8_t>(32U + std::min<unsigned>(112U, uptake * 20U));
      cell->aux = state_.activity[index];
    }
  }

  MaterialId growth_material = MaterialId::kMoss;
  std::uint64_t growth_period = 30;
  switch (state_.kind) {
  case EcologyKind::kRootWells:
    growth_material = MaterialId::kRoot;
    break;
  case EcologyKind::kMycelialExchange:
    growth_material = MaterialId::kMycelium;
    growth_period = 24;
    break;
  case EcologyKind::kPredatorPrey:
    growth_material = MaterialId::kAlgae;
    growth_period = 24;
    break;
  case EcologyKind::kFloatingColonies:
  case EcologyKind::kMetabolicReef:
    return;
  case EcologyKind::kLichenMutualism:
    growth_material = context.tick / 24U % 2U == 0U ? MaterialId::kMoss : MaterialId::kMycelium;
    growth_period = 24;
    break;
  case EcologyKind::kSporeSuccession:
    growth_material = context.tick / 30U % 2U == 0U ? MaterialId::kMoss : MaterialId::kMycelium;
    break;
  case EcologyKind::kRainshadow:
  case EcologyKind::kCount:
    break;
  }
  if (context.tick % growth_period == 0U) {
    if (context.tick != 0U && context.tick % (growth_period * 12U) == 0U &&
        !can_add_product_material(context.world, growth_material)) {
      retire_leaf(context.world, state_, growth_material, stats);
    }
    static_cast<void>(grow(context.world, state_, context.prng, context.input, growth_material,
                           context.event_budget, stats));
  }
}

void EcologyScene::update_organisms(EcologyTickContext context, EcologySceneStats& stats) noexcept {
  const InputFrame frame = sanitize_input_frame(context.input);
  const bool gravity_available =
      frame.gravity_confidence >= 0.2F && frame.gravity_magnitude >= 0.05F;
  const int gravity_x = gravity_available ? static_cast<int>(frame.gravity.x * 20.0F) : 0;
  const int gravity_y = gravity_available ? static_cast<int>(frame.gravity.y * 20.0F) : 0;
  for (std::size_t slot = 0; slot < state_.organisms.size(); ++slot) {
    Microorganism& organism = state_.organisms[slot];
    if (!organism.active) {
      continue;
    }
    if (organism.age != std::numeric_limits<std::uint16_t>::max()) {
      ++organism.age;
    }
    if (organism.recovery_ticks != 0U) {
      --organism.recovery_ticks;
    }
    const std::size_t local_index = organism_index(organism);
    Cell* local_cell = context.world.try_cell_index(local_index);
    if (organism.kind == MicroorganismKind::kSpore) {
      // Finite seed-bank lifetime prevents unsuccessful spores occupying every slot forever.
      if (organism.age >= 1440U) {
        organism.active = false;
        state_.nutrient[local_index] = add_byte(state_.nutrient[local_index], 12U);
        ++stats.deaths;
        continue;
      }
      const bool established_site = state_.moisture[local_index] >= 32U &&
                                    state_.nutrient[local_index] >= 32U &&
                                    (cell_coordinate(organism.y_q8) >= 8 || organism.age > 360U);
      const MaterialId colonist = slot % 2U == 0U ? MaterialId::kMoss : MaterialId::kMycelium;
      if (established_site && empty(local_cell) &&
          can_add_product_material(context.world, colonist) && context.event_budget.try_consume()) {
        *local_cell = living_cell(colonist, 78);
        state_.nutrient[local_index] = subtract_byte(state_.nutrient[local_index], 32U);
        state_.moisture[local_index] = subtract_byte(state_.moisture[local_index], 16U);
        state_.maturity[local_index] = 0;
        organism.active = false;
        ++stats.grown;
        ++stats.births;
        continue;
      }
      if (cell_coordinate(organism.y_q8) == 15 && !established_site) {
        if (!organism.dormant) {
          ++stats.dormant;
        }
        organism.dormant = true;
      }
      if (!organism.dormant || frame.shake_energy > 0.5F) {
        move_organism(organism, context.world,
                      gravity_x / 2 + sign(static_cast<int>(frame.spin_rate * 100.0F)) * 4,
                      gravity_available ? gravity_y / 2 : 8, stats);
      }
      continue;
    }

    if (organism.dormant) {
      // Require the actual 24-unit reactivation cost, not a surplus that integer
      // diffusion may never deliver to settled cysts in an otherwise wet habitat.
      bool suitable =
          state_.moisture[local_index] >= 12U &&
          (state_.nutrient[local_index] >= 24U || food_near_cyst(context.world, organism));
      if (organism.kind == MicroorganismKind::kHunter) {
        suitable = false;
        for (const Microorganism& prey : state_.organisms) {
          suitable |= prey.active && !prey.dormant && prey.kind == MicroorganismKind::kGrazer &&
                      distance_q8(organism, prey) < 2304;
        }
      }
      if (suitable && organism.recovery_ticks == 0U && context.tick % 24U == 0U) {
        organism.dormant = false;
        organism.energy = 56;
        state_.nutrient[local_index] = subtract_byte(state_.nutrient[local_index], 24U);
        ++stats.awakened;
      } else {
        // Dormant cysts and rafts settle, allowing future encounters with wet resources.
        move_organism(organism, context.world, gravity_x / 4, gravity_y / 4, stats);
        continue;
      }
    }

    int desired_x = 0;
    int desired_y = 0;
    if (organism.kind == MicroorganismKind::kHunter) {
      std::size_t target = state_.organisms.size();
      int nearest = 100000;
      for (std::size_t other = 0; other < state_.organisms.size(); ++other) {
        const Microorganism& prey = state_.organisms[other];
        if (!prey.active || prey.dormant || prey.kind != MicroorganismKind::kGrazer) {
          continue;
        }
        const int distance = distance_q8(organism, prey);
        if (distance < nearest) {
          nearest = distance;
          target = other;
        }
      }
      if (target != state_.organisms.size()) {
        Microorganism& prey = state_.organisms[target];
        desired_x = sign(static_cast<int>(prey.x_q8) - organism.x_q8) * 18;
        desired_y = sign(static_cast<int>(prey.y_q8) - organism.y_q8) * 18;
        if (nearest < 224 && context.tick % 24U == 0U && context.event_budget.try_consume()) {
          prey.dormant = true;
          prey.energy = 0;
          prey.recovery_ticks = 72;
          give_energy(organism, 52);
          const std::size_t prey_index = organism_index(prey);
          state_.nutrient[prey_index] = add_byte(state_.nutrient[prey_index], 16U);
          ++stats.consumed;
          ++stats.deaths;
        }
      }
      if (context.tick % 12U == 0U) {
        organism.energy = subtract_byte(organism.energy, 1U);
      }
    } else if (organism.kind == MicroorganismKind::kGrazer) {
      int best_score = std::numeric_limits<int>::min();
      std::size_t target = kWorldCapacity;
      for (std::size_t index = 0; index < kWorldCapacity; ++index) {
        const Cell& food = context.world.cells()[index];
        if (food.material != MaterialId::kAlgae || food.mass < 24U) {
          continue;
        }
        const int distance = std::abs(x_of(index) * 256 - organism.x_q8) +
                             std::abs(y_of(index) * 256 - organism.y_q8);
        const int score = food.mass * 6 - distance / 4;
        if (score > best_score) {
          best_score = score;
          target = index;
        }
      }
      if (target != kWorldCapacity) {
        desired_x = sign(x_of(target) * 256 - organism.x_q8) * 13;
        desired_y = sign(y_of(target) * 256 - organism.y_q8) * 13;
      }
      for (const Microorganism& hunter : state_.organisms) {
        if (hunter.active && !hunter.dormant && hunter.kind == MicroorganismKind::kHunter &&
            distance_q8(organism, hunter) < 700) {
          desired_x += sign(static_cast<int>(organism.x_q8) - hunter.x_q8) * 19;
          desired_y += sign(static_cast<int>(organism.y_q8) - hunter.y_q8) * 19;
          // At a boundary, escape tangentially instead of repeatedly moving out of bounds.
          if ((organism.y_q8 >= 3700U && desired_y > 0) ||
              (organism.y_q8 <= 140U && desired_y < 0)) {
            desired_y = 0;
            desired_x = (organism.x_q8 < hunter.x_q8 ? -1 : 1) * 30;
          }
          if ((organism.x_q8 >= 3700U && desired_x > 0) ||
              (organism.x_q8 <= 140U && desired_x < 0)) {
            desired_x = 0;
            desired_y = (organism.y_q8 < hunter.y_q8 ? -1 : 1) * 30;
          }
        }
      }
      if (context.tick % 8U == 0U) {
        organism.energy = subtract_byte(organism.energy, 2U);
        if (local_cell->material == MaterialId::kAlgae && local_cell->mass >= 24U) {
          local_cell->mass = subtract_byte(local_cell->mass, 8U);
          give_energy(organism, 9U);
          if (local_cell->mass < 24U && (local_cell->flags & kEcologyAnchorFlag) == 0U) {
            *local_cell = Cell{};
          }
          ++stats.fed;
        }
      }
    } else {
      int centre_x = 0;
      int centre_y = 0;
      unsigned neighbors = 0;
      for (const Microorganism& other : state_.organisms) {
        if (&other == &organism || !other.active || other.dormant ||
            other.kind != MicroorganismKind::kFloater || distance_q8(organism, other) > 1500) {
          continue;
        }
        centre_x += other.x_q8;
        centre_y += other.y_q8;
        ++neighbors;
        if (distance_q8(organism, other) < 300) {
          desired_x += sign(static_cast<int>(organism.x_q8) - other.x_q8) * 8;
          desired_y += sign(static_cast<int>(organism.y_q8) - other.y_q8) * 8;
        }
      }
      if (neighbors != 0U) {
        desired_x +=
            std::clamp((centre_x / static_cast<int>(neighbors) - organism.x_q8) / 48, -8, 8);
        desired_y +=
            std::clamp((centre_y / static_cast<int>(neighbors) - organism.y_q8) / 48, -8, 8);
      }
      if (organism.energy >= 100U) {
        desired_x -= gravity_x / 2;
        desired_y -= gravity_y / 2;
      } else {
        // Hungry colonies descend/steer toward food instead of parking at a dry surface.
        int best_food_score = std::numeric_limits<int>::min();
        std::size_t food_target = local_index;
        for (std::size_t index = 0; index < kWorldCapacity; ++index) {
          const int distance = std::abs(x_of(index) * 256 - organism.x_q8) +
                               std::abs(y_of(index) * 256 - organism.y_q8);
          const int score = state_.nutrient[index] * 8 + state_.moisture[index] * 3 - distance / 8;
          if (score > best_food_score) {
            best_food_score = score;
            food_target = index;
          }
        }
        desired_x += sign(x_of(food_target) * 256 - organism.x_q8) * 18;
        desired_y += sign(y_of(food_target) * 256 - organism.y_q8) * 18;
      }
      const int x = cell_coordinate(organism.x_q8);
      const int y = cell_coordinate(organism.y_q8);
      int best = state_.nutrient[local_index];
      for (const auto& direction : kDirections) {
        const int nx = x + direction[0];
        const int ny = y + direction[1];
        if (!context.world.in_bounds(nx, ny)) {
          continue;
        }
        const int value = state_.nutrient[index_of(nx, ny)];
        if (value > best) {
          best = value;
          desired_x += direction[0] * 6;
          desired_y += direction[1] * 6;
        }
      }
      if (context.tick % 12U == 0U) {
        const unsigned intake = std::min<unsigned>(5U, state_.nutrient[local_index]);
        state_.nutrient[local_index] = subtract_byte(state_.nutrient[local_index], intake);
        organism.energy = subtract_byte(organism.energy, 3U);
        if (state_.moisture[local_index] >= 12U && state_.season_phase < 184U) {
          give_energy(organism, intake + 1U);
        }
        if (intake != 0U) {
          ++stats.fed;
        }
      }
    }

    if (organism.energy == 0U) {
      organism.dormant = true;
      organism.recovery_ticks = 120;
      organism.heading_x = 0;
      organism.heading_y = 0;
      ++stats.dormant;
      continue;
    }
    desired_x += gravity_x / 6;
    desired_y += gravity_y / 6;
    move_organism(organism, context.world, desired_x, desired_y, stats);

    if (organism.kind != MicroorganismKind::kHunter && organism.energy >= 184U &&
        organism.age > 120U && context.tick % 90U == 0U) {
      const std::size_t vacant = vacant_organism(state_);
      if (vacant != state_.organisms.size() && context.event_budget.try_consume()) {
        const Microorganism parent = organism;
        state_.organisms[vacant] = parent;
        Microorganism& child = state_.organisms[vacant];
        child.age = 0;
        child.energy = 60;
        child.x_q8 = static_cast<std::uint16_t>(
            std::clamp(static_cast<int>(child.x_q8) + (slot % 2U == 0U ? 256 : -256), 0, 3840));
        organism.energy = subtract_byte(organism.energy, 72U);
        ++stats.births;
      }
    }
  }

  if (state_.kind == EcologyKind::kSporeSuccession && context.tick != 0U &&
      context.tick % 180U == 0U) {
    const std::size_t vacant = vacant_organism(state_);
    if (vacant != state_.organisms.size()) {
      const std::size_t start = context.prng.bounded(static_cast<std::uint32_t>(kWorldCapacity));
      for (std::size_t offset = 0; offset < kWorldCapacity; ++offset) {
        const std::size_t index = (start + offset) % kWorldCapacity;
        Cell* cell = context.world.try_cell_index(index);
        if ((cell->material == MaterialId::kMoss || cell->material == MaterialId::kMycelium) &&
            cell->mass >= 160U && state_.maturity[index] >= 12U &&
            (cell->flags & kEcologyDormantFlag) == 0U && context.event_budget.try_consume()) {
          add_organism(state_, vacant, MicroorganismKind::kSpore, x_of(index), y_of(index) - 2, 96);
          cell->mass = subtract_byte(cell->mass, 44U);
          ++stats.births;
          break;
        }
      }
    }
  }
  recount_organisms(state_);
}

void EcologyScene::update_metabolism(EcologyTickContext context,
                                     EcologySceneStats& stats) noexcept {
  if (state_.kind != EcologyKind::kMetabolicReef || context.tick % 6U != 0U) {
    return;
  }
  const auto previous = state_.activity;
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    Cell* cell = context.world.try_cell_index(index);
    if (cell->material != MaterialId::kBiofilm) {
      continue;
    }
    state_.activity[index] = subtract_byte(previous[index], 16U);
    bool neighbor_signal = false;
    for (const auto& direction : kDirections) {
      const int x = x_of(index) + direction[0];
      const int y = y_of(index) + direction[1];
      if (context.world.in_bounds(x, y) && previous[index_of(x, y)] >= 176U) {
        neighbor_signal = true;
      }
    }
    const bool pacemaker = (cell->flags & kEcologyAnchorFlag) != 0U && context.tick % 180U == 0U &&
                           state_.nutrient[index] >= 64U;
    if (previous[index] == 0U && state_.nutrient[index] >= 24U && state_.moisture[index] >= 12U &&
        (neighbor_signal || pacemaker) && context.event_budget.try_consume()) {
      state_.activity[index] = 240;
      state_.nutrient[index] = subtract_byte(state_.nutrient[index], 24U);
      state_.moisture[index] = subtract_byte(state_.moisture[index], 2U);
      ++stats.pulses;
    }
    cell->aux = state_.activity[index];
    cell->flags =
        static_cast<std::uint8_t>((cell->flags & static_cast<std::uint8_t>(~kEcologyDormantFlag)) |
                                  (state_.nutrient[index] < 24U ? kEcologyDormantFlag : 0U));
  }
}

void EcologyScene::disturb(EcologyTickContext context, EcologySceneStats& stats) noexcept {
  if (state_.disturbance_cooldown != 0U) {
    --state_.disturbance_cooldown;
  }
  const InputFrame frame = sanitize_input_frame(context.input);
  const float strength = std::max({frame.shake_energy, frame.tap_impulse, frame.motion_energy,
                                   frame.noise_event ? frame.noise_impulse : 0.0F});
  if (strength < 0.65F || state_.disturbance_cooldown != 0U ||
      !context.event_budget.try_consume()) {
    return;
  }
  state_.disturbance_cooldown = 36;
  if (state_.kind == EcologyKind::kMetabolicReef) {
    const std::size_t start = context.prng.bounded(static_cast<std::uint32_t>(kWorldCapacity));
    for (std::size_t offset = 0; offset < kWorldCapacity; ++offset) {
      const std::size_t index = (start + offset) % kWorldCapacity;
      if (context.world.cells()[index].material == MaterialId::kBiofilm &&
          state_.nutrient[index] >= 24U) {
        state_.activity[index] = 240;
        context.world.try_cell_index(index)->aux = 240;
        state_.nutrient[index] = subtract_byte(state_.nutrient[index], 24U);
        ++stats.pulses;
        break;
      }
    }
  } else {
    unsigned affected = 0;
    const std::size_t start = context.prng.bounded(static_cast<std::uint32_t>(kWorldCapacity));
    for (std::size_t offset = 0; offset < kWorldCapacity && affected < 2U; ++offset) {
      const std::size_t index = (start + offset) % kWorldCapacity;
      Cell* cell = context.world.try_cell_index(index);
      if (!biological(cell->material)) {
        continue;
      }
      const std::uint8_t removed = static_cast<std::uint8_t>(std::min<unsigned>(32U, cell->mass));
      cell->mass = static_cast<std::uint8_t>(std::max(20, static_cast<int>(cell->mass) - removed));
      state_.nutrient[index] = add_byte(state_.nutrient[index], removed / 2U);
      state_.moisture[index] = subtract_byte(state_.moisture[index], 24U);
      cell->flags |= kEcologyDormantFlag;
      state_.activity[index] = 8;
      ++affected;
      ++stats.damage;
    }
  }
  for (Microorganism& organism : state_.organisms) {
    if (!organism.active) {
      continue;
    }
    // Multiply-high selection uses exactly one draw per axis. Rejection sampling would have
    // an unbounded theoretical retry count, which is unnecessary for artistic disturbance.
    const auto scatter_axis = [&context]() {
      return static_cast<std::int8_t>(
          static_cast<int>((static_cast<std::uint64_t>(context.prng.next_u32()) * 49U) >> 32U) -
          24);
    };
    organism.heading_x = scatter_axis();
    organism.heading_y = scatter_axis();
    // One deliberate, cooldown-gated disturbance moves a marker by at most 1.5 logical cells
    // per axis. A velocity-only perturbation was subpixel-small and optically indistinct.
    const auto displaced_x = static_cast<std::uint16_t>(
        std::clamp(static_cast<int>(organism.x_q8) + organism.heading_x * 16, 0, 3840));
    const auto displaced_y = static_cast<std::uint16_t>(
        std::clamp(static_cast<int>(organism.y_q8) + organism.heading_y * 16, 0, 3840));
    const Cell* landing =
        context.world.try_cell(cell_coordinate(displaced_x), cell_coordinate(displaced_y));
    if (landing != nullptr && landing->material != MaterialId::kWall &&
        landing->material != MaterialId::kCrust && landing->material != MaterialId::kLava &&
        landing->material != MaterialId::kFire) {
      if (displaced_x != organism.x_q8 || displaced_y != organism.y_q8) {
        ++stats.moved;
      }
      organism.x_q8 = displaced_x;
      organism.y_q8 = displaced_y;
    }
    if (organism.kind == MicroorganismKind::kSpore) {
      organism.dormant = false;
      organism.y_q8 =
          static_cast<std::uint16_t>(std::max(0, static_cast<int>(organism.y_q8) - 512));
    }
  }
}

EcologySceneStats EcologyScene::before_dynamics(EcologyTickContext context) noexcept {
  const InputFrame frame = sanitize_input_frame(context.input);
  const EcologyTickContext safe{context.world, context.prng, frame, context.tick,
                                context.event_budget};
  EcologySceneStats stats{};
  update_environment(safe, stats);
  update_biomass(safe, stats);
  update_organisms(safe, stats);
  update_metabolism(safe, stats);
  disturb(safe, stats);
  return stats;
}

void EcologyScene::after_dynamics(EcologyTickContext context, EcologySceneStats& stats) noexcept {
  const InputFrame frame = sanitize_input_frame(context.input);
  const bool direct_touch =
      frame.slider_active && frame.slider_strength >= 0.35F && context.tick % 12U == 0U;
  if (direct_touch && context.event_budget.try_consume()) {
    const int x = std::clamp(static_cast<int>(frame.slider_position * 15.0F + 0.5F), 0, 15);
    if (rain(context.world, x)) {
      ++stats.rain;
    }
    if (state_.kind == EcologyKind::kMetabolicReef) {
      std::size_t nearest = kWorldCapacity;
      int distance = 100;
      for (std::size_t index = 0; index < kWorldCapacity; ++index) {
        if (context.world.cells()[index].material == MaterialId::kBiofilm &&
            std::abs(x_of(index) - x) < distance) {
          distance = std::abs(x_of(index) - x);
          nearest = index;
        }
      }
      if (nearest != kWorldCapacity) {
        state_.nutrient[nearest] = add_byte(state_.nutrient[nearest], 40U);
        state_.moisture[nearest] = add_byte(state_.moisture[nearest], 24U);
        state_.activity[nearest] = 240;
        context.world.try_cell_index(nearest)->aux = 240;
        ++stats.pulses;
      }
    }
  }
  if (frame.cap_combo_event && context.event_budget.try_consume()) {
    // Coarse edge pinch feeds an existing colony; it never changes agent count.
    std::size_t choice = kWorldCapacity;
    unsigned weakest = 256U;
    for (std::size_t index = 0; index < kWorldCapacity; ++index) {
      if (biological(context.world.cells()[index].material) && state_.moisture[index] < weakest) {
        choice = index;
        weakest = state_.moisture[index];
      }
    }
    if (choice != kWorldCapacity) {
      state_.moisture[choice] = add_byte(state_.moisture[choice], 96U);
      state_.nutrient[choice] = add_byte(state_.nutrient[choice], 48U);
      ++stats.rain;
    }
  }
}

bool EcologyScene::invariants_hold(const World& world) const noexcept {
  if (state_.kind >= EcologyKind::kCount || state_.carbon_reserve > kEcologyReserveLimit ||
      state_.mineral_reserve > kEcologyReserveLimit || state_.season_phase >= 256U ||
      state_.disturbance_cooldown > 36U || !world.invariants_hold()) {
    return false;
  }
  const auto totals = world.totals();
  for (std::size_t material = 1; material < kMaterialCount; ++material) {
    if (totals.cell_count[material] > kProductMaterialCellLimit) {
      return false;
    }
  }
  unsigned active = 0;
  for (const Microorganism& organism : state_.organisms) {
    if (organism.kind > MicroorganismKind::kSpore || organism.x_q8 > kMaximumPositionQ8 ||
        organism.y_q8 > kMaximumPositionQ8 || organism.energy > kMaximumOrganismEnergy ||
        organism.recovery_ticks > 120U || organism.heading_x < -48 || organism.heading_x > 48 ||
        organism.heading_y < -48 || organism.heading_y > 48) {
      return false;
    }
    active += organism.active ? 1U : 0U;
  }
  return active == state_.active_organisms && active <= kMaxMicroorganisms;
}

std::uint64_t EcologyScene::state_hash() const noexcept {
  std::uint64_t hash = 14695981039346656037ULL;
  const auto add_byte_to_hash = [&hash](std::uint8_t value) {
    hash = (hash ^ value) * 1099511628211ULL;
  };
  const auto add_word = [&add_byte_to_hash](std::uint16_t value) {
    add_byte_to_hash(static_cast<std::uint8_t>(value));
    add_byte_to_hash(static_cast<std::uint8_t>(value >> 8U));
  };
  add_byte_to_hash(static_cast<std::uint8_t>(state_.kind));
  for (std::uint8_t value : state_.nutrient) {
    add_byte_to_hash(value);
  }
  for (std::uint8_t value : state_.moisture) {
    add_byte_to_hash(value);
  }
  for (std::uint8_t value : state_.activity) {
    add_byte_to_hash(value);
  }
  for (std::uint8_t value : state_.maturity) {
    add_byte_to_hash(value);
  }
  for (const Microorganism& organism : state_.organisms) {
    add_word(organism.x_q8);
    add_word(organism.y_q8);
    add_byte_to_hash(static_cast<std::uint8_t>(organism.heading_x));
    add_byte_to_hash(static_cast<std::uint8_t>(organism.heading_y));
    add_word(organism.age);
    add_byte_to_hash(organism.energy);
    add_byte_to_hash(organism.recovery_ticks);
    add_byte_to_hash(static_cast<std::uint8_t>(organism.kind));
    add_byte_to_hash(organism.active ? 1U : 0U);
    add_byte_to_hash(organism.dormant ? 1U : 0U);
  }
  add_word(state_.carbon_reserve);
  add_word(state_.mineral_reserve);
  add_word(state_.season_phase);
  add_word(state_.disturbance_cooldown);
  add_byte_to_hash(state_.active_organisms);
  return hash;
}

} // namespace espsand::sim
