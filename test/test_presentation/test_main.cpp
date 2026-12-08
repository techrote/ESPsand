#include <unity.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include <espsand/render/scene_effects.hpp>
#include <espsand/render/scene_presentation.hpp>
#include <espsand/sim/ecology_scenes.hpp>
#include <espsand/sim/model.hpp>

namespace {

using espsand::io::Frame8x8;
using espsand::render::OverlayFrame;
using espsand::render::PresentationConfig;
using espsand::render::PresentationMode;
using espsand::render::ProjectionMode;
using espsand::render::RenderConfig;
using espsand::render::ScenePresentation;
using espsand::render::WorldRenderer;
using espsand::sim::Cell;
using espsand::sim::MaterialId;
using espsand::sim::World;

Cell matter(MaterialId material, std::int16_t temperature = 20) {
  Cell cell{};
  cell.material = material;
  cell.mass = 220;
  cell.temperature = temperature;
  return cell;
}

std::uint32_t sum(const Frame8x8& frame) {
  std::uint32_t total = 0;
  for (const auto& pixel : frame) {
    total += pixel.r + pixel.g + pixel.b;
  }
  return total;
}

bool same(const Frame8x8& a, const Frame8x8& b) {
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i].r != b[i].r || a[i].g != b[i].g || a[i].b != b[i].b) {
      return false;
    }
  }
  return true;
}

void test_presentation_is_repeatable_and_cannot_mutate_model() {
  espsand::sim::ModelConfig config{};
  config.scene = espsand::sim::SceneId::kLavaWater;
  espsand::sim::Model model(config);
  ScenePresentation first;
  ScenePresentation second;
  espsand::sim::InputFrame input{};
  input.gravity = {0.0F, 1.0F};
  for (std::uint64_t tick = 0; tick < 300U; ++tick) {
    model.step(input);
    const auto hash = model.state_hash();
    const auto a = first.render(model.world(), model.tick());
    const auto repeated = first.render(model.world(), model.tick());
    const auto b = second.render(model.world(), model.tick());
    TEST_ASSERT_TRUE(same(a.frame, repeated.frame));
    TEST_ASSERT_TRUE(same(a.frame, b.frame));
    TEST_ASSERT_EQUAL_UINT64(hash, model.state_hash());
  }
}

void test_legacy_presentation_reproduces_accepted_blend_path() {
  World before;
  before.set_cell(4, 4, matter(MaterialId::kWater));
  World after;
  after.set_cell(6, 4, matter(MaterialId::kWater));
  PresentationConfig config{};
  config.mode = PresentationMode::kLegacy;
  config.persistence_q8 = 56U;
  ScenePresentation presenter;
  const auto first = presenter.render(before, 0U, config);
  auto expected = WorldRenderer{}.render(after).frame;
  espsand::render::blend_with_previous(expected, first.frame, 56U);
  const auto result = presenter.render(after, 1U, config);
  TEST_ASSERT_TRUE(same(expected, result.frame));
}

void test_motion_mode_preserves_arrival_and_material_identity() {
  World before;
  before.set_cell(4, 4, matter(MaterialId::kWater));
  World after;
  after.set_cell(4, 4, matter(MaterialId::kMoss));
  after.set_cell(6, 4, matter(MaterialId::kWater));
  ScenePresentation presenter;
  presenter.render(before, 0U);
  const auto result = presenter.render(after, 1U);
  const auto raw = WorldRenderer{}.render(after);
  TEST_ASSERT_EQUAL_MEMORY(&raw.frame[18], &result.frame[18], sizeof(espsand::io::Rgb));
  TEST_ASSERT_EQUAL_MEMORY(&raw.frame[19], &result.frame[19], sizeof(espsand::io::Rgb));
  TEST_ASSERT_EQUAL_UINT16(2U, result.stats.fresh_pixels);
}

void test_afterglow_has_finite_support_and_no_hdr_ghosts() {
  World hot;
  hot.set_cell(4, 4, matter(MaterialId::kFire, 1400));
  World empty;
  ScenePresentation presenter;
  PresentationConfig config{};
  config.persistence_q8 = 255U; // adversarial caller; motion mode caps history weight
  presenter.render(hot, 0U, config);
  auto frame = presenter.render(empty, 1U, config);
  TEST_ASSERT_TRUE(frame.stats.afterglow_pixels > 0U);
  TEST_ASSERT_EQUAL_UINT16(0U, frame.stats.hdr_pixels);
  std::uint32_t previous = sum(frame.frame);
  for (std::uint64_t tick = 2; tick <= 32U; ++tick) {
    frame = presenter.render(empty, tick, config);
    TEST_ASSERT_TRUE(sum(frame.frame) <= previous);
    previous = sum(frame.frame);
  }
  TEST_ASSERT_EQUAL_UINT32(0U, sum(frame.frame));
}

