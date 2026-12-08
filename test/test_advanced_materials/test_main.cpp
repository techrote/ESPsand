#include <unity.h>

#include <algorithm>
#include <cstdint>

#include <espsand/sim/dynamics.hpp>
#include <espsand/sim/world.hpp>

namespace {
using namespace espsand::sim;

Cell cell(MaterialId material, std::int16_t temperature = 0, std::uint8_t aux = 0) {
  Cell value{};
  value.material = material;
  value.mass = 180U;
  value.temperature = temperature;
  value.aux = aux;
  return value;
}

InputFrame gravity(float x = 0.0F, float y = 1.0F) {
  InputFrame input{};
  input.gravity = {x, y};
  input.gravity_magnitude = 1.0F;
  input.gravity_confidence = 1.0F;
  return input;
}

DynamicsStats step(World& world, std::uint64_t tick = 0, const InputFrame& input = {},
                   std::uint16_t reaction_limit = 8U) {
  WorkBudget events(8);
  WorkBudget reactions(reaction_limit);
  const auto stats = DynamicsEngine{}.step(world, input, tick, events, reactions, {true, 15U});
  TEST_ASSERT_TRUE(events.stats().used <= 8U);
  TEST_ASSERT_TRUE(reactions.stats().used <= reaction_limit);
  TEST_ASSERT_TRUE(world.invariants_hold());
  return stats;
}

void test_thermal_rules_are_opt_in_and_preserve_mass() {
  World legacy;
  legacy.set_cell(5, 5, cell(MaterialId::kWater, 800));
  World advanced = legacy;
  WorkBudget events(8);
  WorkBudget reactions(8);
  DynamicsEngine{}.step(legacy, {}, 0, events, reactions);
  const auto stats = step(advanced);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kWater),
                        static_cast<int>(legacy.try_cell(5, 5)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kSteam),
                        static_cast<int>(advanced.try_cell(5, 5)->material));
  TEST_ASSERT_EQUAL_UINT16(1, stats.phase_changes);
  TEST_ASSERT_EQUAL_UINT32(legacy.totals().total_mass, advanced.totals().total_mass);
  TEST_ASSERT_EQUAL_UINT32(8, sizeof(Cell));
}

void test_freeze_melt_uses_separated_thresholds() {
  World world;
  world.set_cell(3, 5, cell(MaterialId::kWater, -500));
  world.set_cell(10, 5, cell(MaterialId::kIce, 200));
  world.set_cell(6, 10, cell(MaterialId::kWater, 0));
  world.set_cell(8, 10, cell(MaterialId::kIce, 0));
  const auto stats = step(world);
  TEST_ASSERT_EQUAL_UINT16(2, stats.phase_changes);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kIce),
                        static_cast<int>(world.try_cell(3, 5)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kWater),
                        static_cast<int>(world.try_cell(10, 5)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kWater),
                        static_cast<int>(world.try_cell(6, 10)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kIce),
                        static_cast<int>(world.try_cell(8, 10)->material));
}

void test_wax_melts_and_remembers_origin_without_freezing_ordinary_oil() {
  World world;
  world.set_cell(3, 3, cell(MaterialId::kWax, 300));
  Cell melt = cell(MaterialId::kOil);
  melt.flags = kWaxOriginFlag;
  world.set_cell(8, 8, melt);
  world.set_cell(12, 8, cell(MaterialId::kOil));
  step(world);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kOil),
                        static_cast<int>(world.try_cell(3, 3)->material));
  TEST_ASSERT_TRUE((world.try_cell(3, 3)->flags & kWaxOriginFlag) != 0U);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kWax),
                        static_cast<int>(world.try_cell(8, 8)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kOil),
                        static_cast<int>(world.try_cell(12, 8)->material));
}

void test_superheated_oil_ignites_then_expires() {
  World world;
  world.set_cell(8, 8, cell(MaterialId::kOil, 1000));
  step(world);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kFire),
                        static_cast<int>(world.try_cell(8, 8)->material));
  for (unsigned tick = 1; tick < 26; ++tick) {
    step(world, tick);
  }
  TEST_ASSERT_EQUAL_UINT16(0, world.totals().cell_count[material_index(MaterialId::kFire)]);
  TEST_ASSERT_EQUAL_UINT16(1, world.totals().cell_count[material_index(MaterialId::kSmoke)]);
}

