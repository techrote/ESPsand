#include <unity.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include <espsand/sim/dynamics.hpp>
#include <espsand/sim/ecology_scenes.hpp>
#include <espsand/sim/scene_limits.hpp>

namespace {

using namespace espsand::sim;

InputFrame gravity(float x = 0.0F, float y = 1.0F) {
  InputFrame input{};
  input.gravity = {x, y};
  input.gravity_magnitude = 1.0F;
  input.gravity_confidence = 1.0F;
  return input;
}

struct Habitat {
  World world{};
  Pcg32 prng{123};
  EcologyScene ecology{};
  DynamicsEngine dynamics{};
  WorkBudget events{8};
  WorkBudget reactions{8};
  std::uint64_t tick = 0;
  std::uint16_t event_limit = 8;

  explicit Habitat(EcologyKind kind, std::uint64_t seed = 123) : prng(seed) {
    ecology.initialize(world, prng, kind);
  }

  EcologySceneStats step(const InputFrame& input = gravity()) {
    events.reset(event_limit);
    reactions.reset(8);
    auto stats = ecology.before_dynamics({world, prng, input, tick, events});
    static_cast<void>(dynamics.step(world, input, tick, events, reactions));
    ecology.after_dynamics({world, prng, input, tick, events}, stats);
    ++tick;
    return stats;
  }
};

struct Counters {
  std::uint64_t grown = 0;
  std::uint64_t fed = 0;
  std::uint64_t consumed = 0;
  std::uint64_t deaths = 0;
  std::uint64_t births = 0;
  std::uint64_t dormant = 0;
  std::uint64_t awakened = 0;
  std::uint64_t moved = 0;
  std::uint64_t uptake = 0;
  std::uint64_t exchanged = 0;
  std::uint64_t pulses = 0;
  std::uint64_t rain = 0;
  std::uint64_t damage = 0;

  void add(const EcologySceneStats& stats) {
    grown += stats.grown;
    fed += stats.fed;
    consumed += stats.consumed;
    deaths += stats.deaths;
    births += stats.births;
    dormant += stats.dormant;
    awakened += stats.awakened;
    moved += stats.moved;
    uptake += stats.resource_uptake;
    exchanged += stats.exchanged;
    pulses += stats.pulses;
    rain += stats.rain;
    damage += stats.damage;
  }
};

std::uint64_t world_hash(const World& world) {
  std::uint64_t result = 14695981039346656037ULL;
  const auto add = [&result](std::uint8_t value) { result = (result ^ value) * 1099511628211ULL; };
  for (const Cell& cell : world.cells()) {
    add(static_cast<std::uint8_t>(cell.material));
    add(cell.mass);
    add(static_cast<std::uint8_t>(cell.motion_x));
    add(static_cast<std::uint8_t>(cell.motion_y));
    add(static_cast<std::uint8_t>(cell.temperature));
    add(static_cast<std::uint8_t>(static_cast<std::uint16_t>(cell.temperature) >> 8U));
    add(cell.aux);
    add(cell.flags);
  }
  return result;
}

void remove_material(World& world, MaterialId material) {
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    Cell* cell = world.try_cell_index(index);
    if (cell->material == material) {
      *cell = Cell{};
    }
  }
}

unsigned material_cells(const World& world, MaterialId material) {
  return world.totals().cell_count[material_index(material)];
}

std::uint32_t material_mass(const World& world, MaterialId material) {
  return world.totals().mass[material_index(material)];
}

unsigned organism_x_sum(const EcologyStateSnapshot& state) {
  unsigned total = 0;
  for (const auto& organism : state.organisms) {
    if (organism.active) {
      total += organism.x_q8;
    }
  }
  return total;
}

void assert_bounded(const Habitat& habitat) {
  TEST_ASSERT_TRUE(habitat.ecology.invariants_hold(habitat.world));
  TEST_ASSERT_TRUE(habitat.events.stats().used <= habitat.events.stats().limit);
  TEST_ASSERT_TRUE(habitat.reactions.stats().used <= habitat.reactions.stats().limit);
}

