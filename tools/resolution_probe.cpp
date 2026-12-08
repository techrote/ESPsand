// Host-only controlled resolution experiment. The runner overlays world.hpp; the
// simulation sources below are the same files compiled into the firmware.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include <espsand/render/output_limiter.hpp>
#include <espsand/render/world_renderer.hpp>
#include <espsand/sim/dynamics.hpp>

namespace {
using namespace espsand::sim;
using Clock = std::chrono::steady_clock;

std::uint32_t mix(std::uint32_t value) {
  value ^= value >> 16U;
  value *= 0x7FEB352DU;
  value ^= value >> 15U;
  value *= 0x846CA68BU;
  return value ^ (value >> 16U);
}

World initial_world(unsigned count) {
  World world;
  struct Candidate {
    std::uint32_t priority;
    int x;
    int y;
  };
  const int half = static_cast<int>(kWorldWidth / 2U);
  for (MaterialId material : {MaterialId::kWater, MaterialId::kOil, MaterialId::kGel}) {
    std::vector<Candidate> candidates;
    for (int y = 0; y < half; ++y) {
      for (int x = 0; x < half; ++x) {
        candidates.push_back({mix(static_cast<std::uint32_t>(x + y * half) ^
                                  static_cast<std::uint32_t>(material) * 0x9E3779B9U ^ 7U),
                              x + (material == MaterialId::kGel ? half : 0),
                              y + (material == MaterialId::kOil ? half : 0)});
      }
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.priority < b.priority; });
    for (unsigned i = 0; i < count; ++i) {
      Cell cell{};
      cell.material = material;
      cell.mass = 180U;
      world.set_cell(candidates[i].x, candidates[i].y, cell);
    }
  }
  return world;
}

InputFrame input_for(unsigned display_frame) {
  const unsigned phase = display_frame % 240U;
  InputFrame input{};
  input.gravity = {0.0F, 1.0F};
  input.gravity_magnitude = 1.0F;
  input.gravity_confidence = 1.0F;
  if (phase >= 60U && phase < 120U) {
    input.gravity = {-0.8F, 0.6F};
  } else if (phase >= 126U && phase < 180U) {
    input.gravity = {0.8F, 0.6F};
  }
  input.shake_energy = phase >= 120U && phase < 126U ? 0.95F : 0.0F;
  return input;
}

struct Projection {
  espsand::io::Frame8x8 frame{};
  std::uint32_t load = 0;
  unsigned lit = 0;
};

Projection project(const World& world) {
  // This common experimental projector is deliberately identical at all three
  // resolutions: area-average the shared native inspect_cell palette in code
  // space, then apply the real output limiter. It is not the tuned production
  // 16x16 coverage/contrast renderer, and makes no optical calibration claim.
  constexpr std::size_t side = kWorldWidth / 8U;
  constexpr std::size_t samples = side * side;
  espsand::render::WorldRenderer palette;
  espsand::io::Frame8x8 projected{};
  for (std::size_t oy = 0; oy < 8U; ++oy) {
    for (std::size_t ox = 0; ox < 8U; ++ox) {
      std::uint32_t r = 0U, g = 0U, b = 0U;
      for (std::size_t dy = 0; dy < side; ++dy) {
        for (std::size_t dx = 0; dx < side; ++dx) {
          const auto colour = palette.inspect_cell(
              *world.try_cell(static_cast<int>(ox * side + dx), static_cast<int>(oy * side + dy)));
          r += colour.r;
          g += colour.g;
          b += colour.b;
        }
      }
      projected[oy * 8U + ox] = {static_cast<std::uint8_t>(r / samples),
                                 static_cast<std::uint8_t>(g / samples),
                                 static_cast<std::uint8_t>(b / samples)};
    }
  }
  const auto output = espsand::render::OutputLimiter{}.limit(projected, 255U);
  Projection result{};
  result.frame = espsand::render::apply_output_brightness(projected, output.applied_brightness);
  result.load = output.emitted_frame_load;
  for (const auto& pixel : result.frame) {
    result.lit += pixel.r != 0U || pixel.g != 0U || pixel.b != 0U ? 1U : 0U;
  }
  return result;
}

void capture(std::ofstream& stream, unsigned frame, std::uint64_t tick, const World& world,
             const Projection& projection) {
  stream << "{\"frame\":" << frame << ",\"tick\":" << tick << ",\"width\":" << kWorldWidth
         << ",\"load\":" << projection.load << ",\"rgb\":[";
  bool comma = false;
  for (const auto& colour : projection.frame) {
    if (comma) {
      stream << ',';
    }
    comma = true;
    stream << '[' << static_cast<unsigned>(colour.r) << ',' << static_cast<unsigned>(colour.g)
           << ',' << static_cast<unsigned>(colour.b) << ']';
  }
  stream << "],\"materials\":[";
  comma = false;
  for (const auto& cell : world.cells()) {
    if (comma) {
      stream << ',';
    }
    comma = true;
    stream << static_cast<unsigned>(cell.material);
  }
  stream << "]}\n";
}

double percentile(std::vector<double>& values, double fraction) {
  std::sort(values.begin(), values.end());
  return values[static_cast<std::size_t>(fraction * static_cast<double>(values.size() - 1U))];
}
} // namespace