void test_attached_flame_conducts_a_finite_wax_front() {
  World burning;
  for (int y = 9; y <= 13; ++y) {
    burning.set_cell(8, y, cell(MaterialId::kWax, 100));
  }
  World cold = burning;
  burning.set_cell(8, 14, cell(MaterialId::kFire, 1200, 24));
  unsigned attached = 0U;
  unsigned phases = 0U;
  unsigned reactions = 0U;
  for (unsigned tick = 0; tick < 180U; ++tick) {
    const auto stats = step(burning, tick, gravity());
    step(cold, tick, gravity());
    attached += stats.attached_flame_ticks;
    phases += stats.phase_changes;
    reactions += stats.reactions_applied;
  }
  TEST_ASSERT_TRUE(attached > 0U);
  TEST_ASSERT_TRUE(phases >= 2U);
  TEST_ASSERT_TRUE(reactions > 0U);
  TEST_ASSERT_TRUE(burning.totals().cell_count[material_index(MaterialId::kWax)] < 4U);
  TEST_ASSERT_EQUAL_UINT16(5, cold.totals().cell_count[material_index(MaterialId::kWax)]);
  TEST_ASSERT_EQUAL_UINT16(0, burning.totals().cell_count[material_index(MaterialId::kFire)]);
}

void test_crystal_front_requires_seed_and_cannot_cascade_in_one_tick() {
  World world;
  world.set_cell(3, 5, cell(MaterialId::kCrystal));
  world.set_cell(4, 5, cell(MaterialId::kBrine, 0, 24));
  world.set_cell(5, 5, cell(MaterialId::kBrine, 0, 24));
  world.set_cell(10, 10, cell(MaterialId::kBrine, 0, 24));
  const auto stats = step(world);
  TEST_ASSERT_EQUAL_UINT16(1, stats.crystals_grown);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kCrystal),
                        static_cast<int>(world.try_cell(4, 5)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kBrine),
                        static_cast<int>(world.try_cell(5, 5)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kBrine),
                        static_cast<int>(world.try_cell(10, 10)->material));
  TEST_ASSERT_EQUAL_UINT16(1, step(world, 1).crystals_grown);
}

void test_crystal_dissolution_requires_sustained_water_contact() {
  World wet;
  wet.set_cell(8, 8, cell(MaterialId::kCrystal));
  wet.set_cell(9, 8, cell(MaterialId::kWater));
  World dry;
  dry.set_cell(8, 8, cell(MaterialId::kCrystal));
  unsigned dissolved = 0;
  for (unsigned tick = 0; tick < 40; ++tick) {
    dissolved += step(wet, tick).crystals_dissolved;
    step(dry, tick);
  }
  TEST_ASSERT_EQUAL_UINT(1, dissolved);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kBrine),
                        static_cast<int>(wet.try_cell(8, 8)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kCrystal),
                        static_cast<int>(dry.try_cell(8, 8)->material));
}

void test_cold_steam_condenses_but_trapped_smoke_is_finite() {
  World world;
  world.set_cell(3, 5, cell(MaterialId::kSteam, 0, 20));
  world.set_cell(10, 10, cell(MaterialId::kSmoke, 0, 223));
  const auto stats = step(world);
  TEST_ASSERT_EQUAL_UINT16(1, stats.phase_changes);
  TEST_ASSERT_EQUAL_UINT16(1, stats.gas_cells_escaped);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kWater),
                        static_cast<int>(world.try_cell(3, 5)->material));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kEmpty),
                        static_cast<int>(world.try_cell(10, 10)->material));
}

void test_phase_budget_and_population_limit_both_apply() {
  World world;
  world.set_cell(3, 5, cell(MaterialId::kWater, 800));
  world.set_cell(10, 10, cell(MaterialId::kWater, 800));
  TEST_ASSERT_EQUAL_UINT16(1, step(world, 0, {}, 1U).phase_changes);
  TEST_ASSERT_EQUAL_UINT16(1, world.totals().cell_count[material_index(MaterialId::kSteam)]);
  World full;
  for (int x = 0; x < 15; ++x) {
    full.set_cell(x, 0, cell(MaterialId::kWater));
  }
  full.set_cell(10, 10, cell(MaterialId::kSteam, 0, 20));
  const auto stats = step(full);
  TEST_ASSERT_EQUAL_UINT16(15, full.totals().cell_count[material_index(MaterialId::kWater)]);
  TEST_ASSERT_TRUE(stats.capped_reactions > 0U);
}

void test_combustion_cannot_cross_product_population_limit() {
  World world;
  for (int x = 0; x < 15; ++x) {
    world.set_cell(x, 3, cell(MaterialId::kFire, 900, 20));
  }
  world.set_cell(7, 4, cell(MaterialId::kOil));
  const auto stats = step(world);
  TEST_ASSERT_EQUAL_UINT16(15, world.totals().cell_count[material_index(MaterialId::kFire)]);
  TEST_ASSERT_EQUAL_UINT16(1, world.totals().cell_count[material_index(MaterialId::kOil)]);
  TEST_ASSERT_TRUE(stats.capped_reactions > 0U);
}

