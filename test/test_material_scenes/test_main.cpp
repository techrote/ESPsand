#include <unity.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include <espsand/render/scene_presentation.hpp>
#include <espsand/sim/dynamics.hpp>
#include <espsand/sim/material_scenes.hpp>

namespace {
using namespace espsand::sim;

std::uint64_t world_hash(const World& world) {
  std::uint64_t hash = 14695981039346656037ULL;
  const auto add = [&hash](std::uint8_t byte) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  };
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
  return hash;
}

InputFrame input_at(std::uint64_t tick) {
  InputFrame input{};
  input.gravity_magnitude = 1.0F;
  input.gravity_confidence = 1.0F;
  constexpr float kDirections[4][2] = {{0.0F, 1.0F}, {-1.0F, 0.0F}, {0.7F, -0.7F}, {1.0F, 0.0F}};
  const auto direction = static_cast<std::size_t>((tick / 307U) % 4U);
  input.gravity = {kDirections[direction][0], kDirections[direction][1]};
  input.shake_energy = tick % 71U < 3U ? 0.9F : 0.0F;
  input.tap_impulse = tick % 113U == 0U ? 0.8F : 0.0F;
  input.cap_combo_event = tick % 149U == 0U;
  input.slider_active = tick % 47U < 13U;
  input.slider_strength = 1.0F;
  input.slider_position = static_cast<float>(tick % 16U) / 15.0F;
  return input;
}

InputFrame down() {
  InputFrame input{};
  input.gravity = {0.0F, 1.0F};
  input.gravity_magnitude = 1.0F;
  input.gravity_confidence = 1.0F;
  return input;
}

struct Harness {
  World world{};
  Pcg32 prng{};
  MaterialScene scene{};
  DynamicsEngine dynamics{};
  WorkBudget events{8};
  WorkBudget reactions{8};
  std::uint64_t tick = 0;
  MaterialSceneStats scene_stats{};
  DynamicsStats dynamics_stats{};

  Harness(MaterialSceneKind kind, std::uint64_t seed = 7U) {
    prng.reseed(seed);
    scene.initialize(world, prng, kind);
  }

  void step(const InputFrame& input, std::uint16_t event_limit = 8U) {
    events.reset(event_limit);
    reactions.reset(8U);
    scene_stats = scene.before_dynamics({world, prng, input, tick, events});
    dynamics_stats = dynamics.step(world, input, tick, events, reactions, {true, 15U});
    scene.after_dynamics({world, prng, input, tick, events}, scene_stats);
    ++tick;
    TEST_ASSERT_TRUE(scene.invariants_hold(world));
    TEST_ASSERT_TRUE(events.stats().used <= event_limit);
    TEST_ASSERT_TRUE(reactions.stats().used <= 8U);
  }
};

void test_all_material_scenes_start_sparse_and_distinct() {
  std::array<std::uint64_t, 8> hashes{};
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Harness scene(static_cast<MaterialSceneKind>(kind));
    TEST_ASSERT_TRUE(scene.scene.invariants_hold(scene.world));
    TEST_ASSERT_TRUE(scene.world.totals().occupied_cells >= 18U);
    hashes[kind] = world_hash(scene.world);
    for (unsigned previous = 0; previous < kind; ++previous) {
      TEST_ASSERT_TRUE(hashes[kind] != hashes[previous]);
    }
  }
}

void test_material_anthology_replays_long_mixed_input_and_stays_bounded() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Harness first(static_cast<MaterialSceneKind>(kind), 0xA35U);
    Harness second(static_cast<MaterialSceneKind>(kind), 0xA35U);
    for (unsigned tick = 0; tick < 7200U; ++tick) {
      const InputFrame input = input_at(tick);
      first.step(input);
      second.step(input);
      TEST_ASSERT_EQUAL_UINT64(world_hash(first.world), world_hash(second.world));
      TEST_ASSERT_EQUAL_UINT64(first.prng.state(), second.prng.state());
      TEST_ASSERT_EQUAL_UINT16(first.scene.snapshot().source_reserve,
                               second.scene.snapshot().source_reserve);
      TEST_ASSERT_EQUAL_UINT16(first.scene.snapshot().thermal_charge,
                               second.scene.snapshot().thermal_charge);
    }
  }
}

void test_every_material_scene_responds_to_tilt_and_intervention() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Harness still(static_cast<MaterialSceneKind>(kind));
    Harness handled(static_cast<MaterialSceneKind>(kind));
    for (unsigned tick = 0; tick < 360U; ++tick) {
      still.step(down());
      handled.step(input_at(tick));
    }
    TEST_ASSERT_TRUE(world_hash(still.world) != world_hash(handled.world));
  }
}

