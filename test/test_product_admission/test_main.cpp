#include <unity.h>

#include <cstddef>
#include <cstdint>

#include <espsand/sim/dynamics.hpp>
#include <espsand/sim/energetic_scenes.hpp>

namespace {
using namespace espsand::sim;
constexpr DynamicsConfig kProductAdmission{false, 15U, true};

Cell cell(MaterialId material, std::uint8_t aux = 0U, std::int16_t temperature = 0) {
  Cell value{};
  value.material = material;
  value.mass = 180U;
  value.aux = aux;
  value.temperature = temperature;
  return value;
}

void row(World& world, MaterialId material, unsigned count, int y = 0, std::uint8_t aux = 0U) {
  for (unsigned x = 0; x < count; ++x) {
    world.set_cell(static_cast<int>(x), y, cell(material, aux));
  }
}

std::uint16_t count(const World& world, MaterialId material) {
  return world.totals().cell_count[material_index(material)];
}

DynamicsStats step(World& world, const DynamicsConfig& config = kProductAdmission,
                   std::uint64_t tick = 0U, const InputFrame& input = {}) {
  WorkBudget events(8U);
  WorkBudget reactions(8U);
  const auto stats = DynamicsEngine{}.step(world, input, tick, events, reactions, config);
  TEST_ASSERT_TRUE(world.invariants_hold());
  TEST_ASSERT_TRUE(events.stats().used <= 8U);
  TEST_ASSERT_TRUE(reactions.stats().used <= 8U);
  return stats;
}

void test_product_reaction_cannot_create_sixteenth_solid() {
  World world;
  row(world, MaterialId::kCrust, 15U);
  world.set_cell(5, 8, cell(MaterialId::kLava, 0U, 1000));
  world.set_cell(6, 8, cell(MaterialId::kWater));
  const auto mass = world.totals().total_mass;
  const auto stats = step(world);
  TEST_ASSERT_EQUAL_UINT16(0U, stats.reactions_applied);
  TEST_ASSERT_TRUE(stats.capped_reactions > 0U);
  TEST_ASSERT_EQUAL_UINT16(15U, count(world, MaterialId::kCrust));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kLava));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kWater));
  TEST_ASSERT_EQUAL_UINT32(mass, world.totals().total_mass);
}

void test_either_full_product_rejects_the_whole_two_cell_reaction() {
  World world;
  row(world, MaterialId::kSteam, 15U);
  world.set_cell(5, 8, cell(MaterialId::kSodiumLike));
  world.set_cell(6, 8, cell(MaterialId::kWater));
  const auto stats = step(world);
  TEST_ASSERT_EQUAL_UINT16(0U, stats.reactions_applied);
  TEST_ASSERT_TRUE(stats.capped_reactions > 0U);
  TEST_ASSERT_EQUAL_UINT16(15U, count(world, MaterialId::kSteam));
  TEST_ASSERT_EQUAL_UINT16(0U, count(world, MaterialId::kFire));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kSodiumLike));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kWater));
}

void test_two_candidates_share_the_last_available_product_slot() {
  World world;
  row(world, MaterialId::kCrust, 14U);
  world.set_cell(3, 6, cell(MaterialId::kLava));
  world.set_cell(4, 6, cell(MaterialId::kWater));
  world.set_cell(9, 9, cell(MaterialId::kLava));
  world.set_cell(10, 9, cell(MaterialId::kWater));
  const auto mass = world.totals().total_mass;
  const auto stats = step(world);
  TEST_ASSERT_EQUAL_UINT16(1U, stats.reactions_applied);
  TEST_ASSERT_TRUE(stats.capped_reactions > 0U);
  TEST_ASSERT_EQUAL_UINT16(15U, count(world, MaterialId::kCrust));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kSteam));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kLava));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kWater));
  TEST_ASSERT_EQUAL_UINT32(mass, world.totals().total_mass);
}