void test_transient_overlays_never_enter_persistence_history() {
  World world;
  ScenePresentation presenter;
  OverlayFrame overlays{};
  auto& marker = overlays.markers[0];
  marker.active = true;
  marker.colour = {255U, 180U, 220U};
  marker.x_q8 = 4U * 256U;
  marker.y_q8 = 4U * 256U;
  const auto marked = presenter.render(world, 0U, {}, overlays);
  TEST_ASSERT_TRUE(marked.stats.overlay_pixels > 0U);
  const auto gone = presenter.render(world, 1U);
  TEST_ASSERT_EQUAL_UINT32(0U, sum(gone.frame));
}

void test_marker_subpixel_motion_redistributes_light_continuously() {
  World world;
  OverlayFrame overlays{};
  auto& marker = overlays.markers[0];
  marker.active = true;
  marker.colour = {255U, 0U, 0U};
  marker.x_q8 = 1280U;
  marker.y_q8 = 1152U;
  ScenePresentation presenter;
  const auto a = presenter.render(world, 0U, {}, overlays);
  marker.x_q8 += 64U;
  const auto b = presenter.render(world, 1U, {}, overlays);
  const auto left = 2U * espsand::io::kMatrixWidth + 2U;
  const auto right = left + 1U;
  TEST_ASSERT_TRUE(b.frame[left].r < a.frame[left].r);
  TEST_ASSERT_TRUE(b.frame[right].r > a.frame[right].r);
  TEST_ASSERT_UINT32_WITHIN(2U, sum(a.frame), sum(b.frame));
}

void test_legacy_mite_marker_is_crisp_and_out_of_bounds_marker_is_ignored() {
  World world;
  OverlayFrame overlays{};
  auto& marker = overlays.markers[0];
  marker.active = true;
  marker.subpixel = false;
  marker.colour = {245U, 70U, 245U};
  marker.x_q8 = 5U * 256U;
  marker.y_q8 = 7U * 256U;
  ScenePresentation presenter;
  const auto frame = presenter.render(world, 0U, {}, overlays);
  TEST_ASSERT_EQUAL_UINT16(1U, frame.stats.overlay_pixels);
  TEST_ASSERT_EQUAL_UINT8(245U, frame.frame[26U].r);
  marker.x_q8 = 65535U;
  const auto invalid = presenter.render(world, 1U, {}, overlays);
  TEST_ASSERT_EQUAL_UINT32(0U, sum(invalid.frame));
}

void test_reset_and_seek_remove_unrelated_history() {
  World before;
  before.set_cell(0, 0, matter(MaterialId::kWater));
  World empty;
  ScenePresentation presenter;
  presenter.render(before, 100U);
  TEST_ASSERT_EQUAL_UINT32(0U, sum(presenter.render(empty, 0U).frame));
  presenter.render(before, 1U);
  TEST_ASSERT_EQUAL_UINT32(0U, sum(presenter.render(empty, 30U).frame));
  presenter.render(before, 31U);
  presenter.reset();
  TEST_ASSERT_EQUAL_UINT32(0U, sum(presenter.render(empty, 31U).frame));
}

void test_optional_subpixel_projection_exposes_half_led_motion() {
  World left;
  left.set_cell(6, 7, matter(MaterialId::kWater));
  World right;
  right.set_cell(7, 7, matter(MaterialId::kWater));
  WorldRenderer renderer;
  TEST_ASSERT_TRUE(same(renderer.render(left).frame, renderer.render(right).frame));
  RenderConfig config{};
  config.projection = ProjectionMode::kSubpixel;
  const auto a = renderer.render(left, config);
  const auto b = renderer.render(right, config);
  TEST_ASSERT_FALSE(same(a.frame, b.frame));
  std::uint32_t centroid_a = 0;
  std::uint32_t centroid_b = 0;
  for (std::size_t i = 0; i < a.frame.size(); ++i) {
    centroid_a += a.frame[i].b * static_cast<std::uint32_t>(i % 8U);
    centroid_b += b.frame[i].b * static_cast<std::uint32_t>(i % 8U);
    TEST_ASSERT_TRUE(a.frame[i].b <= 127U);
    TEST_ASSERT_TRUE(b.frame[i].b <= 127U);
  }
  TEST_ASSERT_TRUE(centroid_b > centroid_a);
}

