#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>

#include <espsand/render/scene_presentation.hpp>
#include <espsand/render/world_renderer.hpp>

namespace espsand::render {
RenderResult render_baseline(const sim::World&, const RenderConfig&) noexcept;
}

namespace {

std::uint32_t random_state = 312893U;
volatile std::uint32_t checksum = 0;

std::uint32_t next() {
  random_state = random_state * 1664525U + 1013904223U;
  return random_state;
}

bool same(const espsand::render::RenderResult& a, const espsand::render::RenderResult& b) {
  return std::memcmp(a.frame.data(), b.frame.data(), sizeof(a.frame)) == 0 &&
         a.stats.unknown_material_cells == b.stats.unknown_material_cells &&
         a.stats.minority_preserved_pixels == b.stats.minority_preserved_pixels &&
         a.stats.pseudo_hdr_pixels == b.stats.pseudo_hdr_pixels;
}

} // namespace

int main() {
  using namespace espsand;
  render::WorldRenderer renderer;
  std::uint32_t comparisons = 0;
  for (unsigned scene = 0; scene < 4000U; ++scene) {
    sim::World world;
    for (unsigned cell_index = 0; cell_index < 256U; ++cell_index) {
      sim::Cell cell{};
      cell.material = static_cast<sim::MaterialId>(next() % 12U);
      if (cell.material != sim::MaterialId::kEmpty) {
        cell.mass = static_cast<std::uint8_t>(next() >> 24U);
      }
      cell.temperature = static_cast<std::int16_t>(static_cast<int>(next() % 4096U) - 2048);
      cell.aux = static_cast<std::uint8_t>(next() >> 24U);
      cell.motion_x = static_cast<std::int8_t>(next() >> 24U);
      cell.motion_y = static_cast<std::int8_t>(next() >> 24U);
      world.set_cell(static_cast<int>(cell_index % 16U), static_cast<int>(cell_index / 16U), cell);
    }
    for (unsigned mode = 0; mode < 4U; ++mode) {
      render::RenderConfig config{};
      config.mode = static_cast<render::RenderMode>(mode);
      config.exposure_q8 = static_cast<std::uint16_t>(next() % 65536U);
      const auto baseline = render::render_baseline(world, config);
      const auto current = renderer.render(world, config);
      if (!same(baseline, current)) {
        std::fprintf(stderr, "Coverage mismatch scene=%u mode=%u\n", scene, mode);
        return 1;
      }
      ++comparisons;
    }
  }
  std::array<sim::World, 4> worlds{};
  constexpr std::array<const char*, 4> names{
      {"dense_water", "sparse_water", "dense_mixed", "single_cell"}};
  for (unsigned i = 0; i < 256U; ++i) {
    sim::Cell cell{};
    cell.material = sim::MaterialId::kWater;
    cell.mass = 220U;
    cell.temperature = 20;
    const int x = static_cast<int>(i % 16U);
    const int y = static_cast<int>(i / 16U);
    worlds[0].set_cell(x, y, cell);
    if (i % 19U == 0U) {
      worlds[1].set_cell(x, y, cell);
    }
    if (i == 123U) {
      worlds[3].set_cell(x, y, cell);
    }
    cell.material = static_cast<sim::MaterialId>(1U + i % 11U);
    cell.temperature = static_cast<std::int16_t>((i % 7U) * 150U);
    worlds[2].set_cell(x, y, cell);
  }
  std::printf("{\"coverage_equivalent_frames\":%u,\"timing_unit\":\"host_process_cpu_us\","
              "\"rounds\":5,\"iterations_per_round\":10000,\"material_registry_count\":%zu,"
              "\"cases\":[",
              comparisons, sim::kMaterialCount);
  for (unsigned scene = 0; scene < worlds.size(); ++scene) {
    std::array<double, 5> baseline_times{};
    std::array<double, 5> current_times{};
    std::array<double, 5> subpixel_times{};
    for (unsigned round = 0; round < 5U; ++round) {
      for (unsigned variant = 0; variant < 3U; ++variant) {
        const unsigned mode = (variant + round) % 3U;
        render::RenderConfig config{};
        if (mode == 2U) {
          config.projection = render::ProjectionMode::kSubpixel;
        }
        const auto begin = std::clock();
        for (unsigned i = 0; i < 10000U; ++i) {
          const auto result = mode == 0U ? render::render_baseline(worlds[scene], config)
                                         : renderer.render(worlds[scene], config);
          checksum += result.frame[i % 64U].r;
        }
        const double elapsed_us = 1000000.0 * static_cast<double>(std::clock() - begin) /
                                  static_cast<double>(CLOCKS_PER_SEC) / 10000.0;
        auto& times = mode == 0U ? baseline_times : mode == 1U ? current_times : subpixel_times;
        times[round] = elapsed_us;
      }
    }
    std::sort(baseline_times.begin(), baseline_times.end());
    std::sort(current_times.begin(), current_times.end());
    std::sort(subpixel_times.begin(), subpixel_times.end());
    std::printf("%s{\"case\":\"%s\",\"baseline\":%.4f,\"coverage\":%.4f,\"subpixel\":%.4f,"
                "\"coverage_speedup\":%.4f}",
                scene == 0U ? "" : ",", names[scene], baseline_times[2], current_times[2],
                subpixel_times[2], baseline_times[2] / current_times[2]);
  }
  std::printf("],\"sizeof_presentation\":%zu,\"sizeof_result\":%zu,\"checksum\":%u}\n",
              sizeof(render::ScenePresentation), sizeof(render::PresentationResult), checksum);
}