void test_combustion_admission_counts_net_growth_with_aliased_products() {
  World world;
  row(world, MaterialId::kFire, 12U, 0, 20U);
  world.set_cell(3, 6, cell(MaterialId::kFire, 20U));
  world.set_cell(4, 6, cell(MaterialId::kOil));
  world.set_cell(9, 9, cell(MaterialId::kFire, 20U));
  world.set_cell(10, 9, cell(MaterialId::kOil));
  const auto stats = step(world);
  // Oil + Fire -> Fire + Fire consumes one existing fire: it needs one slot,
  // not two. The second independent pair must then be deferred.
  TEST_ASSERT_EQUAL_UINT16(1U, stats.reactions_applied);
  TEST_ASSERT_TRUE(stats.capped_reactions > 0U);
  TEST_ASSERT_EQUAL_UINT16(15U, count(world, MaterialId::kFire));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kOil));
}

void test_saturated_smoke_does_not_make_expired_fire_immortal() {
  for (unsigned initial_smoke : {14U, 15U}) {
    World world;
    row(world, MaterialId::kSmoke, initial_smoke);
    world.set_cell(3, 8, cell(MaterialId::kFire, 1U));
    world.set_cell(9, 8, cell(MaterialId::kFire, 1U));
    const auto before = world.totals().total_mass;
    const auto stats = step(world);
    const unsigned escaped = initial_smoke + 2U - 15U;
    TEST_ASSERT_EQUAL_UINT16(2U, stats.fire_cells_expired);
    TEST_ASSERT_EQUAL_UINT16(escaped, stats.gas_cells_escaped);
    TEST_ASSERT_EQUAL_UINT16(0U, count(world, MaterialId::kFire));
    TEST_ASSERT_EQUAL_UINT16(15U, count(world, MaterialId::kSmoke));
    TEST_ASSERT_EQUAL_UINT32(before - 180U * escaped, world.totals().total_mass);
  }
}

void test_lifecycle_releases_a_slot_before_reaction_admission() {
  World world;
  row(world, MaterialId::kFire, 14U, 0, 20U);
  world.try_cell(0, 0)->aux = 1U;
  world.set_cell(6, 8, cell(MaterialId::kFire, 20U));
  world.set_cell(7, 8, cell(MaterialId::kOil));
  const auto stats = step(world);
  TEST_ASSERT_EQUAL_UINT16(1U, stats.fire_cells_expired);
  TEST_ASSERT_EQUAL_UINT16(1U, stats.reactions_applied);
  TEST_ASSERT_EQUAL_UINT16(15U, count(world, MaterialId::kFire));
  TEST_ASSERT_EQUAL_UINT16(1U, count(world, MaterialId::kSmoke));
  TEST_ASSERT_EQUAL_UINT16(0U, count(world, MaterialId::kOil));
}

void test_admission_alone_does_not_enable_advanced_transport_or_phases() {
  World admitted;
  admitted.set_cell(3, 2, cell(MaterialId::kWater, 0U, 800));
  admitted.set_cell(9, 9, cell(MaterialId::kIce, 0U, 200));
  admitted.set_cell(5, 11, cell(MaterialId::kWax, 0U, 300));
  admitted.set_cell(10, 4, cell(MaterialId::kGel));
  admitted.set_cell(10, 5, cell(MaterialId::kGel));
  admitted.set_cell(11, 5, cell(MaterialId::kGel));
  World generic = admitted;
  InputFrame input{};
  input.gravity = {0.7F, 0.7F};
  input.gravity_confidence = 1.0F;
  input.gravity_magnitude = 1.0F;
  for (unsigned tick = 0; tick < 48U; ++tick) {
    input.shake_energy = tick % 11U == 0U ? 0.9F : 0.0F;
    const auto stats = step(admitted, kProductAdmission, tick, input);
    step(generic, {}, tick, input);
    TEST_ASSERT_EQUAL_UINT16(0U, stats.phase_changes);
    TEST_ASSERT_EQUAL_UINT16(0U, stats.inertia_moves);
    TEST_ASSERT_EQUAL_UINT16(0U, stats.disturbance_moves);
    TEST_ASSERT_EQUAL_MEMORY(generic.cells().data(), admitted.cells().data(), sizeof(World));
  }
  TEST_ASSERT_EQUAL_UINT16(1U, count(admitted, MaterialId::kWater));
  TEST_ASSERT_EQUAL_UINT16(1U, count(admitted, MaterialId::kIce));
  TEST_ASSERT_EQUAL_UINT16(1U, count(admitted, MaterialId::kWax));
}

