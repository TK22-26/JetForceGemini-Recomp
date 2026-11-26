#pragma once
#include <cstdint>

struct recomp_context;

namespace jfg::boot {
struct CutsceneInflateResult {
    const char* rejection;
    std::uint32_t declared;
    std::uint32_t produced;
    explicit operator bool() const noexcept { return rejection == nullptr; }
};

// Execute one bounded asset decode. A rejected call leaves RAM and CPU untouched.
CutsceneInflateResult native_cutscene_inflate_try(std::uint8_t* ram, recomp_context* cpu) noexcept;
}