void test_eight_ecologies_have_distinct_sparse_state_and_no_wall_ring() {
  std::array<std::uint64_t, 8> hashes{};
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Habitat habitat(static_cast<EcologyKind>(kind));
    assert_bounded(habitat);
    TEST_ASSERT_EQUAL_UINT16(0, material_cells(habitat.world, MaterialId::kWall));
    TEST_ASSERT_TRUE(habitat.world.totals().occupied_cells >= 8U);
    hashes[kind] = habitat.ecology.state_hash();
    for (unsigned previous = 0; previous < kind; ++previous) {
      TEST_ASSERT_TRUE(hashes[kind] != hashes[previous]);
    }
  }
  TEST_ASSERT_TRUE(sizeof(EcologyScene) <= 1280U);
}

void test_duplicate_seed_replays_every_field_agent_and_world_cell() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Habitat first(static_cast<EcologyKind>(kind), 0x123456789ABCDEF0ULL);
    Habitat second(static_cast<EcologyKind>(kind), 0x123456789ABCDEF0ULL);
    for (unsigned tick = 0; tick < 2048U; ++tick) {
      auto input = gravity(tick % 240U < 120U ? 0.75F : -0.75F, 0.5F);
      input.shake_energy = tick % 97U == 0U ? 0.9F : 0.0F;
      input.tap_impulse = tick % 113U == 0U ? 1.0F : 0.0F;
      input.cap_combo_event = tick % 149U == 0U;
      input.cap_combo = input.cap_combo_event ? 1.0F : 0.0F;
      input.slider_active = tick % 11U < 3U;
      input.slider_position = static_cast<float>(tick % 31U) / 30.0F;
      input.slider_strength = 1.0F;
      input.spin_rate = tick % 300U < 150U ? 0.4F : -0.4F;
      static_cast<void>(first.step(input));
      static_cast<void>(second.step(input));
      TEST_ASSERT_EQUAL_UINT64(first.ecology.state_hash(), second.ecology.state_hash());
      TEST_ASSERT_EQUAL_UINT64(world_hash(first.world), world_hash(second.world));
      TEST_ASSERT_EQUAL_UINT64(first.prng.state(), second.prng.state());
      assert_bounded(first);
    }
  }
}

void test_reinitialization_reproduces_original_state_after_long_history() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Habitat habitat(static_cast<EcologyKind>(kind), 65537);
    const auto initial_state = habitat.ecology.state_hash();
    const auto initial_world = world_hash(habitat.world);
    const auto initial_prng = habitat.prng.state();
    for (unsigned tick = 0; tick < 600U; ++tick) {
      static_cast<void>(habitat.step());
    }
    habitat.prng.reseed(65537);
    habitat.ecology.initialize(habitat.world, habitat.prng, static_cast<EcologyKind>(kind));
    TEST_ASSERT_EQUAL_UINT64(initial_state, habitat.ecology.state_hash());
    TEST_ASSERT_EQUAL_UINT64(initial_world, world_hash(habitat.world));
    TEST_ASSERT_EQUAL_UINT64(initial_prng, habitat.prng.state());
  }
}

void test_invalid_kind_and_nonfinite_input_degrade_deterministically() {
  Habitat invalid(static_cast<EcologyKind>(255));
  Habitat ordinary(EcologyKind::kRainshadow);
  TEST_ASSERT_EQUAL_UINT64(ordinary.ecology.state_hash(), invalid.ecology.state_hash());
  InputFrame broken{};
  broken.gravity = {std::numeric_limits<float>::quiet_NaN(),
                    std::numeric_limits<float>::infinity()};
  broken.gravity_magnitude = std::numeric_limits<float>::infinity();
  broken.gravity_confidence = std::numeric_limits<float>::quiet_NaN();
  broken.shake_energy = std::numeric_limits<float>::quiet_NaN();
  broken.slider_active = true;
  broken.slider_strength = std::numeric_limits<float>::infinity();
  broken.slider_position = std::numeric_limits<float>::quiet_NaN();
  const auto sanitized = sanitize_input_frame(broken);
  for (unsigned tick = 0; tick < 300U; ++tick) {
    static_cast<void>(invalid.step(broken));
    static_cast<void>(ordinary.step(sanitized));
    TEST_ASSERT_EQUAL_UINT64(ordinary.ecology.state_hash(), invalid.ecology.state_hash());
    TEST_ASSERT_EQUAL_UINT64(world_hash(ordinary.world), world_hash(invalid.world));
    assert_bounded(invalid);
  }
}

