#include <unity.h>

#include <array>
#include <cstdlib>
#include <cstring>
#include <new>

#include <espsand/render/product_view.hpp>
#include <espsand/sim/model.hpp>
#include <espsand/sim/scene_limits.hpp>

namespace {
std::size_t allocation_count = 0;
}

void* operator new(std::size_t size) {
  ++allocation_count;
  if (void* memory = std::malloc(size == 0 ? 1 : size)) {
    return memory;
  }
  throw std::bad_alloc();
}
void* operator new[](std::size_t size) {
  return ::operator new(size);
}
void operator delete(void* memory) noexcept {
  std::free(memory);
}
void operator delete[](void* memory) noexcept {
  std::free(memory);
}
void operator delete(void* memory, std::size_t) noexcept {
  std::free(memory);
}
void operator delete[](void* memory, std::size_t) noexcept {
  std::free(memory);
}

namespace {
using namespace espsand;

sim::ModelConfig configuration(sim::SceneId scene, std::uint64_t seed = 3141592653ULL) {
  return {seed, scene, 12, 12};
}

sim::InputFrame handling(std::uint64_t tick) {
  sim::InputFrame input{};
  constexpr std::array<sim::NormalizedVec2, 4> directions{{{0, 1}, {1, 0}, {0, -1}, {-1, 0}}};
  input.gravity = directions[(tick / 60U) % 4U];
  input.gravity_magnitude = 1;
  input.gravity_confidence = 1;
  input.shake_energy = tick % 100U == 40U ? 1 : 0;
  input.tap_impulse = tick % 100U == 75U ? 1 : 0;
  input.slider_active = tick % 35U < 5U;
  input.slider_position = tick % 70U < 35U ? 0.1F : 0.9F;
  input.slider_strength = 1;
  return input;
}

void test_catalogue_is_complete_unique_and_cycles_once() {
  std::array<bool, 256> seen{};
  auto scene = sim::SceneId::kLavaWater;
  for (std::size_t index = 0; index < sim::kProductSceneOrder.size(); ++index) {
    TEST_ASSERT_TRUE(scene == sim::kProductSceneOrder[index]);
    TEST_ASSERT_FALSE(seen[static_cast<unsigned>(scene)]);
    seen[static_cast<unsigned>(scene)] = true;
    const auto description = render::describe_scene(scene);
    TEST_ASSERT_TRUE(std::strlen(description.title) > 4U);
    TEST_ASSERT_TRUE(std::strlen(description.interaction) > 15U);
    scene = sim::next_product_scene(scene);
  }
  TEST_ASSERT_TRUE(scene == sim::SceneId::kLavaWater);
  TEST_ASSERT_TRUE(sim::next_product_scene(static_cast<sim::SceneId>(255)) ==
                   sim::SceneId::kLavaWater);
}

void test_cross_scene_reset_does_not_leak_ecology_or_presentation_history() {
  sim::Model reused;
  render::ScenePresentation presentation;
  for (const auto scene : sim::kProductSceneOrder) {
    reused.init(configuration(scene));
    presentation.reset();
    sim::Model fresh(configuration(scene));
    render::ScenePresentation fresh_presentation;
    TEST_ASSERT_EQUAL_UINT64(fresh.state_hash(), reused.state_hash());
    for (std::uint64_t tick = 0; tick < 180U; ++tick) {
      reused.step(handling(tick));
      fresh.step(handling(tick));
      const auto config = render::product_presentation(scene);
      const auto a = presentation.render(reused.world(), reused.tick(), config,
                                         render::product_overlays(reused));
      const auto b = fresh_presentation.render(fresh.world(), fresh.tick(), config,
                                               render::product_overlays(fresh));
      TEST_ASSERT_EQUAL_UINT64(fresh.state_hash(), reused.state_hash());
      TEST_ASSERT_EQUAL_MEMORY(a.limited_frame.data(), b.limited_frame.data(),
                               sizeof(a.limited_frame));
    }
    reused.reset();
    fresh.reset();
    TEST_ASSERT_EQUAL_UINT64(fresh.state_hash(), reused.state_hash());
  }
}

void test_product_hot_paths_allocate_nothing_and_obey_output_budget() {
  const auto allocations_before = allocation_count;
  for (const auto scene : sim::kProductSceneOrder) {
    sim::Model model(configuration(scene));
    render::ScenePresentation presentation;
    for (std::uint64_t tick = 0; tick < 600U; ++tick) {
      model.step(handling(tick));
      TEST_ASSERT_TRUE(model.invariants_hold());
      const auto before_render = model.state_hash();
      const auto output =
          presentation.render(model.world(), model.tick(), render::product_presentation(scene),
                              render::product_overlays(model));
      TEST_ASSERT_EQUAL_UINT64(before_render, model.state_hash());
      std::uint32_t sum = 0;
      for (const auto pixel : output.limited_frame) {
        sum += pixel.r + pixel.g + pixel.b;
      }
      TEST_ASSERT_EQUAL_UINT32(sum, output.output.emitted_frame_load);
      TEST_ASSERT_TRUE(sum <= render::kDefaultFrameLoadLimit);
      const auto work = model.tick_work_stats();
      TEST_ASSERT_TRUE(work.events.used <= work.events.limit);
      TEST_ASSERT_TRUE(work.reactions.used <= work.reactions.limit);
    }
  }
  TEST_ASSERT_EQUAL_UINT64(allocations_before, allocation_count);
}
} // namespace

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_catalogue_is_complete_unique_and_cycles_once);
  RUN_TEST(test_cross_scene_reset_does_not_leak_ecology_or_presentation_history);
  RUN_TEST(test_product_hot_paths_allocate_nothing_and_obey_output_budget);
  return UNITY_END();
}
