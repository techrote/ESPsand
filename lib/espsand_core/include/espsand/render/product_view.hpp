#pragma once

#include <espsand/render/scene_presentation.hpp>
#include <espsand/sim/model.hpp>

namespace espsand::render {

struct SceneDescription {
  const char* title;
  const char* family;
  const char* description;
  const char* interaction;
};

SceneDescription describe_scene(sim::SceneId scene) noexcept;
PresentationConfig product_presentation(sim::SceneId scene) noexcept;
OverlayFrame product_overlays(const sim::Model& model) noexcept;

} // namespace espsand::render