void test_post_dynamics_touch_has_spatially_local_consequence() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Harness scene(static_cast<MaterialSceneKind>(kind));
    InputFrame input{};
    input.slider_active = true;
    input.slider_position = 11.0F / 15.0F;
    input.slider_strength = 1.0F;
    MaterialSceneStats stats{};
    scene.scene.after_dynamics({scene.world, scene.prng, input, 12U, scene.events}, stats);
    TEST_ASSERT_EQUAL_UINT16(1, stats.touch_actions);
    TEST_ASSERT_TRUE(std::abs(static_cast<int>(stats.last_injection_x) - 11) <= 3);
    TEST_ASSERT_TRUE(scene.scene.invariants_hold(scene.world));
  }
}

void test_zero_budget_blocks_scene_injection_and_thermal_actions() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Harness scene(static_cast<MaterialSceneKind>(kind));
    InputFrame input{};
    input.cap_combo_event = true;
    input.slider_active = true;
    input.slider_position = 0.5F;
    input.slider_strength = 1.0F;
    scene.step(input, 0U);
    TEST_ASSERT_EQUAL_UINT16(0, scene.scene_stats.injections);
    TEST_ASSERT_EQUAL_UINT16(0, scene.scene_stats.thermal_drives);
    TEST_ASSERT_EQUAL_UINT16(0, scene.scene_stats.touch_actions);
  }
}

void test_heat_crystal_and_wax_scenes_use_shared_phase_mechanics() {
  for (MaterialSceneKind kind :
       {MaterialSceneKind::kHydrothermal, MaterialSceneKind::kVapourChamber,
        MaterialSceneKind::kCrystalGeode, MaterialSceneKind::kThawSpring,
        MaterialSceneKind::kEmberVein}) {
    Harness scene(kind);
    std::uint32_t phases = 0;
    for (unsigned tick = 0; tick < 720U; ++tick) {
      scene.step(down());
      phases += scene.dynamics_stats.phase_changes;
    }
    TEST_ASSERT_TRUE(phases > 0U);
  }
}

void test_every_material_scene_respects_exact_output_envelope() {
  for (unsigned kind = 0; kind < 8U; ++kind) {
    Harness scene(static_cast<MaterialSceneKind>(kind));
    espsand::render::ScenePresentation presentation;
    for (unsigned tick = 0; tick < 720U; ++tick) {
      scene.step(input_at(tick));
      espsand::render::OverlayFrame overlay{};
      overlay.reactions_applied = scene.dynamics_stats.reactions_applied;
      const auto result = presentation.render(scene.world, tick, {}, overlay);
      TEST_ASSERT_TRUE(result.output.emitted_frame_load <= 4096U);
    }
  }
}

void test_invalid_kind_and_nonfinite_input_degrade_deterministically() {
  Harness invalid(static_cast<MaterialSceneKind>(255));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(MaterialSceneKind::kHydrothermal),
                        static_cast<int>(invalid.scene.snapshot().kind));
  InputFrame input{};
  input.gravity.x = std::numeric_limits<float>::quiet_NaN();
  input.gravity.y = std::numeric_limits<float>::infinity();
  input.shake_energy = std::numeric_limits<float>::infinity();
  input.slider_active = true;
  input.slider_position = std::numeric_limits<float>::quiet_NaN();
  input.slider_strength = std::numeric_limits<float>::infinity();
  for (unsigned tick = 0; tick < 1000U; ++tick) {
    invalid.step(input);
  }
  TEST_ASSERT_TRUE(invalid.scene.invariants_hold(invalid.world));
}

void test_source_placement_consumes_exactly_one_draw_for_each_request() {
  for (const auto& request : {std::array<unsigned, 2>{3U, 96U}, {3U, 180U}, {7U, 72U}}) {
    Harness scene(static_cast<MaterialSceneKind>(request[0]));
    Pcg32 expected = scene.prng;
    static_cast<void>(expected.next_u32());
    const auto stats =
        scene.scene.before_dynamics({scene.world, scene.prng, down(), request[1], scene.events});
    static_cast<void>(stats);
    TEST_ASSERT_EQUAL_UINT64(expected.state(), scene.prng.state());
  }
}
} // namespace

void setUp() {}
void tearDown() {}
int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_all_material_scenes_start_sparse_and_distinct);
  RUN_TEST(test_material_anthology_replays_long_mixed_input_and_stays_bounded);
  RUN_TEST(test_every_material_scene_responds_to_tilt_and_intervention);
  RUN_TEST(test_post_dynamics_touch_has_spatially_local_consequence);
  RUN_TEST(test_zero_budget_blocks_scene_injection_and_thermal_actions);
  RUN_TEST(test_heat_crystal_and_wax_scenes_use_shared_phase_mechanics);
  RUN_TEST(test_every_material_scene_respects_exact_output_envelope);
  RUN_TEST(test_invalid_kind_and_nonfinite_input_degrade_deterministically);
  RUN_TEST(test_source_placement_consumes_exactly_one_draw_for_each_request);
  return UNITY_END();
}
