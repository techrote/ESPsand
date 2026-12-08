// Integrated native endurance witness. It uses the product Model and presentation
// unchanged, including shipping budgets, overlays and the exact output limiter.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <espsand/render/product_view.hpp>
#include <espsand/sim/scene_limits.hpp>

namespace {
using namespace espsand;
using Clock = std::chrono::steady_clock;
constexpr std::uint64_t kProductSeed = 0xE5007007ULL;
constexpr std::uint16_t kBudget = 12;
constexpr std::uint64_t kReplayInterval = 256;

enum class Trace { kRest, kHandling, kBursts };

const char* trace_name(Trace trace) {
  switch (trace) {
  case Trace::kRest:
    return "rest";
  case Trace::kHandling:
    return "handling";
  case Trace::kBursts:
    return "bursts";
  }
  return "invalid";
}

sim::InputFrame trace_input(Trace trace, std::uint64_t tick) {
  sim::InputFrame input{};
  input.gravity = {0.0F, 1.0F};
  input.gravity_magnitude = 1.0F;
  input.gravity_confidence = 1.0F;
  if (trace == Trace::kRest) {
    return input;
  }
  constexpr std::array<sim::NormalizedVec2, 8> directions{{
      {0.0F, 1.0F},
      {0.6F, 0.8F},
      {1.0F, 0.0F},
      {0.8F, -0.6F},
      {0.0F, -1.0F},
      {-0.6F, -0.8F},
      {-1.0F, 0.0F},
      {-0.8F, 0.6F},
  }};
  if (trace == Trace::kHandling) {
    input.gravity = directions[(tick / 180U) % directions.size()];
    input.motion_energy = 0.08F;
    input.shake_energy = tick % 600U < 8U ? 0.85F : 0.0F;
    input.tap_impulse = tick % 240U == 120U ? 0.9F : 0.0F;
    input.spin_rate = tick % 180U < 15U ? (tick / 180U % 2U == 0U ? 0.25F : -0.25F) : 0.0F;
    input.slider_active = tick % 720U >= 480U && tick % 720U < 504U;
    input.slider_position = 0.1F + 0.4F * static_cast<float>((tick / 720U) % 3U);
    input.slider_strength = input.slider_active ? 0.9F : 0.0F;
    input.cap_combo_event = tick % 1800U == 900U;
    input.cap_combo = input.cap_combo_event ? 1.0F : 0.0F;
    return input;
  }
  input.gravity = directions[tick % directions.size()];
  if (tick % 240U < 120U) {
    input.shake_energy = 1.0F;
    input.motion_energy = 1.0F;
    input.tap_impulse = 1.0F;
    input.spin_rate = tick % 2U == 0U ? 1.0F : -1.0F;
    input.slider_active = true;
    input.slider_position = tick % 2U == 0U ? 0.0F : 1.0F;
    input.slider_strength = 1.0F;
    input.cap_combo = 1.0F;
    input.cap_combo_event = true;
    input.noise_impulse = 1.0F;
    input.noise_event = true;
  }
  if (tick % 31U == 0U) {
    input.gravity = {};
    input.gravity_confidence = 0.0F;
    input.gravity_magnitude = 0.0F;
  }
  if (tick % 997U == 996U) {
    input.gravity.x = std::numeric_limits<float>::quiet_NaN();
    input.shake_energy = std::numeric_limits<float>::infinity();
    input.slider_position = -std::numeric_limits<float>::infinity();
  }
  return input;
}

struct Timings {
  std::vector<std::uint64_t> nanoseconds;
  std::uint64_t sum = 0;
  explicit Timings(std::size_t count) {
    nanoseconds.reserve(count);
  }
  void add(Clock::time_point start, Clock::time_point end) {
    const auto ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count());
    nanoseconds.push_back(ns);
    sum += ns;
  }
  void sort() {
    std::sort(nanoseconds.begin(), nanoseconds.end());
  }
  double quantile(unsigned numerator, unsigned denominator = 100U) const {
    if (nanoseconds.empty()) {
      return 0.0;
    }
    const auto index = (nanoseconds.size() - 1U) * numerator / denominator;
    return static_cast<double>(nanoseconds[index]) / 1000.0;
  }
  double mean() const {
    return nanoseconds.empty() ? 0.0 : static_cast<double>(sum) / nanoseconds.size() / 1000.0;
  }
};