void test_biomass_dormancy_has_moisture_hysteresis() {
  Habitat active(EcologyKind::kRainshadow);
  Habitat dormant(EcologyKind::kRainshadow);
  for (Habitat* habitat : {&active, &dormant}) {
    habitat->world.clear();
    Cell moss{};
    moss.material = MaterialId::kMoss;
    moss.mass = 100;
    static_cast<void>(habitat->world.set_cell(0, 0, moss));
    habitat->tick = 1;
    auto input = gravity();
    input.shake_energy = 1.0F;
    static_cast<void>(habitat->step(input)); // 48 ->24 moisture in a controlled corner patch.
    TEST_ASSERT_EQUAL_UINT8(24, habitat->ecology.snapshot().moisture[0]);
    habitat->tick = 12;
  }
  active.world.try_cell(0, 0)->flags &= static_cast<std::uint8_t>(~kEcologyDormantFlag);
  static_cast<void>(active.step());
  static_cast<void>(dormant.step());
  TEST_ASSERT_EQUAL_UINT8(0, active.world.try_cell(0, 0)->flags & kEcologyDormantFlag);
  TEST_ASSERT_TRUE((dormant.world.try_cell(0, 0)->flags & kEcologyDormantFlag) != 0U);
  auto water = gravity();
  water.cap_combo_event = true;
  static_cast<void>(dormant.step(water));
  unsigned recovered = 0;
  while (dormant.tick <= 24U) {
    recovered += dormant.step().awakened;
  }
  TEST_ASSERT_TRUE(recovered > 0U);
  TEST_ASSERT_EQUAL_UINT8(0, dormant.world.try_cell(0, 0)->flags & kEcologyDormantFlag);
}

void test_predated_cyst_cannot_wake_immediately() {
  Habitat habitat(EcologyKind::kPredatorPrey);
  std::size_t victim = kMaxMicroorganisms;
  for (unsigned tick = 0; tick < 1200U && victim == kMaxMicroorganisms; ++tick) {
    const auto before = habitat.ecology.snapshot().organisms;
    const auto stats = habitat.step();
    if (stats.consumed == 0U) {
      continue;
    }
    for (std::size_t slot = 0; slot < kMaxMicroorganisms; ++slot) {
      const auto& after = habitat.ecology.snapshot().organisms[slot];
      if (before[slot].active && !before[slot].dormant && after.dormant &&
          after.recovery_ticks >= 71U) {
        victim = slot;
        break;
      }
    }
  }
  TEST_ASSERT_TRUE(victim != kMaxMicroorganisms);
  for (unsigned tick = 0; tick < 24U; ++tick) {
    static_cast<void>(habitat.step());
    const auto& cyst = habitat.ecology.snapshot().organisms[victim];
    TEST_ASSERT_TRUE(cyst.dormant);
    TEST_ASSERT_TRUE(cyst.recovery_ticks > 0U);
  }
  assert_bounded(habitat);
}

void test_mycelium_consumes_finite_local_nutrient() {
  Habitat habitat(EcologyKind::kMycelialExchange);
  constexpr std::size_t location = 8U * kWorldWidth + 6U;
  const auto before = habitat.ecology.snapshot().nutrient[location];
  TEST_ASSERT_TRUE(before >= 5U);
  habitat.tick = 12; // Physiology runs; diffusion, seeps and growth are not due.
  const auto stats = habitat.step();
  TEST_ASSERT_EQUAL_UINT8(before - 5U, habitat.ecology.snapshot().nutrient[location]);
  TEST_ASSERT_TRUE(stats.resource_uptake > 0U);
  assert_bounded(habitat);

  Habitat absent(EcologyKind::kMycelialExchange);
  remove_material(absent.world, MaterialId::kMycelium);
  absent.tick = 12;
  const auto empty_stats = absent.step();
  TEST_ASSERT_EQUAL_UINT16(0, empty_stats.resource_uptake);
}

