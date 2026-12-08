// Standalone host witness for seed-sensitive ecology retention. Compile the exact
// shared core sources as documented in docs/rag/ECOLOGY.md; no browser approximation.
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>

#include <espsand/sim/dynamics.hpp>
#include <espsand/sim/ecology_scenes.hpp>

namespace {

using namespace espsand::sim;
using Clock = std::chrono::steady_clock;

constexpr std::array<const char*, 8> kNames{{
    "rainshadow",
    "root_wells",
    "mycelial_exchange",
    "predator_prey",
    "floating_colonies",
    "lichen_mutualism",
    "spore_succession",
    "metabolic_reef",
}};

struct Counters {
  std::uint64_t grown = 0;
  std::uint64_t fed = 0;
  std::uint64_t consumed = 0;
  std::uint64_t deaths = 0;
  std::uint64_t births = 0;
  std::uint64_t dormant = 0;
  std::uint64_t awakened = 0;
  std::uint64_t moved = 0;
  std::uint64_t uptake = 0;
  std::uint64_t exchanged = 0;
  std::uint64_t pulses = 0;

  void add(const EcologySceneStats& stats) {
    grown += stats.grown;
    fed += stats.fed;
    consumed += stats.consumed;
    deaths += stats.deaths;
    births += stats.births;
    dormant += stats.dormant;
    awakened += stats.awakened;
    moved += stats.moved;
    uptake += stats.resource_uptake;
    exchanged += stats.exchanged;
    pulses += stats.pulses;
  }