struct Activity {
  std::uint64_t world_changes = 0;
  std::uint64_t frame_changes = 0;
  std::uint64_t visible_frames = 0;
  std::uint64_t code_delta = 0;
  std::uint64_t load_sum = 0;
  std::uint64_t transport = 0;
  std::uint64_t swaps = 0;
  std::uint64_t reactions = 0;
  std::uint64_t phases = 0;
  std::uint64_t granular = 0;
  std::uint64_t crystal_growth = 0;
  std::uint64_t crystal_dissolution = 0;
  std::uint64_t gas_escape = 0;
  std::uint64_t growth = 0;
  std::uint64_t feeds = 0;
  std::uint64_t predations = 0;
  std::uint64_t births = 0;
  std::uint64_t deaths = 0;
  std::uint64_t dormant = 0;
  std::uint64_t awakened = 0;
  std::uint64_t uptake = 0;
  std::uint64_t exchanged = 0;
  std::uint64_t pulses = 0;
  std::uint64_t injections = 0;
  std::uint64_t ignitions = 0;
  std::uint64_t damage = 0;

  void add(const sim::Model& model) {
    const auto dynamics = model.dynamics_stats();
    transport += dynamics.transport_moves;
    swaps += dynamics.density_swaps;
    reactions += dynamics.reactions_applied;
    phases += dynamics.phase_changes;
    granular += dynamics.granular_slips;
    crystal_growth += dynamics.crystals_grown;
    crystal_dissolution += dynamics.crystals_dissolved;
    gas_escape += dynamics.gas_cells_escaped;
    if (sim::is_ecology_scene(model.scene())) {
      const auto stats = model.ecology_stats();
      growth += stats.grown;
      feeds += stats.fed;
      predations += stats.consumed;
      births += stats.births;
      deaths += stats.deaths;
      dormant += stats.dormant;
      awakened += stats.awakened;
      uptake += stats.resource_uptake;
      exchanged += stats.exchanged;
      pulses += stats.pulses;
      injections += stats.rain;
      damage += stats.damage;
    } else if (sim::is_material_scene(model.scene())) {
      injections += model.material_scene_stats().injections;
    } else if (model.scene() == sim::SceneId::kLavaWater) {
      const auto stats = model.lava_water_stats();
      injections += stats.autonomous_lava_injections + stats.autonomous_water_injections +
                    stats.touch_water_injections + stats.burst_pairs * 2U;
    } else if (model.scene() == sim::SceneId::kSodiumWater) {
      const auto stats = model.sodium_water_stats();
      injections += stats.autonomous_sodium_injections + stats.autonomous_water_injections +
                    stats.touch_water_injections + stats.burst_pairs * 2U;
    } else if (model.scene() == sim::SceneId::kOilFire) {
      const auto stats = model.oil_fire_stats();
      injections += stats.autonomous_oil_injections;
      ignitions += stats.autonomous_ignitions + stats.touch_ignitions + stats.combo_ignitions;
    } else if (model.scene() == sim::SceneId::kMossGarden) {
      const auto stats = model.moss_garden_stats();
      growth += stats.growth_cells;
      feeds += stats.feeds;
      deaths += stats.starved;
      injections += stats.rain_pulses + stats.seed_pulses;
    }
  }
};

struct Result {
  sim::SceneId scene;
  Trace trace;
  std::uint64_t seed;
  std::uint64_t requested_ticks;
  std::uint64_t completed_ticks = 0;
  std::uint64_t late_start;
  std::uint64_t replay_checks = 0;
  std::uint64_t final_hash = 0;
  std::uint64_t events_dropped = 0;
  std::uint64_t reactions_dropped = 0;
  std::uint32_t maximum_load = 0;
  std::uint16_t maximum_material_population = 0;
  std::uint16_t maximum_occupied = 0;
  std::uint16_t maximum_events = 0;
  std::uint16_t maximum_reactions = 0;
  std::string failure;
  Activity late{};
  Timings step;
  Timings render;

  Result(sim::SceneId scene_id, Trace trace_kind, std::uint64_t seed_value, std::uint64_t ticks)
      : scene(scene_id), trace(trace_kind), seed(seed_value), requested_ticks(ticks),
        late_start(ticks * 3U / 4U), step(static_cast<std::size_t>(ticks)),
        render(static_cast<std::size_t>(ticks)) {}
};

