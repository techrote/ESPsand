// Host-only causal/performance/capture probe using the shared material modules.
// This module fixture deliberately uses event/reaction budgets8 and default
// exposure256, not the integrated Model/ProductView budgets12/exposure300.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include <espsand/render/scene_presentation.hpp>
#include <espsand/sim/dynamics.hpp>
#include <espsand/sim/material_scenes.hpp>

namespace {
using namespace espsand::sim;
using Clock = std::chrono::steady_clock;
constexpr const char* kNames[] = {"hydrothermal",   "density_tumbler", "vapour_chamber",
                                  "crystal_geode",  "tidal_sand",      "thaw_spring",
                                  "cohesive_drops", "ember_vein"};

InputFrame input_for(std::uint64_t tick, bool handling) {
  InputFrame input{};
  input.gravity = {0.0F, 1.0F};
  input.gravity_magnitude = 1.0F;
  input.gravity_confidence = 1.0F;
  if (handling) {
    const auto phase = tick % 900U;
    if (phase >= 180U && phase < 360U) {
      input.gravity = {-0.9F, 0.3F};
    } else if (phase >= 360U && phase < 540U) {
      input.gravity = {0.9F, 0.3F};
    }
    input.shake_energy = phase >= 540U && phase < 548U ? 0.9F : 0.0F;
    input.tap_impulse = phase == 570U ? 1.0F : 0.0F;
    input.slider_active = phase >= 600U && phase < 720U;
    input.slider_strength = input.slider_active ? 1.0F : 0.0F;
    input.slider_position = 0.7F;
    input.cap_combo_event = phase == 780U;
  }
  return input;
}

void capture(std::ofstream& output, const World& world, std::uint64_t tick,
             const espsand::render::PresentationResult& result) {
  output << "{\"tick\":" << tick << ",\"load\":" << result.output.emitted_frame_load
         << ",\"brightness\":" << static_cast<unsigned>(result.output.applied_brightness)
         << ",\"rgb\":[";
  bool comma = false;
  for (const auto& pixel : result.limited_frame) {
    if (comma) {
      output << ',';
    }
    comma = true;
    output << '[' << static_cast<unsigned>(pixel.r) << ',' << static_cast<unsigned>(pixel.g) << ','
           << static_cast<unsigned>(pixel.b) << ']';
  }
  output << "],\"materials\":[";
  comma = false;
  for (const Cell& cell : world.cells()) {
    if (comma) {
      output << ',';
    }
    comma = true;
    output << static_cast<unsigned>(cell.material);
  }
  output << "]}\n";
}

double percentile(std::vector<double>& values, double fraction) {
  std::sort(values.begin(), values.end());
  return values[static_cast<std::size_t>(fraction * static_cast<double>(values.size() - 1U))];
}

std::uint64_t world_hash(const World& world) {
  std::uint64_t hash = 14695981039346656037ULL;
  const auto add = [&hash](std::uint8_t byte) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  };
  for (const auto& cell : world.cells()) {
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
} // namespace

int main(int argc, char** argv) {
  const std::uint64_t ticks = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 3600U;
  const std::string directory = argc > 2 ? argv[2] : ".";
  const bool handling = argc > 3 && std::string(argv[3]) == "handling";
  if (ticks == 0U || ticks > 2160000U) {
    std::cerr << "tick count must be in 1..2160000\n";
    return 2;
  }
  std::ofstream metrics(directory + "/metrics.csv");
  if (!metrics) {
    std::cerr << "create output directory before running\n";
    return 2;
  }
  std::ofstream configuration(directory + "/fixture-config.json");
  configuration << "{\"fixture\":\"direct material modules, not integrated ProductView\","
                   "\"model_hz\":60,\"seed\":7,\"event_limit\":8,\"reaction_limit\":8,"
                   "\"exposure_q8\":256,\"persistence_q8\":56,\"brightness\":255,"
                   "\"projection\":\"coverage\",\"presentation\":\"motion\","
                   "\"load_limit\":4096,\"cell_bytes\":"
                << sizeof(Cell) << ",\"world_bytes\":" << sizeof(World)
                << ",\"scene_state_bytes\":" << sizeof(MaterialSceneState)
                << ",\"advanced_schema\":" << kAdvancedDynamicsSchemaVersion
                << ",\"material_scene_schema\":" << kMaterialSceneSchemaVersion
                << ",\"ticks\":" << ticks << ",\"handling\":" << (handling ? "true" : "false")
                << "}\n";
  configuration.flush();
  if (!configuration) {
    std::cerr << "cannot persist fixture configuration\n";
    return 3;
  }
  metrics << "scene,ticks,step_p50_us,step_p99_us,step_max_us,render_p50_us,render_p99_us,"
             "render_max_us,occupied_min,occupied_max,largest_material,phase_changes,"
             "crystals_grown,crystals_dissolved,gas_escaped,inertia_moves,cohesive_holds,"
             "granular_slips,stir_moves,touch_actions,injected_mass,drained_mass,max_load,"
             "reactions,attached_flame_ticks,fire_ticks,peak_fire_cells,late_window_ticks,"
             "late_transport_moves,late_phase_changes,late_injections,late_changed_frames,"
             "final_world_hash\n";
  for (unsigned kind = 0; kind < 8U; ++kind) {
    World world;
    Pcg32 prng(7U);
    MaterialScene scene;
    scene.initialize(world, prng, static_cast<MaterialSceneKind>(kind));
    DynamicsEngine engine;
    WorkBudget events(8);
    WorkBudget reactions(8);
    espsand::render::ScenePresentation presentation;
    std::vector<double> step_times;
    std::vector<double> render_times;
    step_times.reserve(static_cast<std::size_t>(ticks));
    render_times.reserve(static_cast<std::size_t>(ticks));
    std::ofstream frames(directory + "/" + kNames[kind] + ".jsonl");
    if (!frames) {
      std::cerr << "cannot open capture stream for " << kNames[kind] << '\n';
      return 3;
    }
    capture(frames, world, 0U, presentation.render(world, 0U));
    std::uint16_t occupied_min = 256U;
    std::uint16_t occupied_max = 0U;
    std::uint16_t population_max = 0U;
    std::uint32_t max_load = 0U;
    std::uint64_t phases = 0U, grown = 0U, dissolved = 0U, escaped = 0U, inertia = 0U,
                  cohesion = 0U, granular = 0U, stirred = 0U, touched = 0U, injected = 0U,
                  drained = 0U, reaction_count = 0U, attached = 0U, fire_ticks = 0U,
                  late_moves = 0U, late_phases = 0U, late_injections = 0U, late_changed = 0U;
    std::uint16_t peak_fire = 0U;
    espsand::io::Frame8x8 previous_frame{};
    const std::uint64_t late_window = std::min<std::uint64_t>(ticks, 3600U);
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
      const InputFrame input = input_for(tick, handling);
      const auto start = Clock::now();
      events.reset(8U);
      reactions.reset(8U);
      auto scene_stats = scene.before_dynamics({world, prng, input, tick, events});
      const auto stats = engine.step(world, input, tick, events, reactions, {true, 15U});
      scene.after_dynamics({world, prng, input, tick, events}, scene_stats);
      const auto model_end = Clock::now();
      espsand::render::OverlayFrame overlay{};
      overlay.reactions_applied = stats.reactions_applied;
      const auto result = presentation.render(world, tick + 1U, {}, overlay);
      const auto render_end = Clock::now();
      step_times.push_back(std::chrono::duration<double, std::micro>(model_end - start).count());
      render_times.push_back(
          std::chrono::duration<double, std::micro>(render_end - model_end).count());
      if (!scene.invariants_hold(world) || result.output.emitted_frame_load > 4096U ||
          events.stats().used > 8U || reactions.stats().used > 8U) {
        std::cerr << kNames[kind] << " invariant failure at tick " << tick << '\n';
        return 1;
      }
      const auto totals = world.totals();
      occupied_min = std::min(occupied_min, totals.occupied_cells);
      occupied_max = std::max(occupied_max, totals.occupied_cells);
      for (std::size_t material = 1; material < kMaterialCount; ++material) {
        population_max = std::max(population_max, totals.cell_count[material]);
      }
      max_load = std::max(max_load, result.output.emitted_frame_load);
      const auto fire_cells = totals.cell_count[material_index(MaterialId::kFire)];
      peak_fire = std::max(peak_fire, fire_cells);
      fire_ticks += fire_cells != 0U ? 1U : 0U;
      phases += stats.phase_changes;
      grown += stats.crystals_grown;
      dissolved += stats.crystals_dissolved;
      escaped += stats.gas_cells_escaped;
      inertia += stats.inertia_moves;
      cohesion += stats.cohesive_holds;
      granular += stats.granular_slips;
      stirred += stats.disturbance_moves;
      touched += scene_stats.touch_actions;
      injected += scene_stats.injected_mass;
      drained += scene_stats.drained_mass;
      reaction_count += stats.reactions_applied;
      attached += stats.attached_flame_ticks;
      bool changed = false;
      for (std::size_t i = 0; i < previous_frame.size(); ++i) {
        const auto& before = previous_frame[i];
        const auto& now = result.limited_frame[i];
        changed = changed || before.r != now.r || before.g != now.g || before.b != now.b;
      }
      previous_frame = result.limited_frame;
      if (tick >= ticks - late_window) {
        late_moves += stats.transport_moves;
        late_phases += stats.phase_changes;
        late_injections += scene_stats.injections;
        late_changed += changed ? 1U : 0U;
      }
      const auto completed = tick + 1U;
      if ((completed <= 900U && completed % 3U == 0U) || completed == 3600U || completed == ticks) {
        capture(frames, world, completed, result);
      }
    }
    const double step_p50 = percentile(step_times, 0.5);
    const double step_p99 = percentile(step_times, 0.99);
    const double render_p50 = percentile(render_times, 0.5);
    const double render_p99 = percentile(render_times, 0.99);
    metrics << std::fixed << std::setprecision(3) << kNames[kind] << ',' << ticks << ',' << step_p50
            << ',' << step_p99 << ',' << step_times.back() << ',' << render_p50 << ',' << render_p99
            << ',' << render_times.back() << ',' << occupied_min << ',' << occupied_max << ','
            << population_max << ',' << phases << ',' << grown << ',' << dissolved << ',' << escaped
            << ',' << inertia << ',' << cohesion << ',' << granular << ',' << stirred << ','
            << touched << ',' << injected << ',' << drained << ',' << max_load << ','
            << reaction_count << ',' << attached << ',' << fire_ticks << ',' << peak_fire << ','
            << late_window << ',' << late_moves << ',' << late_phases << ',' << late_injections
            << ',' << late_changed << ',' << world_hash(world) << '\n';
    frames.flush();
    metrics.flush();
    if (!frames || !metrics) {
      std::cerr << "cannot persist capture/metrics for " << kNames[kind] << '\n';
      return 3;
    }
    std::cout << kNames[kind] << " step p50/p99 " << step_p50 << '/' << step_p99
              << " us; phase=" << phases << " crystal=" << grown << '/' << dissolved
              << " occupied=" << occupied_min << ".." << occupied_max << "\n";
  }
  return 0;
}