  bool has_meaningful_activity(EcologyKind kind) const {
    switch (kind) {
    case EcologyKind::kRainshadow:
      return grown > 0 && awakened > 0;
    case EcologyKind::kRootWells:
    case EcologyKind::kMycelialExchange:
      return grown > 0 && uptake > 0;
    case EcologyKind::kPredatorPrey:
      return fed > 0 && consumed > 0 && awakened > 0;
    case EcologyKind::kFloatingColonies:
      return fed > 0 && moved > 0;
    case EcologyKind::kLichenMutualism:
      return exchanged > 0 && grown > 0;
    case EcologyKind::kSporeSuccession:
      return births > 0 && deaths > 0;
    case EcologyKind::kMetabolicReef:
      return pulses > 0;
    case EcologyKind::kCount:
      return false;
    }
    return false;
  }
};

bool parse_u64(const char* text, std::uint64_t& value) {
  const char* end = text + std::strlen(text);
  const auto result = std::from_chars(text, end, value);
  return result.ec == std::errc{} && result.ptr == end;
}

std::uint64_t world_hash(const World& world) {
  std::uint64_t hash = 14695981039346656037ULL;
  const auto add = [&hash](std::uint8_t value) { hash = (hash ^ value) * 1099511628211ULL; };
  for (const Cell& cell : world.cells()) {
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

bool run(EcologyKind kind, std::uint64_t seed, std::uint64_t ticks) {
  World world{};
  Pcg32 prng{seed};
  EcologyScene ecology{};
  DynamicsEngine dynamics{};
  WorkBudget events{8};
  WorkBudget reactions{8};
  ecology.initialize(world, prng, kind);
  InputFrame input{};
  input.gravity = {0.0F, 1.0F};
  input.gravity_magnitude = 1.0F;
  input.gravity_confidence = 1.0F;

  Counters late{};
  std::uint64_t total_ns = 0;
  std::uint64_t maximum_ns = 0;
  std::uint64_t completed = 0;
  bool valid = ecology.invariants_hold(world);
  for (std::uint64_t tick = 0; valid && tick < ticks; ++tick) {
    const auto begin = Clock::now();
    events.reset(8);
    reactions.reset(8);
    auto stats = ecology.before_dynamics({world, prng, input, tick, events});
    static_cast<void>(dynamics.step(world, input, tick, events, reactions));
    ecology.after_dynamics({world, prng, input, tick, events}, stats);
    const auto end = Clock::now();
    const auto elapsed = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count());
    total_ns += elapsed;
    maximum_ns = std::max(maximum_ns, elapsed);
    ++completed;
    if (tick >= ticks / 2U) {
      late.add(stats);
    }
    valid = ecology.invariants_hold(world) && events.stats().used <= events.stats().limit &&
            reactions.stats().used <= reactions.stats().limit;
  }

  unsigned active = 0;
  unsigned dormant = 0;
  for (const auto& organism : ecology.snapshot().organisms) {
    active += organism.active && !organism.dormant ? 1U : 0U;
    dormant += organism.active && organism.dormant ? 1U : 0U;
  }
  const bool retained = late.has_meaningful_activity(kind);
  std::cout << kNames[static_cast<unsigned>(kind)] << ',' << seed << ',' << completed << ','
            << (valid ? 1 : 0) << ',' << (retained ? 1 : 0) << ',' << late.grown << ',' << late.fed
            << ',' << late.consumed << ',' << late.births << ',' << late.deaths << ','
            << late.dormant << ',' << late.awakened << ',' << late.moved << ',' << late.uptake
            << ',' << late.exchanged << ',' << late.pulses << ',' << active << ',' << dormant << ','
            << ecology.state_hash() << ',' << world_hash(world) << ',' << prng.state() << ','
            << std::fixed << std::setprecision(3)
            << (completed == 0 ? 0.0 : static_cast<double>(total_ns) / completed / 1000.0) << ','
            << static_cast<double>(maximum_ns) / 1000.0 << '\n';
  std::cout.flush();
  return valid && retained && completed == ticks;
}

} // namespace

int main(int argc, char** argv) {
  std::uint64_t ticks = 20000;
  std::array<std::uint64_t, 16> seeds{
      {1, 123, 0xE5009009ULL, std::numeric_limits<std::uint64_t>::max()}};
  unsigned seed_count = 4;
  unsigned selected_scene = static_cast<unsigned>(kNames.size());
  bool custom_seeds = false;
  for (int index = 1; index < argc; ++index) {
    if (std::strcmp(argv[index], "--scene") == 0 && index + 1 < argc) {
      selected_scene = static_cast<unsigned>(kNames.size());
      const char* name = argv[++index];
      for (unsigned kind = 0; kind < kNames.size(); ++kind) {
        if (std::strcmp(name, kNames[kind]) == 0) {
          selected_scene = kind;
        }
      }
      if (selected_scene == kNames.size()) {
        std::cerr << "Unknown ecology scene: " << name << '\n';
        return 2;
      }
      continue;
    }
    const bool is_ticks = std::strcmp(argv[index], "--ticks") == 0;
    const bool is_seed = std::strcmp(argv[index], "--seed") == 0;
    std::uint64_t value = 0;
    if ((!is_ticks && !is_seed) || index + 1 >= argc || !parse_u64(argv[++index], value)) {
      std::cerr << "Usage: qualify_ecology [--ticks 20000..5000000] [--seed DECIMAL]... "
                   "[--scene NAME]\n";
      return 2;
    }
    if (is_ticks) {
      if (value < 20000 || value > 5000000) {
        std::cerr << "Tick count must be between 20000 and 5000000.\n";
        return 2;
      }
      ticks = value;
    } else {
      if (!custom_seeds) {
        seed_count = 0;
        custom_seeds = true;
      }
      if (seed_count == seeds.size()) {
        std::cerr << "At most 16 seeds may be supplied.\n";
        return 2;
      }
      seeds[seed_count++] = value;
    }
  }

  const unsigned scene_count = selected_scene == kNames.size() ? 8U : 1U;
  std::cerr << "Shared-core ecology sweep: " << seed_count << " seeds x " << scene_count
            << " scenes x " << ticks << " ticks; late activity window starts at " << ticks / 2U
            << ".\n"
            << "Schema " << kEcologySceneSchemaVersion << ", EcologyScene " << sizeof(EcologyScene)
            << " bytes, World " << sizeof(World) << " bytes. Timings are host-only and exclude "
            << "invariant checks and CSV output; maximum includes host scheduling interruptions.\n";
  std::cout << "scene,seed,ticks,valid,late_active,late_grown,late_fed,late_consumed,late_births,"
               "late_deaths,late_dormant,late_awakened,late_moved,late_uptake,late_exchanged,"
               "late_pulses,final_live_agents,final_dormant_agents,ecology_hash,world_hash,"
               "prng_state,mean_host_step_us,max_host_step_us\n";
  bool passed = true;
  for (unsigned seed_index = 0; seed_index < seed_count; ++seed_index) {
    const unsigned first_scene = selected_scene == kNames.size() ? 0U : selected_scene;
    for (unsigned kind = first_scene; kind < first_scene + scene_count; ++kind) {
      passed = run(static_cast<EcologyKind>(kind), seeds[seed_index], ticks) && passed;
    }
  }
  return passed ? 0 : 1;
}