std::string model_error(const sim::Model& model, Result& result) {
  if (!model.invariants_hold()) {
    return "model_invariant";
  }
  const auto totals = model.world().totals();
  result.maximum_occupied = std::max(result.maximum_occupied, totals.occupied_cells);
  for (std::size_t index = 1; index < sim::kMaterialCount; ++index) {
    result.maximum_material_population =
        std::max(result.maximum_material_population, totals.cell_count[index]);
    if (totals.cell_count[index] > sim::kProductMaterialCellLimit) {
      return std::string("material_cap:") + sim::kMaterialRegistry[index].name + "=" +
             std::to_string(totals.cell_count[index]);
    }
  }
  const auto work = model.tick_work_stats();
  result.maximum_events = std::max(result.maximum_events, work.events.used);
  result.maximum_reactions = std::max(result.maximum_reactions, work.reactions.used);
  if (work.events.limit != kBudget || work.reactions.limit != kBudget ||
      work.events.used > kBudget || work.reactions.used > kBudget) {
    return "work_budget";
  }
  return {};
}

std::string frame_error(const render::PresentationResult& frame, Result& result) {
  std::uint32_t sum = 0;
  std::uint32_t requested_sum = 0;
  for (std::size_t index = 0; index < io::kMatrixPixels; ++index) {
    const auto pixel = frame.limited_frame[index];
    const auto raw = frame.frame[index];
    sum += pixel.r + pixel.g + pixel.b;
    requested_sum += raw.r + raw.g + raw.b;
    const auto brightness = frame.output.applied_brightness;
    if (pixel.r != render::output_channel(raw.r, brightness) ||
        pixel.g != render::output_channel(raw.g, brightness) ||
        pixel.b != render::output_channel(raw.b, brightness)) {
      return "output_transform";
    }
  }
  result.maximum_load = std::max(result.maximum_load, sum);
  if (sum != frame.output.emitted_frame_load || requested_sum != frame.output.frame_channel_sum) {
    return "reported_output_load";
  }
  if (sum > render::kDefaultFrameLoadLimit ||
      frame.output.applied_brightness > frame.output.requested_brightness) {
    return "output_budget";
  }
  return {};
}

bool same_frame(const io::Frame8x8& first, const io::Frame8x8& second) {
  for (std::size_t index = 0; index < first.size(); ++index) {
    if (first[index].r != second[index].r || first[index].g != second[index].g ||
        first[index].b != second[index].b) {
      return false;
    }
  }
  return true;
}

std::uint64_t code_delta(const io::Frame8x8& first, const io::Frame8x8& second) {
  std::uint64_t sum = 0;
  for (std::size_t index = 0; index < first.size(); ++index) {
    sum += static_cast<unsigned>(std::abs(int(first[index].r) - int(second[index].r)));
    sum += static_cast<unsigned>(std::abs(int(first[index].g) - int(second[index].g)));
    sum += static_cast<unsigned>(std::abs(int(first[index].b) - int(second[index].b)));
  }
  return sum;
}

