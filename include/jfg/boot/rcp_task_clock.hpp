#pragma once
#include <cstdint>

namespace jfg::boot {
// The RCP runs at 62.5 MHz. CP0 Count advances at 46.875 MHz.
// Round deadlines up so a completion can never precede the device cycle.
constexpr std::uint64_t rsp_to_count(std::uint64_t cycles) {
  return cycles / 4 * 3 + (cycles % 4 * 3 + 3) / 4;
}
constexpr std::uint64_t count_to_rsp(std::uint64_t ticks) {
  return ticks / 3 * 4 + (ticks % 3 * 4) / 3;
}
} // namespace jfg::boot
