#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

// Each admitted iteration executes the original generated operations. All
// fetches and accesses must hit the cache, with no device deadline in between.
namespace jfg::boot {
inline unsigned account_cached_integer_loop(JfgOriginalTimingFast& state, const recomp_context& cpu,
    unsigned pc, unsigned instructions, unsigned last_word,
    std::uint64_t base, unsigned stride, std::uint64_t iterations,
    const unsigned* accesses, unsigned access_count) {
    if (!state.play_mode || state.diagnostic_host_clock || !state.execution_fast_profile_ready ||
        state.guest_eret_boundary || state.execution_fast_revision != *state.io_revision ||
        ((cpu.status_reg & 7U) == 1U && (state.execution_fast_pending & cpu.status_reg & 0xff00U)) ||
        !accesses || !access_count || access_count > 20 ||
        !iterations || iterations > INT32_MAX || instructions < 5 || instructions > 64 ||
        !stride || stride > 16 || (stride & (stride - 1)) || (pc & 3U) ||
        !jfg_native_timing_span_ram(base, 1) ||
        (pc >> 20) != ((pc + (instructions - 1) * 4) >> 20))
        return 0;

    const auto translated = jfg_clock_translate(&state, state.rdram, pc, nullptr);
    const bool overlay = pc >= 0x100000U && pc < 0x10000000U;
    const unsigned physical = translated & 0x1fffffffU;
    if ((overlay && translated < 0x80000000U) || (physical & 3U) ||
        std::uint64_t{physical} + instructions * 4 > state.timing_rdram_size)
        return 0;
    for (unsigned line = physical & ~31U; line <= physical + (instructions - 1) * 4; line += 32) {
        const auto& cache = state.instruction_cache[(line >> 5) & 511U];
        if (!cache.valid || cache.tag != (line & ~0xfffU)) return 0;
    }

    unsigned count = static_cast<unsigned>(iterations);
    unsigned dirty_lines[20]{}, writes = 0, min_write = UINT32_MAX, max_write = 0;
    for (unsigned i = 0; i < access_count; ++i) {
        const auto descriptor = accesses[i];
        const unsigned width = descriptor & 15U;
        const auto address = base + static_cast<std::int16_t>(descriptor >> 16);
        if ((descriptor & 0xffe0U) || !jfg_native_timing_span_ram(address, width) || stride % width)
            return 0;
        const auto offset = static_cast<unsigned>(address) & 0x1fffffffU;
        if (std::uint64_t{offset} + width > state.timing_rdram_size) return 0;
        const auto index = (offset >> 4) & 511U;
        const auto& cache = state.data_cache[index];
        if (!cache.valid || cache.tag != (offset & ~0xfffU)) return 0;
        const unsigned bytes = (std::min)(16U - (offset & 15U), state.timing_rdram_size - offset);
        count = (std::min)(count, (bytes - width) / stride + 1);
        if (descriptor & 16U) {
            dirty_lines[writes++] = index;
            min_write = (std::min)(min_write, offset);
            max_write = (std::max)(max_write, offset + width);
        }
    }
    const unsigned cost = instructions + access_count;
    if (state.execution_fast_deadline <= state.cpu_count) return 0;
    const auto remaining = state.execution_fast_deadline - state.cpu_count;
    if ((count * cost + state.diagnostic_cpu_half_tick) / 2 >= remaining) {
        count = static_cast<unsigned>((2 * remaining - 1 - state.diagnostic_cpu_half_tick) / cost);
        if (!count) return 0;
    }
    // A RAM store can rewrite an overlay's address. The original per-instruction
    // translator must see that immediately. Reject a conservative bounding range.
    if (writes) {
        max_write += (count - 1) * stride;
        const auto intersects = [&](std::uint64_t start, std::uint64_t bytes) {
            return min_write < start + bytes && start < max_write;
        };
        if (intersects(physical, instructions * 4)) return 0;
        if (overlay) {
            unsigned table;
            std::memcpy(&table, state.rdram + state.timing_table_pointer, sizeof(table));
            const auto slot = std::uint64_t{table - 0x80000000U} +
                              std::uint64_t{pc >> 20} * state.timing_record_size;
            if (intersects(state.timing_table_pointer, 4) || intersects(slot, 4)) return 0;
        }
    }

    for (unsigned i = 0; i < writes; ++i) state.data_cache[dirty_lines[i]].dirty = 1;
    const unsigned executed = count * instructions, cycles = count * cost;
    auto* counters = state.cache_counters;
    counters[0] += executed;
    counters[1] += executed;
    counters[3] += count * (access_count - writes);
    counters[4] += count * writes;
    counters[5] += count * access_count;
    counters[10] += cycles;
    const auto ticks = cycles + state.diagnostic_cpu_half_tick;
    state.cpu_count += ticks / 2;
    state.diagnostic_cpu_half_tick = ticks % 2;
    state.observed_guest_instructions += executed;
    state.execution_fast_hits += executed;
    *state.io_guest_count = state.cpu_count;
    state.guest_last_pc = pc + (instructions - 1) * 4;
    state.guest_last_word = last_word;
    state.guest_previous_branch = false;
    state.guest_previous_delay = true;
    return count;
}
} // namespace jfg::boot
