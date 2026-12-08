#pragma once

#include <cstdint>
#include <limits>

namespace espsand::runtime {

struct DeadlineResult {
  bool due = false;
  std::uint64_t skipped = 0;
};

// Phase-preserving bounded scheduling: at most one due action, even after a long stall. Never
// runs a simulation catch-up backlog; skipped periods remain visible for diagnostics.
class PeriodicDeadline {
public:
  explicit PeriodicDeadline(std::uint64_t period_us) noexcept
      : period_us_(period_us == 0U ? 1U : period_us) {}

  void reset(std::uint64_t now_us, bool immediate = true) noexcept {
    next_us_ = now_us;
    armed_ = true;
    if (!immediate) {
      advance(1U);
    }
  }

  DeadlineResult poll(std::uint64_t now_us) noexcept {
    if (!armed_ || now_us < next_us_) {
      return {};
    }
    const std::uint64_t skipped = (now_us - next_us_) / period_us_;
    if (skipped == std::numeric_limits<std::uint64_t>::max()) {
      armed_ = false;
    } else {
      advance(skipped + 1U);
    }
    return {true, skipped};
  }

  std::uint64_t next_us() const noexcept {
    return next_us_;
  }

private:
  void advance(std::uint64_t count) noexcept {
    const auto remaining = std::numeric_limits<std::uint64_t>::max() - next_us_;
    if (count > remaining / period_us_) {
      armed_ = false;
      return;
    }
    next_us_ += count * period_us_;
  }

  std::uint64_t period_us_ = 1;
  std::uint64_t next_us_ = 0;
  bool armed_ = false;
};

} // namespace espsand::runtime
