#include "scene_runtime.hpp"

#include <algorithm>
#include <cstdio>

#include <espsand/render/scene_effects.hpp>
#include <espsand/sim/materials.hpp>

#include "board/board_profile.hpp"

namespace espsand::app {
namespace {

constexpr std::uint64_t kDefaultSceneSeed = 0xE5007007ULL;
std::uint32_t material_mass(const sim::MaterialTotals& totals, sim::MaterialId material) noexcept {
  return totals.mass[sim::material_index(material)];
}

float rate_hz(std::uint32_t count, std::uint64_t window_us) noexcept {
  if (window_us == 0U) {
    return 0.0F;
  }
  return static_cast<float>(count) * 1000000.0F / static_cast<float>(window_us);
}

} // namespace

void SceneRuntime::begin() {
  diagnostics_.begin();
  matrix_.begin();
  button_.begin();
  const bool touch_ok = touch_.begin();
  const bool imu_ok = imu_.begin();
  motion_.reset();
  configure_scene(sim::SceneId::kLavaWater, kDefaultSceneSeed);

  const std::uint64_t now_us = clock_.now_us();
  imu_deadline_.reset(now_us);
  sim_deadline_.reset(now_us);
  render_deadline_.reset(now_us);
  telemetry_deadline_.reset(now_us, false);
  telemetry_window_start_us_ = now_us;

  const auto imu_status = imu_.status();
  const auto touch_status = touch_.status();
  const auto settings = render::product_presentation(model_.scene());
  char line[320];
  std::snprintf(
      line, sizeof(line),
      "espsand.scene start scene=%s seed=%llu scene_count=%u sim_target_hz=60 "
      "brightness_request=%u ordinary_center=%u ordinary_max=%u imu_init=%u imu_addr=0x%02X "
      "touch_hw=%u slider=%u combo=%u",
      sim::scene_name(model_.scene()), static_cast<unsigned long long>(model_.seed()),
      static_cast<unsigned>(sim::kProductSceneOrder.size()), settings.brightness,
      render::kOrdinaryDisplayCenter, render::kOrdinaryDisplayCeiling, imu_ok ? 1U : 0U,
      imu_status.address, touch_ok ? 1U : 0U,
      touch_status.hardware_available && board::kTouchSliderConfigured ? 1U : 0U,
      touch_status.hardware_available && board::kTouchComboConfigured ? 1U : 0U);
  diagnostics_.write_line(line);
}

void SceneRuntime::tick() {
  const std::uint64_t loop_start_us = clock_.now_us();
  const std::uint64_t now_us = loop_start_us;

  const io::ButtonEvent event = button_.poll(now_us);
  if (event != io::ButtonEvent::kNone) {
    handle_button(event);
  }

  if (imu_deadline_.poll(now_us).due) {
    io::ImuSample sample;
    if (imu_.poll(sample)) {
      latest_imu_ = sample;
      motion_.update(sample, board::kProvisionalMatrixTransform);
      input_delivery_.submit_motion(motion_.snapshot(), sample.timestamp_us);
      ++imu_samples_window_;
    } else {
      sample.valid = false;
      sample.timestamp_us = now_us;
      motion_.update(sample, board::kProvisionalMatrixTransform);
      // A failed sample must not refresh the accumulator's last-valid timestamp.
    }
  }

  io::TouchFrame touch_frame;
  if (touch_.poll(now_us, touch_frame)) {
    latest_touch_ = touch_frame;
    input_delivery_.submit_touch(touch_frame);
  }

  const auto simulation_due = sim_deadline_.poll(now_us);
  if (simulation_due.due) {
    skipped_sim_ticks_ += simulation_due.skipped;
    // Sensor adapters timestamp after acquisition. Consume against the later clock so a
    // successful I2C read cannot look future-dated relative to the loop-start deadline time.
    run_simulation_tick(clock_.now_us());
  }

  if (render_deadline_.poll(now_us).due) {
    render_scene();
  }

  if (telemetry_deadline_.poll(now_us).due) {
    emit_telemetry(now_us);
  }

  const std::uint64_t loop_elapsed_us = clock_.now_us() - loop_start_us;
  max_loop_us_ = std::max(max_loop_us_, loop_elapsed_us);
}

void SceneRuntime::configure_scene(sim::SceneId scene, std::uint64_t seed) {
  sim::ModelConfig config{};
  config.seed = seed;
  config.scene = scene;
  config.event_budget = 12;
  config.reaction_budget = 12;
  model_.init(config);
  latest_render_stats_ = {};
  presentation_.reset();
  input_delivery_.reset();
}

void SceneRuntime::run_simulation_tick(std::uint64_t now_us) {
  latest_input_ = input_delivery_.consume(now_us);
  const std::uint64_t start_us = clock_.now_us();
  model_.step(latest_input_);
  const std::uint64_t elapsed_us = clock_.now_us() - start_us;
  max_sim_tick_us_ = std::max(max_sim_tick_us_, elapsed_us);
  ++sim_ticks_window_;
  clear_one_shot_inputs();
  static_cast<void>(now_us);
}

void SceneRuntime::render_scene() {
  const auto config = render::product_presentation(model_.scene());
  const auto result =
      presentation_.render(model_.world(), model_.tick(), config, render::product_overlays(model_));
  latest_render_stats_ = result.render_stats;
  // Submit unscaled codes. MatrixOutput remains the sole physical limiter/driver gateway.
  matrix_.present(result.frame, config.brightness);
  ++rendered_frames_window_;
}

void SceneRuntime::handle_button(io::ButtonEvent event) {
  char line[192];
  if (event == io::ButtonEvent::kShortPress) {
    model_.reset();
    presentation_.reset();
    input_delivery_.reset();
    const char* name = sim::scene_name(model_.scene());
    const auto seed = static_cast<unsigned long long>(model_.seed());
    std::snprintf(line, sizeof(line), "input.button event=short action=reset scene=%s seed=%llu",
                  name, seed);
    diagnostics_.write_line(line);
  } else if (event == io::ButtonEvent::kLongPress) {
    const sim::SceneId previous = model_.scene();
    const sim::SceneId next = sim::next_product_scene(previous);
    const std::uint64_t next_seed = model_.seed() + 1U;
    configure_scene(next, next_seed);
    std::snprintf(line, sizeof(line),
                  "input.button event=long action=next_scene from=%s to=%s seed=%llu",
                  sim::scene_name(previous), sim::scene_name(next),
                  static_cast<unsigned long long>(next_seed));
    diagnostics_.write_line(line);
  }

  latest_touch_ = {};
  motion_.consume_transients();
  const std::uint64_t now_us = clock_.now_us();
  sim_deadline_.reset(now_us);
  render_deadline_.reset(now_us);
}

void SceneRuntime::emit_telemetry(std::uint64_t now_us) {
  const std::uint64_t window_us = now_us - telemetry_window_start_us_;
  const float imu_rate_hz = rate_hz(imu_samples_window_, window_us);
  const float sim_rate_hz = rate_hz(sim_ticks_window_, window_us);
  const float render_rate_hz = rate_hz(rendered_frames_window_, window_us);

  const sim::MaterialTotals totals = model_.world().totals();
  const sim::TickWorkStats work = model_.tick_work_stats();
  const sim::DynamicsStats dynamics = model_.dynamics_stats();
  const render::OutputDecision output = matrix_.last_output_decision();

  char line[512];
  std::snprintf(
      line, sizeof(line),
      "runtime scene=%s seed=%llu tick=%llu hash=%016llX imu_hz=%.1f sim_hz=%.1f "
      "render_hz=%.1f max_sim_us=%llu max_loop_us=%llu g=(%+.2f,%+.2f) shake=%.2f tap=%.2f "
      "skipped=%llu imu_stale=%u touch_stale=%u emitted_load=%lu",
      sim::scene_name(model_.scene()), static_cast<unsigned long long>(model_.seed()),
      static_cast<unsigned long long>(model_.tick()),
      static_cast<unsigned long long>(model_.state_hash()), static_cast<double>(imu_rate_hz),
      static_cast<double>(sim_rate_hz), static_cast<double>(render_rate_hz),
      static_cast<unsigned long long>(max_sim_tick_us_),
      static_cast<unsigned long long>(max_loop_us_), static_cast<double>(latest_input_.gravity.x),
      static_cast<double>(latest_input_.gravity.y), static_cast<double>(latest_input_.shake_energy),
      static_cast<double>(latest_input_.tap_impulse),
      static_cast<unsigned long long>(skipped_sim_ticks_),
      input_delivery_.stats().motion_stale ? 1U : 0U, input_delivery_.stats().touch_stale ? 1U : 0U,
      static_cast<unsigned long>(output.emitted_frame_load));
  diagnostics_.write_line(line);
  emit_scene_telemetry(totals, work, dynamics, output);

  telemetry_window_start_us_ = now_us;
  imu_samples_window_ = 0;
  sim_ticks_window_ = 0;
  rendered_frames_window_ = 0;
  max_loop_us_ = 0;
  max_sim_tick_us_ = 0;
  skipped_sim_ticks_ = 0;
}

void SceneRuntime::emit_scene_telemetry(const sim::MaterialTotals& totals,
                                        const sim::TickWorkStats& work,
                                        const sim::DynamicsStats& dynamics,
                                        const render::OutputDecision& output) {
  char line[512];
  // clang-format off
  // Keep each compact telemetry schema aligned with its argument order for field-level review.
  switch (model_.scene()) {
  case sim::SceneId::kLavaWater: {
    const sim::LavaWaterSceneStats scene = model_.lava_water_stats();
    std::snprintf(
        line, sizeof(line),
        "scene.lava_water water=%lu lava=%lu crust=%lu steam=%lu react=%u move=%u "
        "fracture=%u inject_lava=%u inject_water=%u touch_water=%u burst=%u "
        "event=%u/%u/%u reaction=%u/%u/%u render_minor=%u render_hdr=%u "
        "led=%u/%u load=%lu limited=%u",
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kWater)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kLava)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kCrust)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kSteam)),
        dynamics.reactions_applied, dynamics.transport_moves, scene.crust_fractures,
        scene.autonomous_lava_injections, scene.autonomous_water_injections,
        scene.touch_water_injections, scene.burst_pairs, work.events.used, work.events.limit,
        work.events.dropped, work.reactions.used, work.reactions.limit, work.reactions.dropped,
        latest_render_stats_.minority_preserved_pixels, latest_render_stats_.pseudo_hdr_pixels,
        output.requested_brightness, output.applied_brightness,
        static_cast<unsigned long>(output.estimated_frame_load),
        output.ceiling_limited || output.load_limited ? 1U : 0U);
    break;
  }
  case sim::SceneId::kSodiumWater: {
    const sim::SodiumWaterSceneStats scene = model_.sodium_water_stats();
    std::snprintf(
        line, sizeof(line),
        "scene.sodium_water water=%lu sodium=%lu fire=%lu steam=%lu react=%u impulse=%u "
        "move=%u inject_sodium=%u inject_water=%u touch_water=%u burst=%u "
        "event=%u/%u/%u reaction=%u/%u/%u render_hdr=%u led=%u/%u load=%lu limited=%u",
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kWater)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kSodiumLike)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kFire)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kSteam)),
        dynamics.reactions_applied, dynamics.reaction_impulses, dynamics.transport_moves,
        scene.autonomous_sodium_injections, scene.autonomous_water_injections,
        scene.touch_water_injections, scene.burst_pairs, work.events.used, work.events.limit,
        work.events.dropped, work.reactions.used, work.reactions.limit, work.reactions.dropped,
        latest_render_stats_.pseudo_hdr_pixels, output.requested_brightness,
        output.applied_brightness, static_cast<unsigned long>(output.estimated_frame_load),
        output.ceiling_limited || output.load_limited ? 1U : 0U);
    break;
  }
  case sim::SceneId::kOilFire: {
    const sim::OilFireSceneStats scene = model_.oil_fire_stats();
    std::snprintf(
        line, sizeof(line),
        "scene.oil_fire water=%lu oil=%lu fire=%lu smoke=%lu react=%u expired=%u move=%u "
        "inject_oil=%u auto_ignite=%u touch_ignite=%u combo_ignite=%u "
        "event=%u/%u/%u reaction=%u/%u/%u render_hdr=%u led=%u/%u load=%lu limited=%u",
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kWater)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kOil)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kFire)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kSmoke)),
        dynamics.reactions_applied, dynamics.fire_cells_expired, dynamics.transport_moves,
        scene.autonomous_oil_injections, scene.autonomous_ignitions, scene.touch_ignitions,
        scene.combo_ignitions, work.events.used, work.events.limit, work.events.dropped,
        work.reactions.used, work.reactions.limit, work.reactions.dropped,
        latest_render_stats_.pseudo_hdr_pixels, output.requested_brightness,
        output.applied_brightness, static_cast<unsigned long>(output.estimated_frame_load),
        output.ceiling_limited || output.load_limited ? 1U : 0U);
    break;
  }
  case sim::SceneId::kMossGarden: {
    const sim::MossGardenSceneStats scene = model_.moss_garden_stats();
    const sim::MossGardenStateSnapshot state = model_.moss_garden_state();
    std::snprintf(
        line, sizeof(line),
        "scene.moss_garden water=%lu moss=%lu mites=%u growth_energy=%u grow=%u reinforce=%u "
        "mite_move=%u feed=%u starved=%u rain=%u spawn_seed=%u scatter=%u "
        "event=%u/%u/%u render_hdr=%u led=%u/%u load=%lu limited=%u",
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kWater)),
        static_cast<unsigned long>(material_mass(totals, sim::MaterialId::kMoss)),
        state.mite_count, state.growth_energy, scene.growth_cells, scene.reinforced_cells,
        scene.mite_moves, scene.feeds, scene.starved, scene.rain_pulses, scene.seed_pulses,
        scene.scatter_events, work.events.used, work.events.limit, work.events.dropped,
        latest_render_stats_.pseudo_hdr_pixels, output.requested_brightness,
        output.applied_brightness, static_cast<unsigned long>(output.estimated_frame_load),
        output.ceiling_limited || output.load_limited ? 1U : 0U);
    break;
  }
  case sim::SceneId::kDeterminismFixture:
  case sim::SceneId::kDynamicsFixture:
    std::snprintf(line, sizeof(line), "scene.%s unexpected_product_runtime=1",
                  sim::scene_name(model_.scene()));
    break;
  default:
    if (sim::is_ecology_scene(model_.scene())) {
      const auto& state = model_.ecology_state();
      const auto stats = model_.ecology_stats();
      std::snprintf(line, sizeof(line),
                    "scene.%s population=%u agents=%u carbon=%u minerals=%u grow=%u fed=%u "
                    "deaths=%u births=%u dormant=%u awaken=%u move=%u exchange=%u pulses=%u "
                    "consumed=%u uptake=%u damage=%u events=%u/%u load=%lu",
                    sim::scene_name(model_.scene()), totals.occupied_cells, state.active_organisms,
                    state.carbon_reserve, state.mineral_reserve, stats.grown, stats.fed,
                    stats.deaths, stats.births, stats.dormant, stats.awakened, stats.moved,
                    stats.exchanged, stats.pulses, stats.consumed, stats.resource_uptake,
                    stats.damage, work.events.used,
                    work.events.limit, static_cast<unsigned long>(output.emitted_frame_load));
    } else {
      const auto stats = model_.material_scene_stats();
      const auto state = model_.material_scene_state();
      std::snprintf(line, sizeof(line),
                    "scene.%s population=%u reserve=%u thermal=%u inject=%u in_mass=%u out_mass=%u "
                    "heat=%u touch=%u phases=%u crystals=%u dissolve=%u gas_escape=%u "
                    "events=%u/%u reactions=%u/%u load=%lu",
                    sim::scene_name(model_.scene()), totals.occupied_cells, state.source_reserve,
                    state.thermal_charge, stats.injections, stats.injected_mass, stats.drained_mass,
                    stats.thermal_drives, stats.touch_actions, dynamics.phase_changes,
                    dynamics.crystals_grown, dynamics.crystals_dissolved, dynamics.gas_cells_escaped,
                    work.events.used, work.events.limit, work.reactions.used, work.reactions.limit,
                    static_cast<unsigned long>(output.emitted_frame_load));
    }
    break;
  }
  // clang-format on
  diagnostics_.write_line(line);
}

void SceneRuntime::clear_one_shot_inputs() noexcept {
  latest_touch_.event_a = false;
  latest_touch_.event_b = false;
  latest_touch_.event_combo = false;
  latest_touch_.noise_event = false;
  latest_touch_.noise_impulse = 0.0F;
  motion_.consume_transients();
}

} // namespace espsand::app
