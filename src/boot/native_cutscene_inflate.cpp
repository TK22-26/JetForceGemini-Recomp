#include "jfg/boot/native_cutscene_inflate.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

extern "C" {
#include "recomp.h"
}

namespace jfg::boot {
namespace {
constexpr std::uint64_t kRamBase = 0xffffffff80000000ULL;
constexpr std::size_t kRamSize = 4 * 1024 * 1024;
constexpr std::size_t kPageSize = 4096;
struct Rejected { const char* reason; };

// Stage only pages the decoder writes. Input and output may overlap, as they
// do in the original asset heap. Commit publishes exactly the written bytes.
struct Page {
    std::array<std::uint8_t, kPageSize> bytes;
    std::array<std::uint64_t, kPageSize / 64> written;
    std::size_t index;
};
using Pages = std::array<std::unique_ptr<Page>, kRamSize / kPageSize>;

class Transaction {
public:
    Transaction(std::uint8_t* ram, Pages& pages, std::uint64_t output, std::uint32_t size)
        : ram_(ram), pages_(pages), output_(output), size_(size), budget_(65536U + 64U * size) {}

    void step() {
        if (!budget_--) throw Rejected{"decode-work-limit"};
    }

    void block_type(std::uint64_t type) const {
        if (type > 2) throw Rejected{"unknown-block-type"};
    }

    void output_byte(std::uint64_t base, std::uint64_t offset, std::int8_t value) {
        if (base + offset != output_ + produced_ || produced_ == size_)
            throw Rejected{"unexpected-output-write"};
        write<std::int8_t>(base, offset, value);
        ++produced_;
    }

    std::uint32_t produced() const noexcept { return produced_; }

    template <typename T>
    T read(std::uint64_t base, std::uint64_t offset) const {
        const auto pos = address<T>(base + offset);
        const auto slot = slots_[pos / kPageSize];
        const auto* src = slot ? &pages_[slot - 1]->bytes[pos % kPageSize] : ram_ + pos;
        T value;
        std::memcpy(&value, src, sizeof(value));
        return value;
    }

    template <typename T>
    void write(std::uint64_t base, std::uint64_t offset, T value) {
        const auto pos = address<T>(base + offset);
        const auto index = pos / kPageSize;
        auto& slot = slots_[index];
        if (!slot) {
            // At most one slot per physical RAM page. Newly encountered valid
            // assets can use the whole guest heap without a size-class allowlist.
            auto& storage = pages_[used_];
            if (!storage) storage.reset(new (std::nothrow) Page);
            if (!storage) throw Rejected{"host-memory"};
            auto& page = *storage;
            page.index = index;
            page.written.fill(0);
            std::memcpy(page.bytes.data(), ram_ + index * kPageSize, kPageSize);
            slot = static_cast<std::uint16_t>(++used_);
        }
        auto& page = *pages_[slot - 1];
        const auto within = pos % kPageSize;
        std::memcpy(&page.bytes[within], &value, sizeof(value));
        page.written[within / 64] |= ((1ULL << sizeof(value)) - 1) << (within % 64);
    }

    void clear_word_left(std::uint64_t addr) {
        const auto aligned = addr & ~3ULL;
        const auto mask = ~(0xffffffffU >> ((addr & 3U) * 8U));
        write<std::uint32_t>(aligned, 0, read<std::uint32_t>(aligned, 0) & mask);
    }

    void commit() const noexcept {
        for (std::size_t i = 0; i < used_; ++i) {
            const auto& page = *pages_[i];
            auto* dst = ram_ + page.index * kPageSize;
            for (std::size_t word = 0; word < page.written.size(); ++word) {
                auto bits = page.written[word];
                while (bits) {
                    const auto offset = word * 64 + std::countr_zero(bits);
                    dst[offset] = page.bytes[offset];
                    bits &= bits - 1;
                }
            }
        }
    }

private:
    template <typename T>
    static std::size_t address(std::uint64_t addr) {
        const auto pos = addr - kRamBase;
        if (pos >= kRamSize || (pos & (sizeof(T) - 1)) != 0) throw Rejected{"invalid-guest-address"};
        return static_cast<std::size_t>(pos) ^ (4 - sizeof(T));
    }

    std::uint8_t* ram_;
    Pages& pages_;
    std::array<std::uint16_t, kRamSize / kPageSize> slots_{};
    std::size_t used_ = 0;
    std::uint64_t output_;
    std::uint32_t size_;
    std::uint32_t produced_ = 0;
    std::uint32_t budget_;
};

#pragma warning(push, 0)
#include JFG_NATIVE_CUTSCENE_INFLATE_BODY
#pragma warning(pop)
} // namespace

CutsceneInflateResult native_cutscene_inflate_try(std::uint8_t* ram, recomp_context* cpu) noexcept {
    if (!ram || !cpu || cpu->r0) return {"invalid-guest-context", 0, 0};
    const auto input = cpu->r4 - kRamBase;
    const auto output = cpu->r5 - kRamBase;
    if (input > kRamSize - 6 || output >= kRamSize) return {"invalid-asset-address", 0, 0};
    std::uint32_t size = 0;
    for (unsigned i = 0; i < 4; ++i)
        size |= static_cast<std::uint32_t>(ram[(input + i) ^ 3U]) << (i * 8U);
    if (size > kRamSize - output) return {"declared-size-out-of-range", size, 0};

    static thread_local Pages pages;
    Transaction transaction(ram, pages, cpu->r5, size);
    auto working = *cpu;
    try {
        uncompress_core(transaction, &working);
    } catch (const Rejected& error) {
        return {error.reason, size, transaction.produced()};
    }
    if (transaction.produced() != size) return {"output-length-mismatch", size, transaction.produced()};
    transaction.commit();
    *cpu = working;
    return {nullptr, size, size};
}
} // namespace jfg::boot