void test_new_material_palette_is_visible_and_ordinary() {
  WorldRenderer renderer;
  std::array<espsand::io::Rgb, espsand::sim::kMaterialCount> colours{};
  for (std::size_t i = 12; i < espsand::sim::kMaterialCount; ++i) {
    const auto cell = matter(static_cast<MaterialId>(i));
    colours[i] = renderer.inspect_cell(cell);
    TEST_ASSERT_TRUE(colours[i].r + colours[i].g + colours[i].b > 40);
    TEST_ASSERT_TRUE(colours[i].r <= 127U);
    TEST_ASSERT_TRUE(colours[i].g <= 127U);
    TEST_ASSERT_TRUE(colours[i].b <= 127U);
    for (std::size_t j = 12; j < i; ++j) {
      TEST_ASSERT_TRUE(colours[i].r != colours[j].r || colours[i].g != colours[j].g ||
                       colours[i].b != colours[j].b);
    }
  }
}

void test_only_real_biofilm_activity_changes_its_palette() {
  WorldRenderer renderer;
  Cell resting = matter(MaterialId::kBiofilm);
  Cell active = resting;
  active.aux = 240U;
  const auto a = renderer.inspect_cell(resting);
  const auto b = renderer.inspect_cell(active);
  TEST_ASSERT_TRUE(b.g > a.g);
  TEST_ASSERT_TRUE(b.b > a.b);
  TEST_ASSERT_TRUE(b.r <= 127U && b.g <= 127U && b.b <= 127U);
}

void test_dormant_biomass_is_dim_and_legacy_moss_flags_are_unchanged() {
  WorldRenderer renderer;
  constexpr std::array<MaterialId, 5> biology{{MaterialId::kMoss, MaterialId::kRoot,
                                               MaterialId::kMycelium, MaterialId::kAlgae,
                                               MaterialId::kBiofilm}};
  for (const auto material : biology) {
    Cell active = matter(material);
    active.aux = 80U;
    Cell dormant = active;
    dormant.flags = espsand::sim::kEcologyDormantFlag;
    const auto awake_colour = renderer.inspect_cell(active);
    const auto asleep_colour = renderer.inspect_cell(dormant);
    TEST_ASSERT_TRUE(asleep_colour.r + asleep_colour.g + asleep_colour.b <
                     awake_colour.r + awake_colour.g + awake_colour.b);
    TEST_ASSERT_TRUE(asleep_colour.r <= 127U && asleep_colour.g <= 127U && asleep_colour.b <= 127U);
  }
  Cell moss = matter(MaterialId::kMoss);
  const auto unflagged = renderer.inspect_cell(moss);
  moss.flags = 1U;
  const auto legacy = renderer.inspect_cell(moss);
  TEST_ASSERT_EQUAL_MEMORY(&unflagged, &legacy, sizeof(unflagged));
}

void test_projection_and_all_overlays_are_limited_together() {
  World world;
  for (std::size_t i = 0; i < espsand::sim::kWorldCapacity; ++i) {
    world.set_cell(static_cast<int>(i % 16U), static_cast<int>(i / 16U),
                   matter(MaterialId::kFire, 1400));
  }
  OverlayFrame overlays{};
  for (std::size_t i = 0; i < overlays.markers.size(); ++i) {
    auto& marker = overlays.markers[i];
    marker.active = true;
    marker.x_q8 = static_cast<std::uint16_t>(i * 512U);
    marker.y_q8 = static_cast<std::uint16_t>(i * 512U);
    marker.colour = {255U, 255U, 255U};
  }
  overlays.reactions_applied = 8;
  ScenePresentation presenter;
  const auto result = presenter.render(world, 0U, {}, overlays);
  TEST_ASSERT_TRUE(result.output.load_limited);
  TEST_ASSERT_TRUE(result.output.emitted_frame_load <= 4096U);
  TEST_ASSERT_TRUE(sum(result.limited_frame) <= 4096U);
  TEST_ASSERT_EQUAL_UINT32(result.output.emitted_frame_load, sum(result.limited_frame));
}

} // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_presentation_is_repeatable_and_cannot_mutate_model);
  RUN_TEST(test_legacy_presentation_reproduces_accepted_blend_path);
  RUN_TEST(test_motion_mode_preserves_arrival_and_material_identity);
  RUN_TEST(test_afterglow_has_finite_support_and_no_hdr_ghosts);
  RUN_TEST(test_transient_overlays_never_enter_persistence_history);
  RUN_TEST(test_marker_subpixel_motion_redistributes_light_continuously);
  RUN_TEST(test_legacy_mite_marker_is_crisp_and_out_of_bounds_marker_is_ignored);
  RUN_TEST(test_reset_and_seek_remove_unrelated_history);
  RUN_TEST(test_optional_subpixel_projection_exposes_half_led_motion);
  RUN_TEST(test_new_material_palette_is_visible_and_ordinary);
  RUN_TEST(test_only_real_biofilm_activity_changes_its_palette);
  RUN_TEST(test_dormant_biomass_is_dim_and_legacy_moss_flags_are_unchanged);
  RUN_TEST(test_projection_and_all_overlays_are_limited_together);
  return UNITY_END();
}