void test_full_algae_leave_more_nutrient_for_other_organisms_than_growing_algae() {
  Habitat growing(EcologyKind::kPredatorPrey);
  Habitat full(EcologyKind::kPredatorPrey);
  constexpr std::size_t location = 8U * kWorldWidth + 6U;
  for (Habitat* habitat : {&growing, &full}) {
    habitat->world.clear();
    Cell algae{};
    algae.material = MaterialId::kAlgae;
    algae.mass = habitat == &growing ? 150 : 210;
    static_cast<void>(habitat->world.set_cell(6, 8, algae));
    habitat->tick = 12; // Uptake is due; diffusion and local grazing are not.
  }
  const auto before = full.ecology.snapshot().nutrient[location];
  const auto growing_stats = growing.step();
  const auto full_stats = full.step();
  TEST_ASSERT_TRUE(full_stats.resource_uptake > 0U);
  TEST_ASSERT_TRUE(full_stats.resource_uptake < growing_stats.resource_uptake);
  TEST_ASSERT_TRUE(full.ecology.snapshot().nutrient[location] < before);
  TEST_ASSERT_TRUE(full.ecology.snapshot().nutrient[location] >
                   growing.ecology.snapshot().nutrient[location]);
  TEST_ASSERT_EQUAL_UINT8(210, full.world.try_cell(6, 8)->mass);
  TEST_ASSERT_TRUE(growing.world.try_cell(6, 8)->mass > 150U);
  assert_bounded(full);
  assert_bounded(growing);
}

void test_root_growth_changes_with_gravity() {
  Habitat downward(EcologyKind::kRootWells);
  Habitat upward(EcologyKind::kRootWells);
  const auto initial_world = world_hash(downward.world);
  for (unsigned tick = 0; tick < 360U; ++tick) {
    static_cast<void>(downward.step(gravity(0.0F, 1.0F)));
    static_cast<void>(upward.step(gravity(0.0F, -1.0F)));
  }
  TEST_ASSERT_TRUE(material_cells(downward.world, MaterialId::kRoot) > 4U);
  TEST_ASSERT_TRUE(world_hash(downward.world) != initial_world);
  TEST_ASSERT_TRUE(world_hash(downward.world) != world_hash(upward.world));
}

void test_connected_roots_supply_canopy_water_and_severing_interrupts_it() {
  Habitat connected(EcologyKind::kRootWells);
  Habitat severed(EcologyKind::kRootWells);
  for (Habitat* habitat : {&connected, &severed}) {
    remove_material(habitat->world, MaterialId::kRoot);
    remove_material(habitat->world, MaterialId::kMoss);
    Cell root{};
    root.material = MaterialId::kRoot;
    root.mass = 128;
    for (int y = 2; y <= 14; ++y) {
      static_cast<void>(habitat->world.set_cell(7, y, root));
    }
    Cell leaf{};
    leaf.material = MaterialId::kMoss;
    leaf.mass = 128;
    leaf.flags = kEcologyAnchorFlag;
    static_cast<void>(habitat->world.set_cell(7, 1, leaf));
    habitat->event_limit = 0; // Existing tissue conducts; no branches can bridge the cut.
  }
  static_cast<void>(severed.world.set_cell(7, 8, Cell{}));
  for (unsigned tick = 0; tick < 2400U; ++tick) {
    static_cast<void>(connected.step());
    static_cast<void>(severed.step());
  }
  constexpr std::size_t leaf_index = kWorldWidth + 7U;
  TEST_ASSERT_TRUE(connected.ecology.snapshot().moisture[leaf_index] >
                   severed.ecology.snapshot().moisture[leaf_index]);
  // This is an open, rainy habitat: both leaves may reach the biomass ceiling. The causal
  // witness is additional transported water, not guaranteed death of the severed canopy.
  TEST_ASSERT_TRUE(connected.ecology.snapshot().moisture[leaf_index] >=
                   severed.ecology.snapshot().moisture[leaf_index] + 8U);
  assert_bounded(connected);
  assert_bounded(severed);
}

