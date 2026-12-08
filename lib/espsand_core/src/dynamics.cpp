#include <espsand/sim/dynamics.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace espsand::sim {
namespace {

struct Direction {
  int dx = 0;
  int dy = 0;
  bool active = false;
};

std::uint8_t unit_to_q8(float value) noexcept {
  return static_cast<std::uint8_t>(value * 255.0F + 0.5F);
}

std::int8_t decay_motion(std::int8_t value) noexcept {
  if (value > 0) {
    return static_cast<std::int8_t>(std::max(0, static_cast<int>(value) - 8));
  }
  if (value < 0) {
    return static_cast<std::int8_t>(std::min(0, static_cast<int>(value) + 8));
  }
  return 0;
}

std::int16_t clamp_temperature(std::int32_t value) noexcept {
  const std::int32_t minimum = std::numeric_limits<std::int16_t>::min();
  const std::int32_t maximum = std::numeric_limits<std::int16_t>::max();
  return static_cast<std::int16_t>(std::clamp(value, minimum, maximum));
}

Direction choose_gravity_direction(const InputFrame& frame, std::uint64_t tick,
                                   bool interleave_axes = false) noexcept {
  if (frame.gravity_confidence < 0.20F || frame.gravity_magnitude < 0.05F) {
    return {};
  }

  const std::uint32_t x_weight = unit_to_q8(std::fabs(frame.gravity.x));
  const std::uint32_t y_weight = unit_to_q8(std::fabs(frame.gravity.y));
  const std::uint32_t total = x_weight + y_weight;
  if (total == 0U) {
    return {};
  }

  // Legacy scenes keep their accepted trace. New scenes interleave diagonal axes at
  // subsecond cadence instead of spending up to 255 consecutive ticks on one axis.
  const std::uint32_t phase =
      static_cast<std::uint32_t>(interleave_axes ? (tick * 127U) % total : tick % total);
  if (x_weight != 0U && phase < x_weight) {
    return {frame.gravity.x < 0.0F ? -1 : 1, 0, true};
  }
  if (y_weight != 0U) {
    return {0, frame.gravity.y < 0.0F ? -1 : 1, true};
  }
  return {frame.gravity.x < 0.0F ? -1 : 1, 0, true};
}

std::uint8_t disturbance_strength(const InputFrame& frame) noexcept {
  const float maximum = std::max(
      {frame.shake_energy, frame.motion_energy, frame.tap_impulse, std::fabs(frame.spin_rate)});
  return unit_to_q8(maximum);
}

bool mobility_allows(std::uint8_t base, std::uint8_t disturbance, std::uint64_t tick,
                     std::size_t index, std::uint32_t salt, bool decorrelate = false) noexcept {
  const std::uint32_t boosted = static_cast<std::uint32_t>(base) + disturbance / 3U;
  const std::uint32_t effective = std::min<std::uint32_t>(255U, boosted);
  if (effective == 0U) {
    return false;
  }
  if (effective == 255U) {
    return true;
  }

  std::uint32_t phase = static_cast<std::uint32_t>(
      (tick * 37U + static_cast<std::uint64_t>(index) * 53U + salt * 97U) & 0xFFU);
  if (decorrelate) {
    // Independent deterministic gates matter for viscous liquids: two merely shifted
    // low-duty phases can have no intersection and accidentally forbid all lateral motion.
    std::uint32_t mixed = static_cast<std::uint32_t>(tick) * 0x9E3779B9U ^
                          static_cast<std::uint32_t>(index) * 0x85EBCA6BU ^ salt * 0xC2B2AE35U;
    mixed ^= mixed >> 16U;
    mixed *= 0x7FEB352DU;
    mixed ^= mixed >> 15U;
    phase = mixed & 0xFFU;
  }
  return phase < effective;
}

std::size_t ordered_index(std::size_t step, const Direction& gravity) noexcept {
  std::size_t x = step % kWorldWidth;
  std::size_t y = step / kWorldWidth;

  if (gravity.dx > 0) {
    x = kWorldWidth - 1U - x;
  }
  if (gravity.dy > 0) {
    y = kWorldHeight - 1U - y;
  }
  return y * kWorldWidth + x;
}

bool can_displace(const MaterialDynamicsInfo& source, const Cell& target,
                  const MaterialDynamicsInfo& target_info) noexcept {
  if (target.material == MaterialId::kEmpty || target.mass == 0U) {
    return true;
  }
  if (target_info.blocks_transport) {
    return false;
  }

  if (source.transport == TransportKind::kGravity) {
    return source.density > target_info.density;
  }
  if (source.transport == TransportKind::kBuoyant) {
    return source.density < target_info.density;
  }
  return false;
}

void set_motion(Cell& cell, int dx, int dy, std::uint8_t disturbance, bool opposite) noexcept {
  const int sign = opposite ? -1 : 1;
  const int magnitude = 48 + disturbance / 4U;
  cell.motion_x = static_cast<std::int8_t>(sign * dx * magnitude);
  cell.motion_y = static_cast<std::int8_t>(sign * dy * magnitude);
}

bool try_move(World& world, std::size_t source_index, int dx, int dy, std::uint8_t disturbance,
              bool lateral, std::array<bool, kWorldCapacity>& claimed,
              DynamicsStats& stats) noexcept {
  if (claimed[source_index]) {
    return false;
  }

  const int source_x = static_cast<int>(source_index % kWorldWidth);
  const int source_y = static_cast<int>(source_index / kWorldWidth);
  const int target_x = source_x + dx;
  const int target_y = source_y + dy;
  if (!world.in_bounds(target_x, target_y)) {
    return false;
  }

  const std::size_t target_index =
      static_cast<std::size_t>(target_y) * kWorldWidth + static_cast<std::size_t>(target_x);
  if (claimed[target_index]) {
    return false;
  }

  Cell* source_cell = world.try_cell_index(source_index);
  Cell* target_cell = world.try_cell_index(target_index);
  if (source_cell == nullptr || target_cell == nullptr || source_cell->mass == 0U) {
    return false;
  }

  const MaterialDynamicsInfo* source_info = material_dynamics_info(source_cell->material);
  const MaterialDynamicsInfo* target_info = material_dynamics_info(target_cell->material);
  if (source_info == nullptr || target_info == nullptr ||
      !can_displace(*source_info, *target_cell, *target_info)) {
    return false;
  }

  ++stats.transport_attempts;
  const bool swapped = target_cell->material != MaterialId::kEmpty && target_cell->mass != 0U;
  const Cell displaced = *target_cell;
  *target_cell = *source_cell;
  *source_cell = swapped ? displaced : Cell{};

  set_motion(*target_cell, dx, dy, disturbance, false);
  if (swapped) {
    set_motion(*source_cell, dx, dy, disturbance, true);
    ++stats.density_swaps;
  }

  claimed[source_index] = true;
  claimed[target_index] = true;
  ++stats.transport_moves;
  if (lateral) {
    ++stats.lateral_moves;
  }
  if (source_info->transport == TransportKind::kBuoyant) {
    ++stats.gas_moves;
  }
  return true;
}

unsigned like_neighbors(const World& world, int x, int y, MaterialId material) noexcept {
  constexpr int kOffsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  unsigned count = 0;
  for (const auto& offset : kOffsets) {
    const Cell* neighbor = world.try_cell(x + offset[0], y + offset[1]);
    if (neighbor != nullptr && neighbor->material == material && neighbor->mass != 0U) {
      ++count;
    }
  }
  return count;
}

bool cohesion_holds(const World& world, std::size_t index, int dx, int dy,
                    const MaterialDynamicsInfo& info, std::uint8_t disturbance,
                    std::uint64_t tick) noexcept {
  if (info.cohesion == 0U || disturbance >= 192U) {
    return false;
  }
  const int x = static_cast<int>(index % kWorldWidth);
  const int y = static_cast<int>(index / kWorldWidth);
  const unsigned before = like_neighbors(world, x, y, info.id);
  // Ignore the source itself when evaluating the proposed destination's neighborhood.
  const unsigned after_with_source = like_neighbors(world, x + dx, y + dy, info.id);
  const unsigned after = after_with_source == 0U ? 0U : after_with_source - 1U;
  if (before == 0U || after >= before) {
    return false;
  }
  const auto hold = static_cast<std::uint8_t>(
      info.cohesion > disturbance / 2U ? info.cohesion - disturbance / 2U : 0U);
  return mobility_allows(hold, 0U, tick, index, 5U, true);
}

void transport(World& world, const InputFrame& frame, std::uint64_t tick, WorkBudget& event_budget,
               const DynamicsConfig& config, DynamicsStats& stats) noexcept {
  const Direction gravity = choose_gravity_direction(frame, tick, config.advanced);
  stats.gravity_dx = static_cast<std::int8_t>(gravity.dx);
  stats.gravity_dy = static_cast<std::int8_t>(gravity.dy);
  stats.disturbance_q8 = disturbance_strength(frame);

  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    Cell* cell = world.try_cell_index(index);
    if (cell != nullptr) {
      cell->motion_x = decay_motion(cell->motion_x);
      cell->motion_y = decay_motion(cell->motion_y);
    }
  }

