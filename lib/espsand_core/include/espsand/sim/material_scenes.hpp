#pragma once

#include <cstdint>

#include <espsand/sim/input_frame.hpp>
#include <espsand/sim/prng.hpp>
#include <espsand/sim/work_budget.hpp>
#include <espsand/sim/world.hpp>

namespace espsand::sim {

inline constexpr std::uint32_t kMaterialSceneSchemaVersion = 1U;
inline constexpr std::uint16_t kMaterialSourceReserveLimit = 4096U;
inline constexpr std::uint16_t kMaterialThermalChargeLimit = 1024U;

enum class MaterialSceneKind : std::uint8_t {
  kHydrothermal = 0,
  kDensityTumbler,
  kVapourChamber,
  kCrystalGeode,
  kTidalSand,
  kThawSpring,
  kCohesiveDrops,
  kEmberVein,
  kCount,
};

struct MaterialSceneTickContext {
  World& world;
  Pcg32& prng;
  const InputFrame& input;
  std::uint64_t tick;
  WorkBudget& event_budget;
};

struct MaterialSceneStats {
  std::uint16_t injections = 0;
  std::uint16_t injected_mass = 0;
  std::uint16_t drained_mass = 0;
  std::uint16_t thermal_drives = 0;
  std::uint16_t touch_actions = 0;
  std::uint16_t disturbance_events = 0;
  std::uint8_t last_injection_x = 0;
};

struct MaterialSceneState {
  MaterialSceneKind kind = MaterialSceneKind::kHydrothermal;
  std::uint16_t source_reserve = 2048U;
  std::uint16_t thermal_charge = 512U;
};

// Scene policy arranges sources, sinks and environmental heat; the shared DynamicsEngine
// performs all material transport, thermal diffusion, phase changes and reaction propagation.
class MaterialScene {
public:
  void initialize(World& world, Pcg32& prng, MaterialSceneKind kind) noexcept;
  MaterialSceneStats before_dynamics(MaterialSceneTickContext context) noexcept;
  void after_dynamics(MaterialSceneTickContext context, MaterialSceneStats& stats) noexcept;
  MaterialSceneState snapshot() const noexcept {
    return state_;
  }
  bool invariants_hold(const World& world) const noexcept;

private:
  bool inject(MaterialSceneTickContext context, int x, int y, MaterialId material,
              std::int16_t temperature, MaterialSceneStats& stats,
              std::uint8_t mass = 176U) noexcept;
  bool inject_near(MaterialSceneTickContext context, int x, int low_y, int high_y,
                   MaterialId material, std::int16_t temperature,
                   MaterialSceneStats& stats) noexcept;
  bool drain(MaterialSceneTickContext context, MaterialId material,
             MaterialSceneStats& stats) noexcept;
  bool heat_region(MaterialSceneTickContext context, int center_x, int center_y, int radius,
                   std::int16_t delta, MaterialSceneStats& stats) noexcept;
  bool warm_fuel_near(MaterialSceneTickContext context, int x,
                      MaterialSceneStats& stats) noexcept;

  MaterialSceneState state_{};
};

} // namespace espsand::sim