void test_lichen_phototroph_depends_on_fungal_mineral_supply() {
  Habitat mutualism(EcologyKind::kLichenMutualism);
  Habitat without_fungus(EcologyKind::kLichenMutualism);
  remove_material(without_fungus.world, MaterialId::kMycelium);
  Counters full{};
  Counters missing{};
  for (unsigned tick = 0; tick < 360U; ++tick) {
    full.add(mutualism.step());
    missing.add(without_fungus.step());
  }
  TEST_ASSERT_TRUE(full.exchanged > missing.exchanged * 3U);
  TEST_ASSERT_TRUE(full.uptake > missing.uptake);
  TEST_ASSERT_TRUE(material_mass(mutualism.world, MaterialId::kMoss) >
                   material_mass(without_fungus.world, MaterialId::kMoss));
}

void test_grazers_feed_on_biomass_and_cannot_feed_without_it() {
  Habitat fed(EcologyKind::kPredatorPrey);
  Habitat empty(EcologyKind::kPredatorPrey);
  remove_material(empty.world, MaterialId::kAlgae);
  Counters with_food{};
  Counters without_food{};
  for (unsigned tick = 0; tick < 240U; ++tick) {
    with_food.add(fed.step());
    without_food.add(empty.step());
  }
  TEST_ASSERT_TRUE(with_food.fed > 0U);
  TEST_ASSERT_EQUAL_UINT64(0, without_food.fed);
  TEST_ASSERT_TRUE(with_food.consumed > 0U);
  TEST_ASSERT_TRUE(with_food.awakened > 0U);
}

void test_floaters_have_fractional_motion_and_tilt_changes_trajectory() {
  Habitat left(EcologyKind::kFloatingColonies);
  Habitat right(EcologyKind::kFloatingColonies);
  for (unsigned tick = 0; tick < 60U; ++tick) {
    static_cast<void>(left.step(gravity(-1.0F, 0.0F)));
    static_cast<void>(right.step(gravity(1.0F, 0.0F)));
  }
  // Buoyant colonies move opposite gravity before hunger calls them back to nutrients.
  TEST_ASSERT_TRUE(organism_x_sum(right.ecology.snapshot()) <
                   organism_x_sum(left.ecology.snapshot()));
  bool fractional = false;
  for (const auto& organism : right.ecology.snapshot().organisms) {
    fractional |= organism.active && ((organism.x_q8 % 256U) != 0U || (organism.y_q8 % 256U) != 0U);
  }
  TEST_ASSERT_TRUE(fractional);
}

void test_scatter_uses_a_fixed_number_of_prng_draws() {
  Habitat habitat(EcologyKind::kFloatingColonies);
  habitat.tick = 1; // No autonomous rain/growth/field update is due.
  Pcg32 expected = habitat.prng;
  const unsigned expected_draws = 1U + 2U * habitat.ecology.snapshot().active_organisms;
  for (unsigned i = 0; i < expected_draws; ++i) {
    static_cast<void>(expected.next_u32());
  }
  auto input = gravity();
  input.shake_energy = 1.0F;
  static_cast<void>(habitat.step(input));
  TEST_ASSERT_EQUAL_UINT64(expected.state(), habitat.prng.state());
  assert_bounded(habitat);
}

