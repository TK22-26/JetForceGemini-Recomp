#pragma once
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
namespace jfg {
enum class ShadowQuality { original, enhanced };
inline std::atomic<ShadowQuality>& shadow_quality_preference() {
  static std::atomic<ShadowQuality> value{ShadowQuality::original};return value;
}
inline void configure_shadow_quality(ShadowQuality value) noexcept {
  shadow_quality_preference().store(value,std::memory_order_relaxed);
}
// Frames on which Enhanced omitted an identified shadow receiver it could not
// resolve. Enhanced never draws the original shadow pipeline, so such a
// receiver has no shadow for that frame. Written by the RT64 render thread;
// reported by the shell.
inline std::atomic<unsigned long long>& enhanced_shadow_suppressed_frames() {
  static std::atomic<unsigned long long> value{0};return value;
}
// Qualification stops on unresolved Enhanced geometry. Traced runs default to
// that hard stop; JFG_DIAGNOSTIC_ENHANCED_SHADOWS_STRICT=1 or 0 forces it on
// or off (0 lets a traced Play session measure suppressed receivers).
inline int enhanced_shadows_strict_override() {
  static const int value = [] {
#if defined(_MSC_VER)
    char* text = nullptr; std::size_t size = 0;
    (void)_dupenv_s(&text, &size, "JFG_DIAGNOSTIC_ENHANCED_SHADOWS_STRICT");
    const int result = text && text[0] && !text[1] ? (text[0] == '1' ? 1 : text[0] == '0' ? 0 : -1) : -1;
    std::free(text);
    return result;
#else
    const char* text = std::getenv("JFG_DIAGNOSTIC_ENHANCED_SHADOWS_STRICT");
    return text && text[0] && !text[1] ? (text[0] == '1' ? 1 : text[0] == '0' ? 0 : -1) : -1;
#endif
  }();
  return value;
}
inline bool enhanced_shadows_strict(bool traced) {
  const int value = enhanced_shadows_strict_override();
  return value < 0 ? traced : value == 1;
}
inline std::string serialize_shadow_quality(ShadowQuality value) {
  return std::string("version=1\nshadow_quality=")+(value==ShadowQuality::enhanced?"enhanced\n":"original\n");
}
inline std::optional<ShadowQuality> parse_shadow_quality(std::string_view text) {
  if(text.size()>1024)return std::nullopt;
  unsigned seen=0;ShadowQuality result=ShadowQuality::original;
  while(!text.empty()) {
    const auto end=text.find('\n');auto line=text.substr(0,end);
    text=end==std::string_view::npos?std::string_view{}:text.substr(end+1);
    if(!line.empty() && line.back()=='\r')line.remove_suffix(1);
    if(line.empty())continue;
    if(line=="version=1") {if(seen&1)return std::nullopt;seen|=1;}
    else if(line=="shadow_quality=original" || line=="shadow_quality=enhanced") {
      if(seen&2)return std::nullopt;
      seen|=2;
      result=line=="shadow_quality=enhanced"?ShadowQuality::enhanced:ShadowQuality::original;
    } else return std::nullopt;
  }
  return seen==3?std::optional<ShadowQuality>(result):std::nullopt;
}
inline std::optional<ShadowQuality> load_shadow_quality(const std::filesystem::path& profile) {
  if(profile.empty())return ShadowQuality::original;
  const auto path=profile/"shadows.ini";std::error_code ec;
  const bool exists=std::filesystem::exists(path,ec);
  if(ec)return std::nullopt;
  if(!exists)return ShadowQuality::original;
  std::ifstream file(path,std::ios::binary|std::ios::ate);
  if(!file || file.tellg()<0 || file.tellg()>1024)return std::nullopt;
  const auto size=static_cast<std::size_t>(file.tellg());file.seekg(0);
  std::string text(size,'\0');
  if(size&&!file.read(text.data(),static_cast<std::streamsize>(size)))return std::nullopt;
  return parse_shadow_quality(text);
}
}