  if (!gravity.active) {
    return;
  }

  std::array<bool, kWorldCapacity> claimed{};
  for (std::size_t step = 0; step < kWorldCapacity; ++step) {
    const std::size_t index = ordered_index(step, gravity);
    if (claimed[index]) {
      continue;
    }

    Cell* cell = world.try_cell_index(index);
    if (cell == nullptr || cell->material == MaterialId::kEmpty || cell->mass == 0U) {
      continue;
    }

    const MaterialDynamicsInfo* info = material_dynamics_info(cell->material);
    if (info == nullptr || info->transport == TransportKind::kStatic || info->blocks_transport) {
      continue;
    }

    const int direction_sign = info->transport == TransportKind::kBuoyant ? -1 : 1;
    const int primary_dx = gravity.dx * direction_sign;
    const int primary_dy = gravity.dy * direction_sign;

    // Explicit handling energy can stir a settled layer. At most the fixed event budget
    // is attempted; transport still claims each source/destination once per tick.
    if (config.advanced && stats.disturbance_q8 >= 128U &&
        mobility_allows(static_cast<std::uint8_t>(stats.disturbance_q8 / 2U), 0U, tick, index, 9U,
                        true) &&
        event_budget.try_consume()) {
      const auto direction = static_cast<unsigned>((tick + index * 3U) & 3U);
      const int kick_dx = direction < 2U ? -primary_dy * (direction == 0U ? 1 : -1) : -primary_dx;
      const int kick_dy = direction < 2U ? primary_dx * (direction == 0U ? 1 : -1) : -primary_dy;
      if (try_move(world, index, kick_dx, kick_dy, stats.disturbance_q8, true, claimed, stats)) {
        ++stats.disturbance_moves;
        continue;
      }
    }

    // Motion is a short-lived memory, not self-sustaining propulsion: successful inertial
    // moves retain the decayed velocity rather than receiving try_move's fresh impulse.
    if (config.advanced && info->inertia != 0U) {
      const std::int8_t vx = cell->motion_x;
      const std::int8_t vy = cell->motion_y;
      const bool horizontal = std::abs(static_cast<int>(vx)) >= std::abs(static_cast<int>(vy));
      const int velocity = horizontal ? vx : vy;
      const int inertial_dx = horizontal ? (velocity > 0 ? 1 : -1) : 0;
      const int inertial_dy = horizontal ? 0 : (velocity > 0 ? 1 : -1);
      if (std::abs(velocity) >= 16 && (inertial_dx != primary_dx || inertial_dy != primary_dy) &&
          mobility_allows(info->inertia, 0U, tick, index, 7U, true) &&
          try_move(world, index, inertial_dx, inertial_dy, 0U, false, claimed, stats)) {
        Cell* moved = world.try_cell(static_cast<int>(index % kWorldWidth) + inertial_dx,
                                     static_cast<int>(index / kWorldWidth) + inertial_dy);
        moved->motion_x = vx;
        moved->motion_y = vy;
        ++stats.inertia_moves;
        continue;
      }
    }

    if (!mobility_allows(info->gravity_mobility, stats.disturbance_q8, tick, index, 1U,
                         config.advanced)) {
      continue;
    }
    if (try_move(world, index, primary_dx, primary_dy, stats.disturbance_q8, false, claimed,
                 stats)) {
      continue;
    }

    if (config.advanced && cell->material == MaterialId::kFire && stats.disturbance_q8 < 128U) {
      const Cell* fuel = world.try_cell(static_cast<int>(index % kWorldWidth) + primary_dx,
                                        static_cast<int>(index / kWorldWidth) + primary_dy);
      if (fuel != nullptr && fuel->material == MaterialId::kWax) {
        // A flame touching the solid fuel above it remains attached until conduction
        // melts that contact. It is still finite fuel with a finite flame lifetime;
        // handling can detach it. This stylized boundary condition makes a staged
        // melt/ignition front observable without scripting a scene-specific flame.
        ++stats.attached_flame_ticks;
        continue;
      }
    }

    if (!mobility_allows(info->lateral_mobility, stats.disturbance_q8, tick, index, 2U,
                         config.advanced)) {
      continue;
    }

    const int clockwise_dx = -primary_dy;
    const int clockwise_dy = primary_dx;
    const bool prefer_clockwise =
        frame.spin_rate > 0.15F || (frame.spin_rate >= -0.15F && ((tick + index) & 1U) == 0U);
    const int first_dx = prefer_clockwise ? clockwise_dx : -clockwise_dx;
    const int first_dy = prefer_clockwise ? clockwise_dy : -clockwise_dy;

    if (config.advanced && info->granular) {
      // A supported grain needs a downhill diagonal vacancy. It cannot skate sideways
      // across a flat support like a liquid; rotated gravity rotates the repose rule.
      if (try_move(world, index, primary_dx + first_dx, primary_dy + first_dy, stats.disturbance_q8,
                   true, claimed, stats) ||
          try_move(world, index, primary_dx - first_dx, primary_dy - first_dy, stats.disturbance_q8,
                   true, claimed, stats)) {
        ++stats.granular_slips;
      }
      continue;
    }

    bool held = false;
    for (int sign : {1, -1}) {
      const int dx = sign * first_dx;
      const int dy = sign * first_dy;
      if (config.advanced &&
          cohesion_holds(world, index, dx, dy, *info, stats.disturbance_q8, tick)) {
        held = true;
        continue;
      }
      if (try_move(world, index, dx, dy, stats.disturbance_q8, true, claimed, stats)) {
        held = false;
        break;
      }
    }
    if (held) {
      ++stats.cohesive_holds;
    }
  }
}

