#pragma once
#include "jfg/renderer/presentation_identity.hpp"
#include <cstring>

namespace jfg {
// The cinematic can hand the moving hull to another animship actor. The old
// actor remains alive and its custom thruster callback ignores the hidden bit.
// Present an empty cone list during that callback, preserving its RSP cleanup.
class HiddenShipThrusters {
public:
  HiddenShipThrusters() = default;
  HiddenShipThrusters(const HiddenShipThrusters&) = delete;
  HiddenShipThrusters& operator=(const HiddenShipThrusters&) = delete;
  ~HiddenShipThrusters() { restore(); }

  bool hide(const RendererGameLayout& layout, std::span<std::uint8_t> bytes,
            std::uint32_t actor, std::span<const std::uint8_t> callback) {
    // Module 73 has four entries. These original instructions identify the
    // draw ABI in USA, PAL and JP (variant, model list and cone list from a2).
    const auto word = [&](unsigned at) {
      return std::uint32_t(callback[at]) << 24 | std::uint32_t(callback[at+1]) << 16 |
             std::uint32_t(callback[at+2]) << 8 | std::uint32_t(callback[at+3]);
    };
    if (callback.size() < 0x50 || word(0) != 0x27BDFE88 || word(0x30) != 0x80CF003A ||
        word(0x34) != 0x8CCE006C || word(0x44) != 0x8CD00068 || word(0x4C) != 0x00C0B025)
      return false;
    const PresentationGuestView ram(bytes);
    if ((actor & 3U) || !ram.valid(actor, 0xA4U) || ram.u16(actor + layout.actor_type) != 95U ||
        !(ram.u16(actor + layout.actor_flags) & 0x0400U)) return false;
    const auto list = ram.u32(actor + layout.actor_control);
    if ((list & 3U) || !ram.valid(list, 12U)) return false;
    original_ = ram.u32(list);
    if (!original_ || (original_ & 3U) || !ram.valid(original_, 0x28U)) return false;
    first_ = bytes.data() + PresentationGuestView::physical(list);
    std::memset(first_, 0, sizeof(original_));
    return true;
  }
  void restore() noexcept {
    if (!first_) return;
    std::memcpy(first_, &original_, sizeof(original_));
    first_ = nullptr;
  }
private:
  std::uint8_t* first_ = nullptr;
  std::uint32_t original_ = 0;
};
} // namespace jfg
