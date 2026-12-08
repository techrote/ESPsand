#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <espsand/sim/input_frame.hpp>
#include <espsand/sim/prng.hpp>
#include <espsand/sim/work_budget.hpp>
#include <espsand/sim/world.hpp>

namespace espsand::sim {

inline constexpr std::uint32_t kEcologySceneSchemaVersion = 1;
inline constexpr std::size_t kMaxMicroorganisms = 8;
inline constexpr std::uint16_t kEcologyReserveLimit = 1024;
inline constexpr std::uint8_t kEcologyAnchorFlag = 0x10U;
inline constexpr std::uint8_t kEcologyDormantFlag = 0x20U;

// These worlds are open, stylized ecosystems. Resource seeps, light and rainfall are explicit
// environmental inputs; organism feeding/growth deplete finite local stores.
enum class EcologyKind : std::uint8_t {
  kRainshadow = 0,
  kRootWells,
  kMycelialExchange,
  kPredatorPrey,
  kFloatingColonies,
  kLichenMutualism,
  kSporeSuccession,
  kMetabolicReef,
  kCount,
};

enum class MicroorganismKind : std::uint8_t {
  kGrazer = 0,
  kHunter,
  kFloater,
  kSpore,
};

struct Microorganism {
  // Logical-cell centre coordinates, Q8. Fractional motion is shared by host and firmware.
  std::uint16_t x_q8 = 0;
  std::uint16_t y_q8 = 0;
  std::int8_t heading_x = 0;
  std::int8_t heading_y = 0;
  std::uint16_t age = 0;
  std::uint8_t energy = 0;
  std::uint8_t recovery_ticks = 0;
  MicroorganismKind kind = MicroorganismKind::kGrazer;
  bool active = false;
  bool dormant = false;
};

struct EcologyStateSnapshot {
  EcologyKind kind = EcologyKind::kRainshadow;
  std::array<std::uint8_t, kWorldCapacity> nutrient{};
  std::array<std::uint8_t, kWorldCapacity> moisture{};
  // Excitation and refractory state for the metabolic reef, physiological activity elsewhere.
  std::array<std::uint8_t, kWorldCapacity> activity{};
  std::array<std::uint8_t, kWorldCapacity> maturity{};
  std::array<Microorganism, kMaxMicroorganisms> organisms{};
  std::uint16_t carbon_reserve = 0;
  std::uint16_t mineral_reserve = 0;
  std::uint16_t season_phase = 0;
  std::uint16_t disturbance_cooldown = 0;
  std::uint8_t active_organisms = 0;
};

struct EcologySceneStats {
  std::uint16_t grown = 0;
  std::uint16_t fed = 0;
  std::uint16_t consumed = 0;
  std::uint16_t deaths = 0;
  std::uint16_t births = 0;
  std::uint16_t dormant = 0;
  std::uint16_t awakened = 0;
  std::uint16_t moved = 0;
  std::uint16_t resource_uptake = 0;
  std::uint16_t exchanged = 0;
  std::uint16_t pulses = 0;
  std::uint16_t rain = 0;
  std::uint16_t damage = 0;
};

struct EcologyTickContext {
  World& world;
  Pcg32& prng;
  const InputFrame& input;
  std::uint64_t tick;
  WorkBudget& event_budget;
};

class EcologyScene {
public:
  void initialize(World& world, Pcg32& prng, EcologyKind kind) noexcept;
  EcologySceneStats before_dynamics(EcologyTickContext context) noexcept;
  void after_dynamics(EcologyTickContext context, EcologySceneStats& stats) noexcept;

  const EcologyStateSnapshot& snapshot() const noexcept {
    return state_;
  }

  bool invariants_hold(const World& world) const noexcept;
  std::uint64_t state_hash() const noexcept;

private:
  void update_environment(EcologyTickContext context, EcologySceneStats& stats) noexcept;
  void update_biomass(EcologyTickContext context, EcologySceneStats& stats) noexcept;
  void update_organisms(EcologyTickContext context, EcologySceneStats& stats) noexcept;
  void update_metabolism(EcologyTickContext context, EcologySceneStats& stats) noexcept;
  void disturb(EcologyTickContext context, EcologySceneStats& stats) noexcept;

  EcologyStateSnapshot state_{};
};

} // namespace espsand::sim