Result run_case(sim::SceneId scene, Trace trace, std::uint64_t seed, std::uint64_t ticks) {
  Result result(scene, trace, seed, ticks);
  sim::Model first({seed, scene, kBudget, kBudget});
  sim::Model second({seed, scene, kBudget, kBudget});
  render::ScenePresentation first_presenter;
  render::ScenePresentation second_presenter;
  auto previous_world = first.world().cells();
  const auto initial_config = render::product_presentation(scene);
  auto previous_frame = first_presenter.render(first.world(), first.tick(), initial_config,
                                               render::product_overlays(first));
  const auto replica_initial = second_presenter.render(
      second.world(), second.tick(), initial_config, render::product_overlays(second));
  result.failure = model_error(first, result);
  if (result.failure.empty()) {
    result.failure = model_error(second, result);
  }
  if (result.failure.empty()) {
    result.failure = frame_error(previous_frame, result);
  }
  if (result.failure.empty() &&
      (first.state_hash() != second.state_hash() ||
       !same_frame(previous_frame.limited_frame, replica_initial.limited_frame))) {
    result.failure = "initial_replay";
  }
  ++result.replay_checks;
  for (std::uint64_t tick = 0; result.failure.empty() && tick < ticks; ++tick) {
    const auto input = trace_input(trace, tick);
    const auto step_start = Clock::now();
    first.step(input);
    const auto step_end = Clock::now();
    second.step(input);
    result.step.add(step_start, step_end);
    ++result.completed_ticks;
    const bool checkpoint = (tick + 1U) % kReplayInterval == 0U || tick + 1U == ticks;
    const auto before_presentation_hash = checkpoint ? first.state_hash() : 0U;

    const auto render_start = Clock::now();
    const auto config = render::product_presentation(scene);
    const auto presented = first_presenter.render(first.world(), first.tick(), config,
                                                  render::product_overlays(first));
    const auto render_end = Clock::now();
    const auto replayed = second_presenter.render(second.world(), second.tick(), config,
                                                  render::product_overlays(second));
    result.render.add(render_start, render_end);

    result.failure = model_error(first, result);
    if (result.failure.empty()) {
      result.failure = model_error(second, result);
    }
    if (result.failure.empty()) {
      result.failure = frame_error(presented, result);
    }
    if (result.failure.empty()) {
      result.failure = frame_error(replayed, result);
    }
    if (result.failure.empty() &&
        (!same_frame(presented.limited_frame, replayed.limited_frame) ||
         presented.output.applied_brightness != replayed.output.applied_brightness)) {
      result.failure = "frame_replay";
    }
    if (checkpoint) {
      ++result.replay_checks;
      if (result.failure.empty() && (first.state_hash() != before_presentation_hash ||
                                     first.state_hash() != second.state_hash())) {
        result.failure = "state_replay_or_presentation_mutation";
      }
    }
    const auto work = first.tick_work_stats();
    result.events_dropped += work.events.dropped;
    result.reactions_dropped += work.reactions.dropped;
    if (tick >= result.late_start) {
      result.late.add(first);
      result.late.world_changes += std::memcmp(previous_world.data(), first.world().cells().data(),
                                               sizeof(previous_world)) != 0
                                       ? 1U
                                       : 0U;
      const auto delta = code_delta(previous_frame.limited_frame, presented.limited_frame);
      result.late.frame_changes += delta != 0U ? 1U : 0U;
      result.late.code_delta += delta;
      result.late.visible_frames += presented.stats.lit_pixels != 0U ? 1U : 0U;
      result.late.load_sum += presented.output.emitted_frame_load;
    }
    previous_world = first.world().cells();
    previous_frame = presented;
  }
  result.final_hash = first.state_hash();
  result.step.sort();
  result.render.sort();
  return result;
}

void csv_header(std::ostream& csv) {
  csv << "scene,scene_id,trace,seed,requested_ticks,completed_ticks,passed,failure,replay_checks,"
         "final_hash,late_start,maximum_material_population,maximum_occupied,maximum_events,"
         "maximum_reactions,maximum_emitted_load,events_dropped,reactions_dropped,"
         "step_mean_us,step_p50_us,step_p95_us,step_p99_us,step_max_us,"
         "render_mean_us,render_p50_us,render_p95_us,render_p99_us,render_max_us,"
         "late_world_changes,late_frame_changes,late_visible_frames,late_code_delta,late_load_sum,"
         "late_transport_moves,late_density_swaps,late_reactions,late_phase_changes,"
         "late_granular_slips,late_crystals_grown,late_crystals_dissolved,late_gas_escaped,"
         "late_growth,late_feeds,late_predations,late_births,late_deaths,late_dormant,"
         "late_awakened,late_uptake,late_exchanged,late_pulses,late_injections,late_ignitions,"
         "late_damage\n";
}

void csv_row(std::ostream& csv, const Result& r) {
  csv << sim::scene_name(r.scene) << ',' << unsigned(r.scene) << ',' << trace_name(r.trace) << ','
      << r.seed << ',' << r.requested_ticks << ',' << r.completed_ticks << ','
      << (r.failure.empty() ? 1 : 0) << ',' << r.failure << ',' << r.replay_checks << ','
      << r.final_hash << ',' << r.late_start << ',' << r.maximum_material_population << ','
      << r.maximum_occupied << ',' << r.maximum_events << ',' << r.maximum_reactions << ','
      << r.maximum_load << ',' << r.events_dropped << ',' << r.reactions_dropped;
  for (const auto* timing : {&r.step, &r.render}) {
    csv << ',' << timing->mean() << ',' << timing->quantile(50) << ',' << timing->quantile(95)
        << ',' << timing->quantile(99) << ',' << timing->quantile(100);
  }
  const auto& a = r.late;
  csv << ',' << a.world_changes << ',' << a.frame_changes << ',' << a.visible_frames << ','
      << a.code_delta << ',' << a.load_sum << ',' << a.transport << ',' << a.swaps << ','
      << a.reactions << ',' << a.phases << ',' << a.granular << ',' << a.crystal_growth << ','
      << a.crystal_dissolution << ',' << a.gas_escape << ',' << a.growth << ',' << a.feeds << ','
      << a.predations << ',' << a.births << ',' << a.deaths << ',' << a.dormant << ',' << a.awakened
      << ',' << a.uptake << ',' << a.exchanged << ',' << a.pulses << ',' << a.injections << ','
      << a.ignitions << ',' << a.damage << '\n';
}

