#pragma once

#include <cstdint>
#include <cstring>

// Included after the recompilation ABI and its cached-RDRAM address predicate.
namespace jfg::boot {
enum class PoolSearch { best_fit, address };

// Resolve the read-only prefix of the game's 20-byte slot list. The generated
// code processes the last or matching slot, makes the allocation/free calls
// and owns every write. A rejected prefix leaves the entire context untouched.
inline bool cutscene_pool_query(const std::uint8_t* ram, unsigned ram_size,
        recomp_context& cpu, PoolSearch search, std::uint64_t header) noexcept {
    constexpr unsigned slot_size = 20;
    if (!ram || ram_size < 12 || !jfg_native_timing_span_ram(header, 4)) return false;
    const auto header_offset = static_cast<unsigned>(header) & 0x1fffffffU;
    if (header_offset > ram_size - 12) return false;

    const auto word = [ram](unsigned address) {
        std::int32_t value;
        std::memcpy(&value, ram + address, sizeof(value));
        return value;
    };
    const auto half = [ram](unsigned address) {
        std::int16_t value;
        std::memcpy(&value, ram + (address ^ 2U), sizeof(value));
        return value;
    };
    const auto extend = [](std::int32_t value) {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(value));
    };

    const bool release = search == PoolSearch::address;
    const auto capacity = word(header_offset);
    const auto active = word(header_offset + 4);
    const auto table = release ? cpu.r3 : cpu.r8;
    if (capacity <= 0 || capacity > 32768 || active < 1 || active > capacity ||
        !jfg_native_timing_span_ram(table, 4) || extend(word(header_offset + 8)) != table ||
        (release ? cpu.r6 : cpu.r9) != slot_size || cpu.r7 != UINT64_MAX ||
        (release ? cpu.r5 : cpu.r4) != 0) return false;
    if (!release && (cpu.r6 != INT32_MAX || cpu.r16 != UINT64_MAX ||
                     static_cast<std::int64_t>(cpu.r17) <= 0)) return false;
    const unsigned origin = static_cast<unsigned>(table) & 0x1fffffffU;
    if (std::uint64_t{origin} + std::uint64_t(capacity) * slot_size > ram_size) return false;

    unsigned index = 0, previous = 0;
    std::int32_t previous_field = 0;
    auto best_size = cpu.r6, best_index = cpu.r16, comparison = cpu.r1, last_size = cpu.r3;
    for (int visited = 0; visited < active; ++visited) {
        const unsigned entry = origin + index * slot_size;
        const auto field = release ? word(entry) : half(entry + 8);
        const auto next = half(entry + 12);
        if (next < -1 || next >= capacity) return false;
        if (next == -1 || (release && extend(field) == cpu.r4)) {
            if (!visited) return false;
            cpu.hi = 0;
            cpu.lo = previous * slot_size;
            cpu.r2 = table + cpu.lo;
            if (release) {
                cpu.r15 = cpu.lo;
                cpu.r24 = extend(previous_field);
                cpu.r5 = index;
            } else {
                cpu.r14 = cpu.lo;
                cpu.r15 = extend(previous_field);
                cpu.r5 = cpu.r2;
                cpu.r4 = index;
                cpu.r6 = best_size;
                cpu.r16 = best_index;
                cpu.r1 = comparison;
                cpu.r3 = last_size;
            }
            return true;
        }
        if (!release && field == 0) {
            const auto bytes = word(entry + 4);
            if (bytes < 0) return false;
            last_size = extend(bytes);
            // The strict comparison retains the first slot on equal sizes.
            // It also executes in the delay slot when the request is too large.
            comparison = bytes < static_cast<std::int64_t>(best_size);
            if (bytes >= static_cast<std::int64_t>(cpu.r17) && comparison) {
                best_size = bytes;
                best_index = index;
            }
        }
        previous = index;
        previous_field = field;
        index = static_cast<unsigned>(next);
    }
    return false; // No terminal slot within the pool's declared active count.
}
}