void test_generic_default_preserves_unrestricted_fixture_behavior() {
  World solid;
  row(solid, MaterialId::kCrust, 15U);
  solid.set_cell(5, 8, cell(MaterialId::kLava));
  solid.set_cell(6, 8, cell(MaterialId::kWater));
  TEST_ASSERT_EQUAL_UINT16(1U, step(solid, {}).reactions_applied);
  TEST_ASSERT_EQUAL_UINT16(16U, count(solid, MaterialId::kCrust));
  World gas;
  row(gas, MaterialId::kSmoke, 15U);
  gas.set_cell(5, 8, cell(MaterialId::kFire, 1U));
  const auto before = gas.totals().total_mass;
  const auto stats = step(gas, {});
  TEST_ASSERT_EQUAL_UINT16(1U, stats.fire_cells_expired);
  TEST_ASSERT_EQUAL_UINT16(0U, stats.gas_cells_escaped);
  TEST_ASSERT_EQUAL_UINT16(16U, count(gas, MaterialId::kSmoke));
  TEST_ASSERT_EQUAL_UINT32(before, gas.totals().total_mass);
}

void test_direct_oil_ignition_paths_admit_only_the_last_fire_slot() {
  for (unsigned path = 0U; path < 3U; ++path) {
    for (unsigned initial_fire : {14U, 15U}) {
      World world;
      row(world, MaterialId::kFire, initial_fire, 0, 20U);
      world.set_cell(6, 8, cell(MaterialId::kOil));
      world.set_cell(7, 8, cell(MaterialId::kOil));
      Pcg32 prng(7U);
      OilFireScene scene;
      InputFrame input{};
      input.cap_combo_event = path == 1U;
      input.slider_active = path == 2U;
      input.slider_strength = 1.0F;
      input.slider_position = 6.0F / 15.0F;
      const std::uint64_t tick = path == 0U ? 340U : (path == 1U ? 1U : 12U);
      for (unsigned attempt = 0U; attempt < 2U; ++attempt) {
        WorkBudget events(8U);
        EnergeticSceneTickContext context{world, prng, input, tick, events};
        OilFireSceneStats stats{};
        if (path == 2U) {
          scene.after_dynamics(context, stats);
        } else {
          stats = scene.before_dynamics(context);
        }
        const unsigned expected_ignitions = initial_fire == 14U && attempt == 0U ? 1U : 0U;
        TEST_ASSERT_EQUAL_UINT16(expected_ignitions, stats.autonomous_ignitions +
                                                         stats.combo_ignitions +
                                                         stats.touch_ignitions);
        TEST_ASSERT_EQUAL_UINT16(15U, count(world, MaterialId::kFire));
        TEST_ASSERT_EQUAL_UINT16(initial_fire == 14U ? 1U : 2U, count(world, MaterialId::kOil));
        TEST_ASSERT_TRUE(world.invariants_hold());
      }
    }
  }
}
} // namespace

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_product_reaction_cannot_create_sixteenth_solid);
  RUN_TEST(test_either_full_product_rejects_the_whole_two_cell_reaction);
  RUN_TEST(test_two_candidates_share_the_last_available_product_slot);
  RUN_TEST(test_combustion_admission_counts_net_growth_with_aliased_products);
  RUN_TEST(test_saturated_smoke_does_not_make_expired_fire_immortal);
  RUN_TEST(test_lifecycle_releases_a_slot_before_reaction_admission);
  RUN_TEST(test_admission_alone_does_not_enable_advanced_transport_or_phases);
  RUN_TEST(test_generic_default_preserves_unrestricted_fixture_behavior);
  RUN_TEST(test_direct_oil_ignition_paths_admit_only_the_last_fire_slot);
  return UNITY_END();
}