void test_shake_creates_one_bounded_visible_organism_scatter() {
  Habitat still(EcologyKind::kFloatingColonies);
  Habitat shaken(EcologyKind::kFloatingColonies);
  auto input = gravity();
  input.shake_energy = 1.0F;
  static_cast<void>(still.step());
  static_cast<void>(shaken.step(input));
  bool visible_displacement = false;
  for (std::size_t slot = 0; slot < kMaxMicroorganisms; ++slot) {
    const auto& before = still.ecology.snapshot().organisms[slot];
    const auto& after = shaken.ecology.snapshot().organisms[slot];
    if (!before.active) {
      continue;
    }
    const int dx = std::abs(static_cast<int>(before.x_q8) - after.x_q8);
    const int dy = std::abs(static_cast<int>(before.y_q8) - after.y_q8);
    TEST_ASSERT_TRUE(dx <= 384);
    TEST_ASSERT_TRUE(dy <= 384);
    visible_displacement |= dx + dy >= 256;
  }
  TEST_ASSERT_TRUE(visible_displacement);
  TEST_ASSERT_EQUAL_UINT16(36, shaken.ecology.snapshot().disturbance_cooldown);
  static_cast<void>(shaken.step(input));
  TEST_ASSERT_EQUAL_UINT16(35, shaken.ecology.snapshot().disturbance_cooldown);
  assert_bounded(shaken);
}

void test_spores_germinate_and_seed_bank_slots_continue_turning_over() {
  Habitat habitat(EcologyKind::kSporeSuccession);
  Counters early{};
  Counters late{};
  for (unsigned tick = 0; tick < 4000U; ++tick) {
    const auto stats = habitat.step();
    (tick < 2000U ? early : late).add(stats);
    assert_bounded(habitat);
  }
  TEST_ASSERT_TRUE(early.births >= 4U);
  TEST_ASSERT_TRUE(late.births > 0U);
  TEST_ASSERT_TRUE(late.deaths > 0U);
  TEST_ASSERT_TRUE(late.grown > 0U);
}

void test_metabolic_front_requires_connected_tissue_and_has_refractory_decay() {
  Habitat connected(EcologyKind::kMetabolicReef);
  Habitat broken(EcologyKind::kMetabolicReef);
  static_cast<void>(broken.world.set_cell(5, 10, Cell{}));
  constexpr std::size_t far_end = 7U * kWorldWidth + 11U;
  constexpr std::size_t source = 11U * kWorldWidth + 1U;
  bool arrived = false;
  bool crossed_gap = false;
  bool source_recovered = false;
  for (unsigned tick = 0; tick < 180U; ++tick) {
    static_cast<void>(connected.step());
    static_cast<void>(broken.step());
    arrived |= connected.ecology.snapshot().activity[far_end] >= 176U;
    crossed_gap |= broken.ecology.snapshot().activity[far_end] >= 176U;
    source_recovered |= connected.ecology.snapshot().activity[source] == 0U;
  }
  TEST_ASSERT_TRUE(arrived);
  TEST_ASSERT_FALSE(crossed_gap);
  TEST_ASSERT_TRUE(source_recovered);
}

void test_direct_touch_water_is_visible_near_selected_x_after_physics() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Habitat habitat(static_cast<EcologyKind>(kind));
    InputFrame input = gravity();
    input.slider_active = true;
    input.slider_position = 1.0F;
    input.slider_strength = 1.0F;
    const auto stats = habitat.step(input);
    bool near_touch = false;
    for (int x = 13; x <= 15; ++x) {
      for (int y = 0; y <= 1; ++y) {
        near_touch |= habitat.world.try_cell(x, y)->material == MaterialId::kWater;
      }
    }
    TEST_ASSERT_TRUE(near_touch);
    TEST_ASSERT_TRUE(stats.rain > 0U);
    assert_bounded(habitat);
  }
}

void test_zero_event_budget_blocks_touch_and_disturbance() {
  Habitat habitat(EcologyKind::kRainshadow);
  habitat.event_limit = 0;
  InputFrame input = gravity();
  input.shake_energy = 1.0F;
  input.slider_active = true;
  input.slider_position = 0.5F;
  input.slider_strength = 1.0F;
  input.cap_combo_event = true;
  const auto stats = habitat.step(input);
  TEST_ASSERT_EQUAL_UINT16(0, stats.damage);
  TEST_ASSERT_EQUAL_UINT16(0, stats.rain);
  TEST_ASSERT_EQUAL_UINT16(0, stats.grown);
  TEST_ASSERT_EQUAL_UINT16(0, habitat.events.stats().used);
  TEST_ASSERT_TRUE(habitat.events.stats().dropped > 0U);
  assert_bounded(habitat);
}