std::uint64_t parse_ticks(const char* value) {
  std::size_t consumed = 0;
  const auto ticks = std::stoull(value, &consumed);
  if (consumed != std::strlen(value) || ticks == 0U || ticks > 10000000U) {
    throw std::runtime_error("Invalid tick count");
  }
  return ticks;
}
} // namespace

int main(int argc, char** argv) {
  try {
    if (argc != 5) {
      throw std::runtime_error(
          "Usage: product_endurance CSV SUMMARY_JSON ENDURANCE_TICKS BURST_TICKS");
    }
    const auto endurance_ticks = parse_ticks(argv[3]);
    const auto burst_ticks = parse_ticks(argv[4]);
    std::ofstream csv;
    csv.exceptions(std::ios::badbit | std::ios::failbit);
    csv.open(argv[1], std::ios::out | std::ios::trunc);
    csv << std::fixed << std::setprecision(3);
    csv_header(csv);
    const auto started = Clock::now();
    unsigned rows = 0;
    unsigned failures = 0;
    std::uint64_t total_ticks = 0;
    std::uint64_t total_checks = 0;
    constexpr std::array<std::uint64_t, 3> burst_seeds{
        {1U, 9007199254740993ULL, std::numeric_limits<std::uint64_t>::max()}};
    const auto record = [&](sim::SceneId scene, Trace trace, std::uint64_t seed,
                            std::uint64_t ticks) {
      auto result = run_case(scene, trace, seed, ticks);
      csv_row(csv, result);
      csv.flush();
      ++rows;
      failures += result.failure.empty() ? 0U : 1U;
      total_ticks += result.completed_ticks;
      total_checks += result.replay_checks;
      const auto seconds = std::chrono::duration<double>(Clock::now() - started).count();
      std::cout << rows << "/100 " << sim::scene_name(scene) << ' ' << trace_name(trace) << " seed "
                << seed << ' ' << (result.failure.empty() ? "PASS" : result.failure)
                << " ticks=" << result.completed_ticks
                << " step/render p99=" << result.step.quantile(99) << '/'
                << result.render.quantile(99) << " us; elapsed=" << seconds << "s\n"
                << std::flush;
    };
    for (const auto scene : sim::kProductSceneOrder) {
      record(scene, Trace::kRest, kProductSeed, endurance_ticks);
      record(scene, Trace::kHandling, kProductSeed, endurance_ticks);
      for (const auto seed : burst_seeds) {
        record(scene, Trace::kBursts, seed, burst_ticks);
      }
    }
    csv.close();
    std::ofstream summary;
    summary.exceptions(std::ios::badbit | std::ios::failbit);
    summary.open(argv[2], std::ios::out | std::ios::trunc);
    summary << "{\n  \"rows\": " << rows << ",\n  \"failures\": " << failures
            << ",\n  \"primary_ticks\": " << total_ticks
            << ",\n  \"paired_model_ticks\": " << total_ticks * 2U
            << ",\n  \"replay_checkpoints\": " << total_checks
            << ",\n  \"model_bytes\": " << sizeof(sim::Model)
            << ",\n  \"world_bytes\": " << sizeof(sim::World)
            << ",\n  \"presentation_bytes\": " << sizeof(render::ScenePresentation)
            << ",\n  \"presentation_result_bytes\": " << sizeof(render::PresentationResult)
            << ",\n  \"elapsed_seconds\": "
            << std::chrono::duration<double>(Clock::now() - started).count()
            << ",\n  \"endurance_ticks\": " << endurance_ticks
            << ",\n  \"burst_ticks\": " << burst_ticks << "\n}\n";
    summary.close();
    return failures == 0U ? 0 : 1;
  } catch (const std::exception& error) {
    std::cerr << "Product endurance failed: " << error.what() << '\n';
    return 2;
  }
}