using Population = std::array<std::uint16_t, kMaterialCount>;

bool population_limits_enabled(const DynamicsConfig& config) noexcept {
  return config.advanced || config.enforce_population_limit;
}

void update_fire_lifecycle(World& world, const DynamicsConfig& config, Population& populations,
                           DynamicsStats& stats) noexcept {
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    Cell* cell = world.try_cell_index(index);
    if (cell == nullptr || cell->material != MaterialId::kFire) {
      continue;
    }

    if (cell->aux == 0U) {
      cell->aux = 8U;
      cell->temperature = std::max<std::int16_t>(cell->temperature, 900);
      continue;
    }

    --cell->aux;
    if (cell->aux == 0U) {
      if (population_limits_enabled(config) &&
          populations[material_index(MaterialId::kSmoke)] >= config.material_cell_limit) {
        // An expired volatile cell escapes when no smoke slot is available. It
        // must not become an immortal flame or overflow a product population.
        --populations[material_index(MaterialId::kFire)];
        *cell = Cell{};
        ++stats.gas_cells_escaped;
      } else {
        cell->material = MaterialId::kSmoke;
        cell->temperature = static_cast<std::int16_t>(cell->temperature / 2);
        if (population_limits_enabled(config)) {
          --populations[material_index(MaterialId::kFire)];
          ++populations[material_index(MaterialId::kSmoke)];
        }
      }
      ++stats.fire_cells_expired;
    }
  }
}