void test_motion_damage_is_bounded_cooldown_gated_and_recoverable() {
  Habitat habitat(EcologyKind::kRainshadow);
  auto shake = gravity();
  shake.shake_energy = 1.0F;
  Counters damage{};
  for (unsigned tick = 0; tick < 120U; ++tick) {
    damage.add(habitat.step(shake));
    assert_bounded(habitat);
  }
  TEST_ASSERT_TRUE(damage.damage > 0U);
  TEST_ASSERT_TRUE(damage.damage <= 8U);
  Counters recovery{};
  for (unsigned tick = 0; tick < 600U; ++tick) {
    auto input = gravity();
    input.slider_active = true;
    input.slider_position = 0.2F;
    input.slider_strength = 1.0F;
    recovery.add(habitat.step(input));
  }
  TEST_ASSERT_TRUE(recovery.awakened > 0U);
  TEST_ASSERT_TRUE(recovery.grown > 0U);
}

void test_all_orientations_and_sustained_input_bursts_remain_bounded() {
  constexpr std::array<NormalizedVec2, 9> orientations{{
      {0.0F, 1.0F},
      {1.0F, 0.0F},
      {0.0F, -1.0F},
      {-1.0F, 0.0F},
      {0.7F, 0.7F},
      {-0.7F, 0.7F},
      {-0.7F, -0.7F},
      {0.7F, -0.7F},
      {0.0F, 0.0F},
  }};
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Habitat habitat(static_cast<EcologyKind>(kind));
    for (const auto& direction : orientations) {
      for (unsigned tick = 0; tick < 180U; ++tick) {
        auto input = gravity(direction.x, direction.y);
        if (direction.x == 0.0F && direction.y == 0.0F) {
          input.gravity_confidence = 0.0F;
          input.gravity_magnitude = 0.0F;
        }
        input.shake_energy = 1.0F;
        input.tap_impulse = 1.0F;
        input.motion_energy = 1.0F;
        input.spin_rate = tick % 2U == 0U ? 1.0F : -1.0F;
        input.slider_active = true;
        input.slider_position = tick % 2U == 0U ? 0.0F : 1.0F;
        input.slider_strength = 1.0F;
        input.cap_combo = 1.0F;
        input.cap_combo_event = true;
        input.noise_impulse = 1.0F;
        input.noise_event = true;
        habitat.event_limit = tick % 17U == 0U ? 0U : 8U;
        const auto stats = habitat.step(input);
        TEST_ASSERT_TRUE(stats.damage <= 2U);
        assert_bounded(habitat);
      }
    }
  }
}

void test_long_run_retains_real_ecological_activity_and_population_bounds() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Habitat habitat(static_cast<EcologyKind>(kind));
    Counters late{};
    for (unsigned tick = 0; tick < 20000U; ++tick) {
      const auto stats = habitat.step();
      if (tick >= 10000U) {
        late.add(stats);
      }
      assert_bounded(habitat);
    }
    switch (static_cast<EcologyKind>(kind)) {
    case EcologyKind::kRainshadow:
      TEST_ASSERT_TRUE(late.grown > 0U);
      TEST_ASSERT_TRUE(late.awakened > 0U);
      break;
    case EcologyKind::kRootWells:
    case EcologyKind::kMycelialExchange:
      TEST_ASSERT_TRUE(late.grown > 0U);
      TEST_ASSERT_TRUE(late.uptake > 0U);
      break;
    case EcologyKind::kPredatorPrey:
      TEST_ASSERT_TRUE(late.fed > 0U);
      TEST_ASSERT_TRUE(late.consumed > 0U);
      TEST_ASSERT_TRUE(late.awakened > 0U);
      break;
    case EcologyKind::kFloatingColonies:
      TEST_ASSERT_TRUE(late.fed > 0U);
      TEST_ASSERT_TRUE(late.moved > 0U);
      break;
    case EcologyKind::kLichenMutualism:
      TEST_ASSERT_TRUE(late.exchanged > 0U);
      TEST_ASSERT_TRUE(late.grown > 0U);
      break;
    case EcologyKind::kSporeSuccession:
      TEST_ASSERT_TRUE(late.births > 0U);
      TEST_ASSERT_TRUE(late.deaths > 0U);
      break;
    case EcologyKind::kMetabolicReef:
      TEST_ASSERT_TRUE(late.pulses > 0U);
      break;
    case EcologyKind::kCount:
      TEST_FAIL_MESSAGE("Invalid ecology in qualification");
      break;
    }
  }
}

