// Host-only C ABI. Every state transition and pixel is produced by the firmware's C++ core.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <new>
#include <sstream>
#include <string>

#include <espsand/render/output_limiter.hpp>
#include <espsand/render/product_view.hpp>
#include <espsand/render/scene_effects.hpp>
#include <espsand/render/world_renderer.hpp>
#include <espsand/sim/model.hpp>

#if defined(_WIN32)
#define PREVIEW_API extern "C" __declspec(dllexport)
#else
#define PREVIEW_API extern "C"
#endif

namespace {
using namespace espsand;
using Clock = std::chrono::steady_clock;

struct Preview {
  sim::Model model{};
  render::WorldRenderer renderer{};
  render::OutputLimiter limiter{};
  render::ScenePresentation presenter{};
  render::ScenePresentation coverage_presenter{};
  render::ScenePresentation subpixel_presenter{};
  render::ScenePresentation legacy_presenter{};
  render::ScenePresentation motion_presenter{};
  io::Frame8x8 beauty{};
  io::Frame8x8 limited{};
  io::Frame8x8 coverage{};
  io::Frame8x8 subpixel{};
  io::Frame8x8 legacy{};
  io::Frame8x8 motion{};
  render::OutputDecision output{};
  std::uint64_t total_step_ns = 0;
  std::uint64_t maximum_step_ns = 0;
  std::uint64_t last_step_ns = 0;
  std::uint64_t last_render_ns = 0;
  std::uint64_t steps_measured = 0;
  std::string json;

  void present() {
    const auto start = Clock::now();
    auto config = render::product_presentation(model.scene());
    const auto overlays = render::product_overlays(model);
    const auto result = presenter.render(model.world(), model.tick(), config, overlays);
    beauty = result.frame;
    limited = result.limited_frame;
    output = result.output;
    last_render_ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
    // Comparison work is host-only and excluded from the one-product-frame render timing.
    config.mode = render::PresentationMode::kRaw;
    coverage =
        coverage_presenter.render(model.world(), model.tick(), config, overlays).limited_frame;
    config.mode = render::PresentationMode::kLegacy;
    legacy = legacy_presenter.render(model.world(), model.tick(), config, overlays).limited_frame;
    config.mode = render::PresentationMode::kMotion;
    motion = motion_presenter.render(model.world(), model.tick(), config, overlays).limited_frame;
    config.projection.projection = render::ProjectionMode::kSubpixel;
    subpixel =
        subpixel_presenter.render(model.world(), model.tick(), config, overlays).limited_frame;
  }

  void init(unsigned scene, std::uint64_t seed) {
    sim::ModelConfig config{};
    config.scene = static_cast<sim::SceneId>(scene);
    config.seed = seed;
    config.event_budget = 12;
    config.reaction_budget = 12;
    model.init(config);
    presenter.reset();
    coverage_presenter.reset();
    subpixel_presenter.reset();
    legacy_presenter.reset();
    motion_presenter.reset();
    total_step_ns = maximum_step_ns = last_step_ns = steps_measured = 0;
    present();
  }

  void step(const float* values) {
    sim::InputFrame input{};
    input.gravity = {values[0], values[1]};
    input.gravity_magnitude = values[2];
    input.gravity_confidence = values[3];
    input.shake_energy = values[4];
    input.motion_energy = values[5];
    input.tap_impulse = values[6];
    input.spin_rate = values[7];
    input.cap_combo = values[8];
    input.cap_combo_event = values[9] != 0.0F;
    input.slider_active = values[10] != 0.0F;
    input.slider_position = values[11];
    input.slider_strength = values[12];
    input.noise_impulse = values[13];
    input.noise_event = values[14] != 0.0F;
    const auto start = Clock::now();
    model.step(input);
    last_step_ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
    total_step_ns += last_step_ns;
    maximum_step_ns = std::max(maximum_step_ns, last_step_ns);
    ++steps_measured;
    present();
  }
};

void write_frame(std::ostream& out, const io::Frame8x8& frame) {
  out << '[';
  bool first = true;
  for (const auto& pixel : frame) {
    if (!first) {
      out << ',';
    }
    first = false;
    out << '[' << unsigned(pixel.r) << ',' << unsigned(pixel.g) << ',' << unsigned(pixel.b) << ']';
  }
  out << ']';
}

template <typename Array> void write_bytes(std::ostream& out, const Array& values) {
  out << '[';
  bool first = true;
  for (const auto value : values) {
    if (!first) {
      out << ',';
    }
    first = false;
    out << unsigned(value);
  }
  out << ']';
}
} // namespace

