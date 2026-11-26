#include "jfg/boot/native_cutscene_inflate.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>

extern "C" {
#include "recomp.h"
}

#include JFG_CUTSCENE_TEST_DESCRIPTOR

namespace {
auto linked_sections = [] {
    const auto& sections = jfg::game::linked::sections;
    std::array<std::int32_t, jfg::game::linked::sections.size()> addresses{};
    for (std::size_t i = 0; i < sections.size(); ++i)
        addresses[i] = std::bit_cast<std::int32_t>(sections[i].linked_address);
    return addresses;
}();
}
extern "C" {
std::int32_t* section_addresses = linked_sections.data();
}

namespace {
constexpr std::uint64_t kBase = 0xffffffff80000000ULL;
constexpr unsigned kInput = 0x180000;
// Keep the synthetic heap clear of the game decoder globals and guest stack.
constexpr unsigned kOutput = 0x220000;
using Bytes = std::vector<std::uint8_t>;

// A synthetic RZIP header followed by raw DEFLATE stored blocks.
Bytes stored_stream(const Bytes& data) {
    const auto size = static_cast<std::uint32_t>(data.size());
    Bytes result = {static_cast<std::uint8_t>(size), static_cast<std::uint8_t>(size >> 8),
                    static_cast<std::uint8_t>(size >> 16), static_cast<std::uint8_t>(size >> 24), 0};
    std::size_t offset = 0;
    do {
        const auto count = std::min<std::size_t>(data.size() - offset, 65535);
        const auto len = static_cast<std::uint16_t>(count);
        const auto inverse = static_cast<std::uint16_t>(~len);
        result.push_back(offset + count == data.size() ? 1 : 0);
        result.push_back(static_cast<std::uint8_t>(len));
        result.push_back(static_cast<std::uint8_t>(len >> 8));
        result.push_back(static_cast<std::uint8_t>(inverse));
        result.push_back(static_cast<std::uint8_t>(inverse >> 8));
        result.insert(result.end(), data.begin() + offset, data.begin() + offset + count);
        offset += count;
    } while (offset < data.size());
    return result;
}

bool check(const Bytes& stream, const Bytes& output, unsigned destination, std::string_view rejection = {}) {
    Bytes ram(4 * 1024 * 1024);
    for (std::size_t i = 0; i < stream.size(); ++i) ram[(kInput + i) ^ 3U] = stream[i];
    const auto original = ram;
    recomp_context cpu{};
    cpu.r4 = kBase + kInput;
    cpu.r5 = kBase + destination;
    cpu.r29 = kBase + 0x3f7000;
    cpu.r31 = kBase + 0x10000;
    const auto saved = cpu;
    const auto result = jfg::boot::native_cutscene_inflate_try(ram.data(), &cpu);
    if (!rejection.empty()) {
        return !result && rejection == result.rejection && ram == original &&
               std::memcmp(&cpu, &saved, sizeof(cpu)) == 0;
    }
    if (!result || result.produced != output.size() || cpu.r2 != saved.r5) {
        std::fprintf(stderr, "decode %s, declared %u, produced %u, expected %zu, returned %llx\n",
                     result.rejection ? result.rejection : "completed", result.declared, result.produced,
                     output.size(), static_cast<unsigned long long>(cpu.r2));
        return false;
    }
    for (std::size_t i = 0; i < output.size(); ++i)
        if (ram[(destination + i) ^ 3U] != output[i]) {
            std::fprintf(stderr, "first different output byte at guest offset %zx\n", destination + i);
            return false;
        }
    return true;
}
} // namespace

int main() {
    Bytes large(300 * 1024);
    for (std::size_t i = 0; i < large.size(); ++i) large[i] = static_cast<std::uint8_t>(i * 17);
    if (!check(stored_stream(large), large, kOutput)) return 1;
    if (!check(stored_stream({}), {}, kOutput)) return 2;
    const Bytes small = {0x82, 0x10, 0xa3, 0x54, 0x19};
    if (!check(stored_stream(small), small, kInput - 4)) return 3;
    auto malformed = stored_stream(small);
    malformed[5] = 7;  // Final block with reserved BTYPE.
    if (!check(malformed, {}, kOutput, "unknown-block-type")) return 4;
    malformed = stored_stream(small);
    malformed[5] = 0;  // Reject after a valid first block has already written output.
    malformed.push_back(7);
    if (!check(malformed, {}, kOutput, "unknown-block-type")) return 5;
    malformed = stored_stream(small);
    --malformed[0];
    if (!check(malformed, {}, kOutput, "unexpected-output-write")) return 6;
    malformed[0] += 2;
    if (!check(malformed, {}, kOutput, "output-length-mismatch")) return 7;
    auto inner_empty = stored_stream(small);
    inner_empty.insert(inner_empty.begin() + 5, {0, 0, 0, 0xff, 0xff});
    if (!check(inner_empty, small, kOutput)) return 8;
    auto trailing_empty = stored_stream(small);
    trailing_empty[5] = 0;
    trailing_empty.insert(trailing_empty.end(), {1, 0, 0, 0xff, 0xff});
    if (!check(trailing_empty, small, kOutput)) return 9;
    std::puts("Nine asset decode and atomic rejection cases passed");
}