const ReactionRule* find_reaction(MaterialId first, MaterialId second, bool& reversed) noexcept {
  for (const ReactionRule& rule : kReactionRules) {
    if (rule.first == first && rule.second == second) {
      reversed = false;
      return &rule;
    }
    if (rule.first == second && rule.second == first) {
      reversed = true;
      return &rule;
    }
  }
  return nullptr;
}

void apply_product(Cell& cell, MaterialId material, std::int16_t minimum_temperature,
                   std::uint8_t minimum_aux) noexcept {
  cell.material = material;
  if (cell.temperature < minimum_temperature) {
    cell.temperature = minimum_temperature;
  }
  cell.aux = std::max(cell.aux, minimum_aux);
}

void apply_reaction(World& world, std::size_t first_index, std::size_t second_index,
                    const ReactionRule& rule, bool reversed, WorkBudget& event_budget,
                    DynamicsStats& stats) noexcept {
  Cell* first = world.try_cell_index(first_index);
  Cell* second = world.try_cell_index(second_index);
  if (first == nullptr || second == nullptr) {
    return;
  }

  Cell* rule_first = reversed ? second : first;
  Cell* rule_second = reversed ? first : second;
  apply_product(*rule_first, rule.first_product, rule.first_temperature, rule.first_aux);
  apply_product(*rule_second, rule.second_product, rule.second_temperature, rule.second_aux);

  ++stats.reactions_applied;
  if (!event_budget.try_consume()) {
    return;
  }

  const int first_x = static_cast<int>(first_index % kWorldWidth);
  const int first_y = static_cast<int>(first_index / kWorldWidth);
  const int second_x = static_cast<int>(second_index % kWorldWidth);
  const int second_y = static_cast<int>(second_index / kWorldWidth);
  const int dx = second_x - first_x;
  const int dy = second_y - first_y;
  set_motion(*first, dx, dy, 64U, true);
  set_motion(*second, dx, dy, 64U, false);
  ++stats.reaction_impulses;
}