PREVIEW_API void* espsand_preview_create(unsigned scene, std::uint64_t seed) {
  auto* preview = new (std::nothrow) Preview{};
  if (preview != nullptr) {
    preview->init(scene, seed);
  }
  return preview;
}

PREVIEW_API void espsand_preview_destroy(void* instance) {
  delete static_cast<Preview*>(instance);
}

PREVIEW_API void espsand_preview_reset(void* instance, unsigned scene, std::uint64_t seed) {
  if (instance != nullptr) {
    static_cast<Preview*>(instance)->init(scene, seed);
  }
}

PREVIEW_API void espsand_preview_step(void* instance, const float* values, unsigned count) {
  if (instance == nullptr || values == nullptr) {
    return;
  }
  auto& preview = *static_cast<Preview*>(instance);
  for (unsigned index = 0; index < std::min(count, 600U); ++index) {
    preview.step(values);
  }
}

PREVIEW_API const char* espsand_preview_catalogue() {
  static std::string json;
  std::ostringstream out;
  out << "{\"scenes\":[";
  bool first = true;
  for (const auto scene : sim::kProductSceneOrder) {
    if (!first) {
      out << ',';
    }
    first = false;
    const auto description = render::describe_scene(scene);
    out << "{\"id\":" << unsigned(scene) << ",\"name\":\"" << sim::scene_name(scene)
        << "\",\"title\":\"" << description.title << "\",\"family\":\"" << description.family
        << "\",\"description\":\"" << description.description << "\",\"interaction\":\""
        << description.interaction << "\"}";
  }
  out << "],\"materials\":[";
  first = true;
  for (const auto& material : sim::kMaterialRegistry) {
    if (!first) {
      out << ',';
    }
    first = false;
    out << "{\"id\":" << unsigned(material.id) << ",\"name\":\"" << material.name << "\"}";
  }
  out << "],\"world_width\":" << sim::kWorldWidth << ",\"world_height\":" << sim::kWorldHeight
      << ",\"model_bytes\":" << sizeof(sim::Model) << ",\"cell_bytes\":" << sizeof(sim::Cell)
      << ",\"preview_bytes\":" << sizeof(Preview) << '}';
  json = out.str();
  return json.c_str();
}