void test_grains_settle_on_flat_support_and_avalanche_downhill() {
  World settled;
  settled.set_cell(8, 15, cell(MaterialId::kSand));
  for (unsigned tick = 0; tick < 100; ++tick) {
    step(settled, tick, gravity());
  }
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kSand),
                        static_cast<int>(settled.try_cell(8, 15)->material));
  World slope;
  slope.set_cell(8, 8, cell(MaterialId::kSand));
  slope.set_cell(8, 9, cell(MaterialId::kCrust));
  unsigned slips = 0;
  for (unsigned tick = 0; tick < 8; ++tick) {
    slips += step(slope, tick, gravity()).granular_slips;
  }
  TEST_ASSERT_TRUE(slips > 0U);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kEmpty),
                        static_cast<int>(slope.try_cell(8, 8)->material));
}

void test_viscous_gel_descends_slower_than_water() {
  World water;
  World gel;
  water.set_cell(8, 1, cell(MaterialId::kWater));
  gel.set_cell(8, 1, cell(MaterialId::kGel));
  for (unsigned tick = 0; tick < 8; ++tick) {
    step(water, tick, gravity());
    step(gel, tick, gravity());
  }
  int water_y = 0;
  int gel_y = 0;
  for (std::size_t index = 0; index < kWorldCapacity; ++index) {
    if (water.cells()[index].material == MaterialId::kWater) {
      water_y = static_cast<int>(index / kWorldWidth);
    }
    if (gel.cells()[index].material == MaterialId::kGel) {
      gel_y = static_cast<int>(index / kWorldWidth);
    }
  }
  TEST_ASSERT_TRUE(water_y > gel_y + 2);
}

void test_cohesion_resists_lateral_separation_and_shake_breaks_holds() {
  World calm;
  for (int x = 5; x < 10; ++x) {
    calm.set_cell(x, 15, cell(MaterialId::kGel));
  }
  World shaken = calm;
  unsigned holds = 0;
  unsigned stirred = 0;
  InputFrame disturbed = gravity();
  disturbed.shake_energy = 1.0F;
  for (unsigned tick = 0; tick < 96; ++tick) {
    holds += step(calm, tick, gravity()).cohesive_holds;
    stirred += step(shaken, tick, disturbed).disturbance_moves;
  }
  TEST_ASSERT_TRUE(holds > 0U);
  TEST_ASSERT_TRUE(stirred > 0U);
  TEST_ASSERT_EQUAL_UINT32(calm.totals().total_mass, shaken.totals().total_mass);
}

void test_inertia_is_short_lived_and_does_not_supply_hidden_energy() {
  bool observed = false;
  for (std::uint64_t tick = 0; tick < 32U; ++tick) {
    World world;
    Cell moving = cell(MaterialId::kWater);
    moving.motion_x = 80;
    world.set_cell(8, 8, moving);
    const auto stats = step(world, tick, gravity());
    if (stats.inertia_moves != 0U) {
      observed = true;
      TEST_ASSERT_TRUE(world.try_cell(9, 8)->motion_x < 80);
      TEST_ASSERT_EQUAL_INT8(72, world.try_cell(9, 8)->motion_x);
    }
  }
  TEST_ASSERT_TRUE(observed);
}

void test_diagonal_gravity_interleaves_and_missing_input_stays_bounded() {
  World world;
  unsigned xs = 0;
  unsigned ys = 0;
  for (unsigned tick = 0; tick < 16; ++tick) {
    const auto stats = step(world, tick, gravity(0.7F, 0.7F));
    xs += stats.gravity_dx != 0;
    ys += stats.gravity_dy != 0;
  }
  TEST_ASSERT_TRUE(xs >= 5U);
  TEST_ASSERT_TRUE(ys >= 5U);
  world.set_cell(8, 8, cell(MaterialId::kWater));
  step(world, 20);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialId::kWater),
                        static_cast<int>(world.try_cell(8, 8)->material));
}
} // namespace

void setUp() {}
void tearDown() {}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_thermal_rules_are_opt_in_and_preserve_mass);
  RUN_TEST(test_freeze_melt_uses_separated_thresholds);
  RUN_TEST(test_wax_melts_and_remembers_origin_without_freezing_ordinary_oil);
  RUN_TEST(test_superheated_oil_ignites_then_expires);
  RUN_TEST(test_attached_flame_conducts_a_finite_wax_front);
  RUN_TEST(test_crystal_front_requires_seed_and_cannot_cascade_in_one_tick);
  RUN_TEST(test_crystal_dissolution_requires_sustained_water_contact);
  RUN_TEST(test_cold_steam_condenses_but_trapped_smoke_is_finite);
  RUN_TEST(test_phase_budget_and_population_limit_both_apply);
  RUN_TEST(test_combustion_cannot_cross_product_population_limit);
  RUN_TEST(test_grains_settle_on_flat_support_and_avalanche_downhill);
  RUN_TEST(test_viscous_gel_descends_slower_than_water);
  RUN_TEST(test_cohesion_resists_lateral_separation_and_shake_breaks_holds);
  RUN_TEST(test_inertia_is_short_lived_and_does_not_supply_hidden_energy);
  RUN_TEST(test_diagonal_gravity_interleaves_and_missing_input_stays_bounded);
  return UNITY_END();
}