bool reaction_fits(const ReactionRule& rule, const Population& populations,
                   std::uint16_t limit) noexcept {
  for (MaterialId product : {rule.first_product, rule.second_product}) {
    int next = populations[material_index(product)];
    next -= rule.first == product ? 1 : 0;
    next -= rule.second == product ? 1 : 0;
    next += rule.first_product == product ? 1 : 0;
    next += rule.second_product == product ? 1 : 0;
    if (next > limit) {
      return false;
    }
  }
  return true;
}

void react(World& world, WorkBudget& event_budget, WorkBudget& reaction_budget,
           const DynamicsConfig& config, Population& populations, DynamicsStats& stats) noexcept {
  std::array<bool, kWorldCapacity> reacted{};
  for (std::size_t y = 0; y < kWorldHeight; ++y) {
    for (std::size_t x = 0; x < kWorldWidth; ++x) {
      const std::size_t first_index = y * kWorldWidth + x;
      if (reacted[first_index]) {
        continue;
      }

      constexpr int kNeighborOffsets[2][2] = {{1, 0}, {0, 1}};
      for (const auto& offset : kNeighborOffsets) {
        const int neighbor_x = static_cast<int>(x) + offset[0];
        const int neighbor_y = static_cast<int>(y) + offset[1];
        if (!world.in_bounds(neighbor_x, neighbor_y)) {
          continue;
        }

        const std::size_t second_index = static_cast<std::size_t>(neighbor_y) * kWorldWidth +
                                         static_cast<std::size_t>(neighbor_x);
        if (reacted[second_index]) {
          continue;
        }

        const Cell* first = world.try_cell_index(first_index);
        const Cell* second = world.try_cell_index(second_index);
        if (first == nullptr || second == nullptr) {
          continue;
        }

        bool reversed = false;
        const ReactionRule* rule = find_reaction(first->material, second->material, reversed);
        if (rule == nullptr) {
          continue;
        }

        ++stats.reaction_candidates;
        if (population_limits_enabled(config) &&
            !reaction_fits(*rule, populations, config.material_cell_limit)) {
          ++stats.capped_reactions;
          continue;
        }
        if (!reaction_budget.try_consume()) {
          continue;
        }

        apply_reaction(world, first_index, second_index, *rule, reversed, event_budget, stats);
        if (population_limits_enabled(config)) {
          --populations[material_index(rule->first)];
          --populations[material_index(rule->second)];
          ++populations[material_index(rule->first_product)];
          ++populations[material_index(rule->second_product)];
        }
        reacted[first_index] = true;
        reacted[second_index] = true;
        break;
      }
    }
  }
}

