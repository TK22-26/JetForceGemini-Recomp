#pragma once
#include "jfg/runtime/guest_memory_view.hpp"
#include "jfg/renderer/vi_presentation.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace jfg {
// frontDrawObj slots 27..36 are the original sliding panels and complete
// bezels. Each page supplies its own artwork in those slots. The palette,
// badges, labels, and selectable objects have independent draw calls.
class WidescreenPauseFrame {
public:
  static constexpr bool draws_frame(std::uint32_t slot) noexcept {
    return slot >= 27U && slot <= 36U;
  }

  WidescreenPauseFrame(GuestMemory& memory, std::uint32_t view_projection,
                       std::uint32_t display_flags, bool enabled)
      : memory_(memory) {
    if (!enabled || jfg::game_display_canvas(display_flags).height != 180U ||
        !memory.valid(view_projection, 64U)) return;
    // camPushModelMtx multiplies the model by this combined view/projection.
    // Expand clip-space X alone while this frame object emits its matrices.
    // A 1/32 overscan covers the exposed outer texels at both raster edges.
    std::array<std::uint32_t, 4> widened{};
    for (std::size_t row = 0; row < widened.size(); ++row) {
      original_[row] = memory.u32(view_projection + std::uint32_t(row * 16U));
      const float value = std::bit_cast<float>(original_[row]);
      if (!std::isfinite(value) || std::abs(value) > 32768.0f) return;
      widened[row] = std::bit_cast<std::uint32_t>(value * (33.0f / 32.0f));
    }
    address_ = view_projection;
    write(widened);
  }
  WidescreenPauseFrame(const WidescreenPauseFrame&) = delete;
  WidescreenPauseFrame& operator=(const WidescreenPauseFrame&) = delete;
  ~WidescreenPauseFrame() { if (address_) write(original_); }

private:
  void write(const std::array<std::uint32_t, 4>& column) noexcept {
    for (std::size_t row = 0; row < column.size(); ++row)
      memory_.put32(address_ + std::uint32_t(row * 16U), column[row]);
  }
  GuestMemory& memory_;
  std::array<std::uint32_t, 4> original_{};
  std::uint32_t address_{};
};
} // namespace jfg