PREVIEW_API const char* espsand_preview_snapshot(void* instance) {
  if (instance == nullptr) {
    return "{}";
  }
  auto& preview = *static_cast<Preview*>(instance);
  const auto& model = preview.model;
  const auto totals = model.world().totals();
  const auto work = model.tick_work_stats();
  const auto dynamics = model.dynamics_stats();
  std::ostringstream out;
  out << "{\"scene\":" << unsigned(model.scene()) << ",\"name\":\""
      << sim::scene_name(model.scene()) << "\",\"seed\":\"" << model.seed()
      << "\",\"tick\":" << model.tick() << ",\"hash\":\"" << std::hex << std::setw(16)
      << std::setfill('0') << model.state_hash() << std::dec
      << "\",\"valid\":" << (model.invariants_hold() ? "true" : "false") << ",\"leds\":";
  write_frame(out, preview.limited);
  out << ",\"coverage\":";
  write_frame(out, preview.coverage);
  out << ",\"subpixel\":";
  write_frame(out, preview.subpixel);
  out << ",\"legacy\":";
  write_frame(out, preview.legacy);
  out << ",\"motion\":";
  write_frame(out, preview.motion);
  out << ",\"raw_leds\":";
  write_frame(out, preview.beauty);
  out << ",\"diagnostic\":{\"material\":";
  write_frame(out, preview.renderer.render(model.world(), {render::RenderMode::kMaterialId}).frame);
  out << ",\"temperature\":";
  write_frame(out,
              preview.renderer.render(model.world(), {render::RenderMode::kTemperature}).frame);
  out << ",\"mass\":";
  write_frame(out, preview.renderer.render(model.world(), {render::RenderMode::kMass}).frame);
  out << '}';
  for (unsigned mode = 0; mode < 3U; ++mode) {
    out << (mode == 0   ? ",\"internal_rgb\":["
            : mode == 1 ? ",\"internal_temperature\":["
                        : ",\"internal_mass\":[");
    const render::RenderConfig config{mode == 0   ? render::RenderMode::kMaterialId
                                      : mode == 1 ? render::RenderMode::kTemperature
                                                  : render::RenderMode::kMass};
    bool first_cell = true;
    for (const auto& cell : model.world().cells()) {
      if (!first_cell) {
        out << ',';
      }
      first_cell = false;
      const auto colour = preview.renderer.inspect_cell(cell, config);
      out << '[' << unsigned(colour.r) << ',' << unsigned(colour.g) << ',' << unsigned(colour.b)
          << ']';
    }
    out << ']';
  }
  if (sim::is_ecology_scene(model.scene())) {
    const auto& ecology = model.ecology_state();
    const auto ecology_stats = model.ecology_stats();
    out << ",\"ecology\":{\"nutrient\":";
    write_bytes(out, ecology.nutrient);
    out << ",\"moisture\":";
    write_bytes(out, ecology.moisture);
    out << ",\"activity\":";
    write_bytes(out, ecology.activity);
    out << ",\"maturity\":";
    write_bytes(out, ecology.maturity);
    out << ",\"carbon\":" << ecology.carbon_reserve << ",\"minerals\":" << ecology.mineral_reserve
        << ",\"season\":" << ecology.season_phase << ",\"organisms\":[";
    bool first_agent = true;
    for (const auto& organism : ecology.organisms) {
      if (!first_agent) {
        out << ',';
      }
      first_agent = false;
      out << "{\"x_q8\":" << organism.x_q8 << ",\"y_q8\":" << organism.y_q8
          << ",\"kind\":" << unsigned(organism.kind) << ",\"energy\":" << unsigned(organism.energy)
          << ",\"active\":" << (organism.active ? "true" : "false")
          << ",\"dormant\":" << (organism.dormant ? "true" : "false")
          << ",\"recovery_ticks\":" << unsigned(organism.recovery_ticks) << '}';
    }
    out << "],\"stats\":{\"grown\":" << ecology_stats.grown << ",\"fed\":" << ecology_stats.fed
        << ",\"consumed\":" << ecology_stats.consumed << ",\"births\":" << ecology_stats.births
        << ",\"deaths\":" << ecology_stats.deaths << ",\"dormant\":" << ecology_stats.dormant
        << ",\"awakened\":" << ecology_stats.awakened << ",\"moved\":" << ecology_stats.moved
        << ",\"resource_uptake\":" << ecology_stats.resource_uptake
        << ",\"exchanged\":" << ecology_stats.exchanged << ",\"pulses\":" << ecology_stats.pulses
        << ",\"rain\":" << ecology_stats.rain << ",\"damage\":" << ecology_stats.damage << "}}";
  }
  if (sim::is_material_scene(model.scene())) {
    const auto material = model.material_scene_state();
    const auto material_stats = model.material_scene_stats();
    out << ",\"material_scene\":{\"source_reserve\":" << material.source_reserve
        << ",\"thermal_charge\":" << material.thermal_charge
        << ",\"stats\":{\"injections\":" << material_stats.injections
        << ",\"injected_mass\":" << material_stats.injected_mass
        << ",\"drained_mass\":" << material_stats.drained_mass
        << ",\"thermal_drives\":" << material_stats.thermal_drives
        << ",\"touch_actions\":" << material_stats.touch_actions
        << ",\"disturbance_events\":" << material_stats.disturbance_events << "}}";
  }
  out << ",\"dynamics\":{\"transport_attempts\":" << dynamics.transport_attempts
      << ",\"transport_moves\":" << dynamics.transport_moves
      << ",\"density_swaps\":" << dynamics.density_swaps
      << ",\"lateral_moves\":" << dynamics.lateral_moves << ",\"gas_moves\":" << dynamics.gas_moves
      << ",\"heat_pairs\":" << dynamics.heat_pairs
      << ",\"reaction_candidates\":" << dynamics.reaction_candidates
      << ",\"reactions_applied\":" << dynamics.reactions_applied
      << ",\"reaction_impulses\":" << dynamics.reaction_impulses
      << ",\"fire_cells_expired\":" << dynamics.fire_cells_expired
      << ",\"inertia_moves\":" << dynamics.inertia_moves
      << ",\"disturbance_moves\":" << dynamics.disturbance_moves
      << ",\"cohesive_holds\":" << dynamics.cohesive_holds
      << ",\"attached_flame_ticks\":" << dynamics.attached_flame_ticks
      << ",\"granular_slips\":" << dynamics.granular_slips
      << ",\"phase_changes\":" << dynamics.phase_changes
      << ",\"crystals_grown\":" << dynamics.crystals_grown
      << ",\"crystals_dissolved\":" << dynamics.crystals_dissolved
      << ",\"gas_cells_escaped\":" << dynamics.gas_cells_escaped
      << ",\"capped_reactions\":" << dynamics.capped_reactions << '}';
  out << ",\"cells\":[";
  bool first = true;
  for (const auto& cell : model.world().cells()) {
    if (!first) {
      out << ',';
    }
    first = false;
    out << '[' << unsigned(cell.material) << ',' << unsigned(cell.mass) << ',' << cell.temperature
        << ',' << int(cell.motion_x) << ',' << int(cell.motion_y) << ',' << unsigned(cell.aux)
        << ',' << unsigned(cell.flags) << ']';
  }
  out << "],\"population\":[";
  first = true;
  for (const auto count : totals.cell_count) {
    if (!first) {
      out << ',';
    }
    first = false;
    out << count;
  }
  out << "],\"stats\":{\"occupied\":" << totals.occupied_cells << ",\"mass\":" << totals.total_mass
      << ",\"events\":" << work.events.used << ",\"event_limit\":" << work.events.limit
      << ",\"events_dropped\":" << work.events.dropped
      << ",\"reactions\":" << dynamics.reactions_applied
      << ",\"reaction_limit\":" << work.reactions.limit << ",\"moves\":" << dynamics.transport_moves
      << ",\"step_us\":" << double(preview.last_step_ns) / 1000.0 << ",\"mean_step_us\":"
      << (preview.steps_measured == 0
              ? 0.0
              : double(preview.total_step_ns) / double(preview.steps_measured) / 1000.0)
      << ",\"max_step_us\":" << double(preview.maximum_step_ns) / 1000.0
      << ",\"render_us\":" << double(preview.last_render_ns) / 1000.0
      << ",\"frame_load\":" << preview.output.emitted_frame_load
      << ",\"estimated_frame_load\":" << preview.output.estimated_frame_load
      << ",\"frame_load_limit\":" << render::kDefaultFrameLoadLimit
      << ",\"applied_brightness\":" << unsigned(preview.output.applied_brightness)
      << ",\"limited\":" << (preview.output.load_limited ? "true" : "false") << "}}";
  preview.json = out.str();
  return preview.json.c_str();
}
