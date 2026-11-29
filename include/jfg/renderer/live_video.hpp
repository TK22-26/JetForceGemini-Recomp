#pragma once

#include "video_settings.hpp"
#include <cstdint>

namespace jfg::live_video {
// Window messages between the launcher and its own render child. All data
// travels by value, including when the child lives in another process.
inline constexpr unsigned request_message = 0x8000 + 74;
inline constexpr unsigned applied_message = 0x8000 + 75;
inline constexpr unsigned restored_message = 0x8000 + 76;
inline constexpr wchar_t capability[] = L"JfgLiveVideoV1";
inline constexpr wchar_t applied[] = L"JfgAppliedVideoV1";
inline constexpr wchar_t backend[] = L"JfgActiveGraphicsApiV1";

inline std::uint32_t pack(const VideoSettings& v, unsigned sequence) noexcept {
  return (sequence & 0x7fffU) << 17 | unsigned(v.graphics_api) << 15 |
      unsigned(v.blur) << 13 | unsigned(v.vsync) << 12 |
      unsigned(v.mode) << 10 | v.fps;
}
inline std::optional<VideoSettings> unpack(std::uintptr_t value) noexcept {
  if (value > UINT32_MAX) return std::nullopt;
  VideoSettings v;
  v.fps = value & 1023U;
  v.mode = FrameRateMode((value >> 10) & 3U);
  v.vsync = ((value >> 12) & 1U) != 0;
  v.blur = BlurMode((value >> 13) & 3U);
  v.graphics_api = GraphicsApi((value >> 15) & 3U);
  return valid_video_settings(v) ? std::optional(v) : std::nullopt;
}
} // namespace jfg::live_video