void test_predator_population_keeps_feeding_after_settled_cyst_recovery() {
  // Seed 1 previously stranded all eight cysts at the lower edge by tick 20000:
  // nutrient stabilized at 29..45, below the old 48-unit wake gate, even though
  // waking spends only 24 units and water/food continued regenerating elsewhere.
  // Full algae also kept drawing growth-rate nutrients, starving remote cyst sites.
  Habitat habitat(EcologyKind::kPredatorPrey, 1);
  Counters window{};
  for (unsigned tick = 0; tick < 100000U; ++tick) {
    window.add(habitat.step());
    assert_bounded(habitat);
    if ((tick + 1U) % 10000U == 0U) {
      TEST_ASSERT_TRUE(window.fed > 0U);
      TEST_ASSERT_TRUE(window.consumed > 0U);
      TEST_ASSERT_TRUE(window.awakened > 0U);
      window = Counters{};
    }
  }
}

} // namespace

void setUp() {}
void tearDown() {}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_eight_ecologies_have_distinct_sparse_state_and_no_wall_ring);
  RUN_TEST(test_duplicate_seed_replays_every_field_agent_and_world_cell);
  RUN_TEST(test_reinitialization_reproduces_original_state_after_long_history);
  RUN_TEST(test_invalid_kind_and_nonfinite_input_degrade_deterministically);
  RUN_TEST(test_biomass_dormancy_has_moisture_hysteresis);
  RUN_TEST(test_predated_cyst_cannot_wake_immediately);
  RUN_TEST(test_mycelium_consumes_finite_local_nutrient);
  RUN_TEST(test_full_algae_leave_more_nutrient_for_other_organisms_than_growing_algae);
  RUN_TEST(test_root_growth_changes_with_gravity);
  RUN_TEST(test_connected_roots_supply_canopy_water_and_severing_interrupts_it);
  RUN_TEST(test_lichen_phototroph_depends_on_fungal_mineral_supply);
  RUN_TEST(test_grazers_feed_on_biomass_and_cannot_feed_without_it);
  RUN_TEST(test_floaters_have_fractional_motion_and_tilt_changes_trajectory);
  RUN_TEST(test_scatter_uses_a_fixed_number_of_prng_draws);
  RUN_TEST(test_shake_creates_one_bounded_visible_organism_scatter);
  RUN_TEST(test_spores_germinate_and_seed_bank_slots_continue_turning_over);
  RUN_TEST(test_metabolic_front_requires_connected_tissue_and_has_refractory_decay);
  RUN_TEST(test_direct_touch_water_is_visible_near_selected_x_after_physics);
  RUN_TEST(test_zero_event_budget_blocks_touch_and_disturbance);
  RUN_TEST(test_motion_damage_is_bounded_cooldown_gated_and_recoverable);
  RUN_TEST(test_all_orientations_and_sustained_input_bursts_remain_bounded);
  RUN_TEST(test_long_run_retains_real_ecological_activity_and_population_bounds);
  RUN_TEST(test_predator_population_keeps_feeding_after_settled_cyst_recovery);
  return UNITY_END();
}