int main(int argc, char** argv) {
  static_assert(kWorldWidth == kWorldHeight && kWorldWidth % 8U == 0U);
  const std::string directory = argc > 1 ? argv[1] : ".";
  const unsigned frames =
      argc > 2 ? static_cast<unsigned>(std::strtoul(argv[2], nullptr, 10)) : 6000U;
  if (frames < 240U || frames > 600000U) {
    return 2;
  }
  std::ofstream metrics(directory + "/metrics_" + std::to_string(kWorldWidth) + ".csv");
  if (!metrics) {
    return 2;
  }
  metrics << "width,population,schedule,cells_per_fluid,world_bytes,heat_delta_array_bytes,"
             "updates_per_second,display_frames,updates,step_p50_us,step_p99_us,step_max_us,"
             "project_p50_us,project_p99_us,mean_frame_load,max_frame_load,mean_lit_pixels,"
             "mean_code_change,density_swaps,transport_moves\n";
  for (bool matched_area : {false, true}) {
    const unsigned count =
        matched_area ? static_cast<unsigned>((15U * kWorldCapacity + 128U) / 256U) : 15U;
    for (bool normalized_travel : {false, true}) {
      const unsigned frequency =
          normalized_travel ? static_cast<unsigned>(60U * kWorldWidth / 16U) : 60U;
      const std::string label = std::to_string(kWorldWidth) + "_" +
                                (matched_area ? "matched_area" : "fixed_cap") + "_" +
                                (normalized_travel ? "normalized_travel" : "fixed_60hz");
      std::ofstream captures(directory + "/" + label + ".jsonl");
      const World initial = initial_world(count);
      World world = initial;
      const auto initial_totals = initial.totals();
      DynamicsEngine engine;
      std::uint64_t tick = 0U, updates = 0U, swaps = 0U, moves = 0U;
      std::uint64_t load_sum = 0U, lit_sum = 0U, code_changes = 0U;
      std::uint32_t maximum_load = 0U;
      unsigned accumulator = 0U;
      std::vector<double> step_times;
      std::vector<double> projection_times;
      step_times.reserve(static_cast<std::size_t>(frames) * frequency / 60U + 1U);
      projection_times.reserve(frames);
      Projection previous = project(world);
      capture(captures, 0U, tick, world, previous);
      for (unsigned frame = 0; frame < frames; ++frame) {
        if (frame % 240U == 0U) {
          // Repeated four-second handling traces benchmark the same evolving
          // workload, rather than a permanently settled terminal state.
          world = initial;
          tick = 0U;
          accumulator = 0U;
          previous = project(world);
        }
        accumulator += frequency;
        const InputFrame input = input_for(frame);
        while (accumulator >= 60U) {
          WorkBudget events(8U);
          WorkBudget reactions(8U);
          const auto start = Clock::now();
          const auto stats = engine.step(world, input, tick, events, reactions,
                                         {true, static_cast<std::uint16_t>(count)});
          const auto end = Clock::now();
          step_times.push_back(std::chrono::duration<double, std::micro>(end - start).count());
          swaps += stats.density_swaps;
          moves += stats.transport_moves;
          ++tick;
          ++updates;
          accumulator -= 60U;
          const auto totals = world.totals();
          if (!world.invariants_hold() || totals.cell_count != initial_totals.cell_count ||
              totals.total_mass != initial_totals.total_mass || events.stats().used > 8U ||
              reactions.stats().used > 8U) {
            std::cerr << label << " invariant failure at display frame " << frame << '\n';
            return 1;
          }
        }
        const auto start = Clock::now();
        const auto projection = project(world);
        const auto end = Clock::now();
        projection_times.push_back(std::chrono::duration<double, std::micro>(end - start).count());
        if (projection.load > 4096U) {
          return 1;
        }
        load_sum += projection.load;
        lit_sum += projection.lit;
        maximum_load = std::max(maximum_load, projection.load);
        for (std::size_t i = 0; i < projection.frame.size(); ++i) {
          code_changes += static_cast<unsigned>(
              std::abs(static_cast<int>(projection.frame[i].r) - previous.frame[i].r));
          code_changes += static_cast<unsigned>(
              std::abs(static_cast<int>(projection.frame[i].g) - previous.frame[i].g));
          code_changes += static_cast<unsigned>(
              std::abs(static_cast<int>(projection.frame[i].b) - previous.frame[i].b));
        }
        previous = projection;
        if (frame < 240U && (frame + 1U) % 3U == 0U) {
          capture(captures, frame + 1U, tick, world, projection);
        }
      }
      const double p50 = percentile(step_times, 0.5);
      const double p99 = percentile(step_times, 0.99);
      const double projection_p50 = percentile(projection_times, 0.5);
      const double projection_p99 = percentile(projection_times, 0.99);
      metrics << std::fixed << std::setprecision(3) << kWorldWidth << ','
              << (matched_area ? "matched_area" : "fixed_cap") << ','
              << (normalized_travel ? "normalized_travel" : "fixed_60hz") << ',' << count << ','
              << sizeof(World) << ',' << sizeof(std::int32_t) * kWorldCapacity << ',' << frequency
              << ',' << frames << ',' << updates << ',' << p50 << ',' << p99 << ','
              << step_times.back() << ',' << projection_p50 << ',' << projection_p99 << ','
              << static_cast<double>(load_sum) / frames << ',' << maximum_load << ','
              << static_cast<double>(lit_sum) / frames << ','
              << static_cast<double>(code_changes) / (frames * 192.0) << ',' << swaps << ','
              << moves << '\n';
      std::cout << label << " PASS; step p50/p99 " << p50 << '/' << p99 << " us\n";
    }
  }
  return 0;
}