void exchange_heat(World& world, const DynamicsConfig& config, DynamicsStats& stats) noexcept {
  std::array<std::int32_t, kWorldCapacity> deltas{};

  for (std::size_t y = 0; y < kWorldHeight; ++y) {
    for (std::size_t x = 0; x < kWorldWidth; ++x) {
      const std::size_t first_index = y * kWorldWidth + x;
      constexpr int kNeighborOffsets[2][2] = {{1, 0}, {0, 1}};
      for (const auto& offset : kNeighborOffsets) {
        const int neighbor_x = static_cast<int>(x) + offset[0];
        const int neighbor_y = static_cast<int>(y) + offset[1];
        if (!world.in_bounds(neighbor_x, neighbor_y)) {
          continue;
        }

        const std::size_t second_index = static_cast<std::size_t>(neighbor_y) * kWorldWidth +
                                         static_cast<std::size_t>(neighbor_x);
        const Cell* first = world.try_cell_index(first_index);
        const Cell* second = world.try_cell_index(second_index);
        if (first == nullptr || second == nullptr) {
          continue;
        }

        const MaterialDynamicsInfo* first_info = material_dynamics_info(first->material);
        const MaterialDynamicsInfo* second_info = material_dynamics_info(second->material);
        if (first_info == nullptr || second_info == nullptr) {
          continue;
        }

        const std::int32_t difference = static_cast<std::int32_t>(second->temperature) -
                                        static_cast<std::int32_t>(first->temperature);
        std::uint32_t conductivity =
            std::min(first_info->thermal_conductivity, second_info->thermal_conductivity);
        if (config.advanced &&
            ((first->material == MaterialId::kFire && second->material == MaterialId::kWax) ||
             (second->material == MaterialId::kFire && first->material == MaterialId::kWax))) {
          // A dimensionless flame/fuel contact coupling represents local radiant
          // heating as well as conduction. The pair still receives opposite heat
          // deltas; energy is released only by the separate finite fuel reaction.
          conductivity = 64U;
        }
        if (difference == 0 || conductivity == 0U) {
          continue;
        }

        std::int32_t exchange = (difference * static_cast<std::int32_t>(conductivity)) / 1024;
        exchange = std::clamp<std::int32_t>(exchange, -128, 128);
        if (exchange == 0) {
          continue;
        }

        deltas[first_index] += exchange;
        deltas[second_index] -= exchange;
        ++stats.heat_pairs;
      }
    }
  }

  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    Cell* cell = world.try_cell_index(index);
    if (cell == nullptr) {
      continue;
    }

    const MaterialDynamicsInfo* info = material_dynamics_info(cell->material);
    if (info == nullptr) {
      continue;
    }

    std::int32_t temperature = static_cast<std::int32_t>(cell->temperature) + deltas[index];
    const std::int32_t loss = info->ambient_loss;
    if (temperature > 0) {
      temperature = std::max<std::int32_t>(0, temperature - loss);
    } else if (temperature < 0) {
      temperature = std::min<std::int32_t>(0, temperature + loss);
    }
    cell->temperature = clamp_temperature(temperature);
  }
}

bool change_phase(Cell& cell, MaterialId product, std::int16_t temperature, std::uint8_t aux,
                  const DynamicsConfig& config, Population& populations, WorkBudget& reactions,
                  DynamicsStats& stats) noexcept {
  if (populations[material_index(product)] >= config.material_cell_limit) {
    ++stats.capped_reactions;
    return false;
  }
  if (!reactions.try_consume()) {
    return false;
  }
  --populations[material_index(cell.material)];
  ++populations[material_index(product)];
  cell.material = product;
  cell.temperature = temperature;
  cell.aux = aux;
  ++stats.phase_changes;
  return true;
}

