#pragma once
#include <atomic>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace jfg {
// Each game process samples the requested profile preference at update/task boundaries.
inline std::atomic<bool> original_bug_fixes_requested{true};
inline constexpr unsigned original_bug_fixes_message = 0x8000 + 77;
inline constexpr auto original_bug_fixes_file = L"original-bug-fixes.ini";

inline constexpr std::string_view serialize_original_bug_fixes(bool enabled) {
  return enabled ? "version=1\nfix_native_bugs=1\n" : "version=1\nfix_native_bugs=0\n";
}

inline std::optional<bool> load_original_bug_fixes(const std::filesystem::path& profile) {
  if (profile.empty()) return true;
  const auto path = profile / original_bug_fixes_file;
  std::error_code error;
  if (!std::filesystem::exists(path, error)) return error ? std::nullopt : std::optional{true};
  std::ifstream input(path, std::ios::binary | std::ios::ate);
  if (!input || input.tellg() < 0 || input.tellg() > 1024) return std::nullopt;
  input.seekg(0);
  std::string line;
  bool version = false;
  std::optional<bool> enabled;
  while (std::getline(input, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    if (!version && line == "version=1") version = true;
    else if (!enabled.has_value() && (line == "fix_native_bugs=1" || line == "fix_native_bugs=0"))
      enabled = line.back() == '1';
    else return std::nullopt;
  }
  return version && !input.bad() ? std::optional{enabled.value_or(true)} : std::nullopt;
}
} // namespace jfg
