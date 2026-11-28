#pragma once
// Include after the selected runtime timing header. Private generated builds
// provide their own copy of the same timing ABI.

namespace jfg::boot {
// A contiguous span within one physical I-cache line has at most one refill.
// All validation precedes the first counter or cache write so a fallback can
// replay the original per-instruction hooks, including unresolved overlays.
inline bool account_register_fetches(JfgOriginalTimingFast& s, const recomp_context& cpu,
                                     unsigned pc, unsigned count, unsigned last_word) {
  if (!s.play_mode || s.diagnostic_host_clock || !s.execution_fast_profile_ready ||
      s.guest_eret_boundary || s.execution_fast_revision != *s.io_revision ||
      ((cpu.status_reg & 7U) == 1U && (s.execution_fast_pending & cpu.status_reg & 0xff00U)) ||
      count < 4 || count > 8 || (pc & 3U) || (pc & 31U) + 4U * count > 32U)
    return false;
  const unsigned address = jfg_clock_translate(&s, s.rdram, pc, nullptr);
  if (pc >= 0x100000U && pc < 0x10000000U &&
      (address < 0x80000000U || uint64_t{address - 0x80000000U} + 4U * count > s.timing_rdram_size))
    return false;
  if ((address & 31U) + 4U * count > 32U) return false;
  const unsigned physical = address & 0x1fffffffU;
  const unsigned tag = physical & ~0xfffU;
  auto& line = s.instruction_cache[(physical >> 5) & 511U];
  const bool miss = !line.valid || line.tag != tag;
  const unsigned cycles = count + (miss ? 47U : 0U);
  const auto ticks = cycles + s.diagnostic_cpu_half_tick;
  if (s.execution_fast_deadline <= s.cpu_count ||
      s.execution_fast_deadline - s.cpu_count <= ticks / 2U)
    return false;
  s.cache_counters[0] += count;
  s.cache_counters[1] += count - unsigned(miss);
  if (miss) {
    ++s.cache_counters[2];
    if (auto* bank = jfg_clock_bank(&s, physical)) ++bank->instruction_fill;
    line.valid = 1;
    line.tag = tag;
  }
  s.cache_counters[10] += cycles;
  s.cpu_count += ticks / 2U;
  s.diagnostic_cpu_half_tick = ticks % 2U;
  s.observed_guest_instructions += count;
  s.execution_fast_hits += count;
  *s.io_guest_count = s.cpu_count;
  s.guest_last_pc = pc + 4U * (count - 1);
  s.guest_last_word = last_word;
  s.guest_previous_branch = s.guest_previous_delay = false;
  return true;
}
} // namespace jfg::boot