void update_phases(World& world, const InputFrame& frame, std::uint64_t tick,
                   const DynamicsConfig& config, Population& populations, WorkBudget& reactions,
                   DynamicsStats& stats) noexcept {
  // Fronts consult the phase map at the beginning of this pass, so a newly deposited
  // crystal cannot nucleate an entire row through iteration-order feedback in one tick.
  std::array<MaterialId, kWorldCapacity> phases{};
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    phases[index] = world.cells()[index].material;
  }
  const Direction gravity = choose_gravity_direction(frame, tick, true);
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    Cell* cell = world.try_cell_index(index);
    if (!is_valid_material(cell->material) || cell->mass == 0U) {
      continue;
    }
    const int x = static_cast<int>(index % kWorldWidth);
    const int y = static_cast<int>(index / kWorldWidth);
    bool adjacent_crystal = false;
    bool adjacent_water = false;
    constexpr int kOffsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& offset : kOffsets) {
      const int nx = x + offset[0];
      const int ny = y + offset[1];
      if (!world.in_bounds(nx, ny)) {
        continue;
      }
      const MaterialId neighbor =
          phases[static_cast<std::size_t>(ny) * kWorldWidth + static_cast<std::size_t>(nx)];
      adjacent_crystal = adjacent_crystal || neighbor == MaterialId::kCrystal;
      adjacent_water = adjacent_water || neighbor == MaterialId::kWater;
    }

    switch (cell->material) {
    case MaterialId::kWater:
      if (cell->temperature >= 320) {
        static_cast<void>(change_phase(*cell, MaterialId::kSteam,
                                       static_cast<std::int16_t>(cell->temperature - 160), 0U,
                                       config, populations, reactions, stats));
      } else if (cell->temperature <= -120) {
        static_cast<void>(change_phase(*cell, MaterialId::kIce,
                                       static_cast<std::int16_t>(cell->temperature + 80), 0U,
                                       config, populations, reactions, stats));
      }
      break;
    case MaterialId::kIce:
      if (cell->temperature >= 40) {
        static_cast<void>(change_phase(*cell, MaterialId::kWater,
                                       static_cast<std::int16_t>(cell->temperature - 40), 0U,
                                       config, populations, reactions, stats));
      }
      break;
    case MaterialId::kLava:
      if (cell->temperature < 160) {
        static_cast<void>(change_phase(*cell, MaterialId::kCrust, cell->temperature, 0U, config,
                                       populations, reactions, stats));
      }
      break;
    case MaterialId::kWax:
      if (cell->temperature >= 180 &&
          change_phase(*cell, MaterialId::kOil, static_cast<std::int16_t>(cell->temperature - 90),
                       0U, config, populations, reactions, stats)) {
        cell->flags = static_cast<std::uint8_t>(cell->flags | kWaxOriginFlag);
      }
      break;
    case MaterialId::kOil:
      if (cell->temperature >= 400) {
        static_cast<void>(change_phase(*cell, MaterialId::kFire,
                                       std::max<std::int16_t>(900, cell->temperature), 22U, config,
                                       populations, reactions, stats));
      } else if ((cell->flags & kWaxOriginFlag) != 0U && cell->temperature < 70) {
        static_cast<void>(change_phase(*cell, MaterialId::kWax,
                                       static_cast<std::int16_t>(cell->temperature + 30), 0U,
                                       config, populations, reactions, stats));
      }
      break;
    case MaterialId::kBrine:
      cell->aux = static_cast<std::uint8_t>(std::min<unsigned>(255U, cell->aux + 1U));
      if (cell->mass >= 120U && cell->temperature < 160 && cell->aux >= 24U && adjacent_crystal &&
          change_phase(*cell, MaterialId::kCrystal, cell->temperature, 0U, config, populations,
                       reactions, stats)) {
        ++stats.crystals_grown;
      }
      break;
    case MaterialId::kCrystal:
      if (adjacent_water) {
        cell->aux = static_cast<std::uint8_t>(std::min<unsigned>(255U, cell->aux + 1U));
      } else if (cell->aux > 0U) {
        --cell->aux;
      }
      if (cell->aux >= 40U && adjacent_water &&
          change_phase(*cell, MaterialId::kBrine, cell->temperature, 0U, config, populations,
                       reactions, stats)) {
        ++stats.crystals_dissolved;
      }
      break;
    case MaterialId::kSteam:
    case MaterialId::kSmoke: {
      cell->aux = static_cast<std::uint8_t>(std::min<unsigned>(255U, cell->aux + 1U));
      const bool exits = gravity.active && !world.in_bounds(x - gravity.dx, y - gravity.dy);
      if (cell->material == MaterialId::kSteam && cell->temperature <= 80 && cell->aux >= 20U) {
        if (change_phase(*cell, MaterialId::kWater, 80, 0U, config, populations, reactions,
                         stats)) {
          break;
        }
      }
      // Finite plumes vent through the up-gravity boundary after a readable dwell, or
      // dissipate after a bounded lifetime if trapped. This is an explicit open system.
      if ((exits && cell->aux >= 32U) || cell->aux >= 224U) {
        --populations[material_index(cell->material)];
        *cell = Cell{};
        ++stats.gas_cells_escaped;
      }
      break;
    }
    default:
      break;
    }
  }
}

} // namespace

DynamicsStats DynamicsEngine::step(World& world, const InputFrame& input, std::uint64_t tick,
                                   WorkBudget& event_budget, WorkBudget& reaction_budget,
                                   const DynamicsConfig& config) const noexcept {
  const InputFrame frame = sanitize_input_frame(input);
  DynamicsStats stats{};
  Population populations{};
  if (population_limits_enabled(config)) {
    populations = world.totals().cell_count;
  }
  transport(world, frame, tick, event_budget, config, stats);
  update_fire_lifecycle(world, config, populations, stats);
  react(world, event_budget, reaction_budget, config, populations, stats);
  exchange_heat(world, config, stats);
  if (config.advanced) {
    update_phases(world, frame, tick, config, populations, reaction_budget, stats);
  }
  return stats;
}

} // namespace espsand::sim
