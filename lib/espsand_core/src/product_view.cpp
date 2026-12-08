#include <espsand/render/product_view.hpp>

#include <algorithm>
#include <array>

namespace espsand::render {
namespace {

constexpr std::array<SceneDescription, 20> kDescriptions{{
    {"Lava + Water", "Legacy materials",
     "A hot stream meets cool pockets, leaving steam and dark crust.",
     "Tilt the flow. Touch adds water near the selected edge position; a pinch creates one "
     "contact."},
    {"Sodium-like + Water", "Legacy materials",
     "Finite bright reactants release heat, gas and a short impulse.",
     "Tilt to make encounters. Touch adds water; a pinch creates a bounded reactive pair."},
    {"Oil + Fire", "Legacy materials",
     "Floating fuel burns, gutters out and is slowly replenished.",
     "Tilt to separate the layers. Touch ignites existing oil near the selected position."},
    {"Moss Garden", "Legacy ecology",
     "Sparse wet shoots and a small grazer share a changing garden.",
     "Touch adds rain. Tilt redirects moisture and growth; shake scatters the grazer."},
    {"Hydrothermal Vent", "Materials",
     "Water circulates around a hot mineral vent, changing phase along its path.",
     "Tilt the plume. Touch supplies cool water; shake stirs the fluid around the crust."},
    {"Density Tumbler", "Materials",
     "Oil, water and slow viscous gel mix under disturbance and sort again.",
     "Turn the world or shake to mix it. Watch distinct settling speeds and layer ordering."},
    {"Fluorescent Vapour", "Materials",
     "A sparse vapour chamber reveals buoyant transport and a finite gas cycle.",
     "Tilt the plume and tap to stir. Touch introduces a local cool droplet."},
    {"Crystal Geode", "Materials",
     "Brine deposits mineral edges on seed crystals; sustained wet contact can dissolve them "
     "again.",
     "Tilt the brine across the seed crystals. Touch changes the local wetting history."},
    {"Granular Tide", "Materials", "A sand bed forms slopes while mobile water explores its gaps.",
     "Tilt until the resting grains avalanche. Shake loosens the bed; touch adds water."},
    {"Thawing Spring", "Materials",
     "Ice, liquid and a local thermal source form a small freeze-thaw environment.",
     "Move the liquid with tilt. Touch adds warm water; watch local ice melt and re-form."},
    {"Cohesive Drops", "Materials",
     "Slow gel clusters and quick water droplets respond differently to the same gravity.",
     "Tilt gently, then shake. Compare persistent clusters with freely moving water."},
    {"Ember Vein", "Materials",
     "A solid wax vein melts to fuel before finite flames can consume it.",
     "Tilt the melt. Touch near existing wax or oil to heat that fuel and watch the reaction "
     "front."},
    {"Rainshadow", "Ecology",
     "A moss island alternates between wet growth, dormancy and seasonal recovery.",
     "Touch brings local rain. Shake damages exposed growth; watch the later recovery."},
    {"Root Wells", "Ecology", "Connected roots seek moist nutrients and support a small canopy.",
     "Touch changes the moisture field. Tilt redistributes water; damage leaves a recovery "
     "problem."},
    {"Mycelial Exchange", "Ecology",
     "A sparse fungal network explores resources and maintains a carbon reserve.",
     "Rain and disturbance reshape useful paths. Inspect the nutrient field beneath the network."},
    {"Predator / Prey", "Ecology",
     "Resource-seeking grazers and a hunter trade feeding, reproduction and dormancy.",
     "Tilt and rain alter the habitat. Shake scatters organisms and damages their food."},
    {"Floating Colonies", "Ecology",
     "Coherent swimming colonies seek resources, gather and enter dormancy.",
     "Tilt their environment and tap to disturb a group. Touch changes the local moisture supply."},
    {"Lichen Mutualism", "Ecology",
     "Phototrophic carbon and fungal minerals sustain a shared, resource-limited colony.",
     "Rain assists recovery. Disturb one patch and watch how local resources affect both "
     "partners."},
    {"Spore Succession", "Ecology",
     "Mobile spores settle, germinate and leave a finite bank for later regrowth.",
     "Tilt the settling direction. Shake releases a disturbance; rain changes germination "
     "opportunities."},
    {"Metabolic Reef", "Ecology",
     "A living biofilm carries resource-limited excitation and refractory fronts.",
     "Touch feeds a local patch. Watch the pulse recover before it can activate again."},
}};

} // namespace

SceneDescription describe_scene(sim::SceneId scene) noexcept {
  if (!sim::is_product_scene(scene)) {
    return {"Fixture", "Diagnostic", "Deterministic diagnostic world.", "Host fixture."};
  }
  return kDescriptions[static_cast<std::size_t>(scene) - 2U];
}

PresentationConfig product_presentation(sim::SceneId scene) noexcept {
  PresentationConfig config{};
  config.projection.mode = RenderMode::kBeauty;
  config.projection.exposure_q8 = 300;
  config.projection.projection = ProjectionMode::kCoverage;
  config.mode = PresentationMode::kMotion;
  config.brightness = 255;
  config.persistence_q8 = sim::is_ecology_scene(scene) ? 72 : 56;
  switch (scene) {
  case sim::SceneId::kLavaWater:
    config.projection.exposure_q8 = 320;
    config.persistence_q8 = 56;
    config.mode = PresentationMode::kLegacy;
    break;
  case sim::SceneId::kSodiumWater:
    config.projection.exposure_q8 = 340;
    config.persistence_q8 = 48;
    config.mode = PresentationMode::kLegacy;
    break;
  case sim::SceneId::kOilFire:
    config.persistence_q8 = 64;
    config.mode = PresentationMode::kLegacy;
    break;
  case sim::SceneId::kMossGarden:
    config.persistence_q8 = 96;
    config.mode = PresentationMode::kLegacy;
    break;
  default:
    break;
  }
  return config;
}

OverlayFrame product_overlays(const sim::Model& model) noexcept {
  OverlayFrame frame{};
  frame.reactions_applied = model.dynamics_stats().reactions_applied;
  if (model.scene() == sim::SceneId::kMossGarden) {
    const auto state = model.moss_garden_state();
    for (std::size_t index = 0; index < state.mites.size(); ++index) {
      const auto& mite = state.mites[index];
      auto& marker = frame.markers[index];
      marker.x_q8 = static_cast<std::uint16_t>(mite.x) * 256U;
      marker.y_q8 = static_cast<std::uint16_t>(mite.y) * 256U;
      marker.colour = {static_cast<std::uint8_t>(190U + mite.energy / 4U),
                       static_cast<std::uint8_t>(52U + mite.energy / 6U), 245};
      marker.active = mite.active;
      marker.subpixel = false;
    }
  } else if (sim::is_ecology_scene(model.scene())) {
    const auto& state = model.ecology_state();
    for (std::size_t index = 0; index < state.organisms.size(); ++index) {
      const auto& organism = state.organisms[index];
      auto& marker = frame.markers[index];
      marker.x_q8 = organism.x_q8;
      marker.y_q8 = organism.y_q8;
      marker.active = organism.active;
      marker.subpixel = true;
      marker.emissive = !organism.dormant && organism.energy > 40U;
      marker.strength = organism.dormant ? 72 : 255;
      switch (organism.kind) {
      case sim::MicroorganismKind::kGrazer:
        marker.colour = {224, 180, 56};
        break;
      case sim::MicroorganismKind::kHunter:
        marker.colour = {250, 75, 72};
        break;
      case sim::MicroorganismKind::kFloater:
        marker.colour = {80, 235, 206};
        break;
      case sim::MicroorganismKind::kSpore:
        marker.colour = {185, 110, 255};
        break;
      }
    }
  }
  return frame;
}

} // namespace espsand::render
