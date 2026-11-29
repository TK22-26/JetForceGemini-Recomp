#pragma once
#if defined(_WIN32)
#include "jfg/runtime/support_snapshot.hpp"
#include "jfg/runtime/support_log.hpp"
#include <werapi.h>
#include <cstdint>
#include <cwchar>
#include <iterator>

namespace jfg {
// Crash capture without a debugger (DIAG-FASTFAIL-20261115, AUDIT-20261124).
// Fast-fail terminations bypass every in-process handler. A debugger monitor
// sees them, but it also receives every first-chance exception of the game as
// a cross-process round trip, and the runtime raises those routinely (MMIO
// traps). Windows Error Reporting instead loads a runtime exception module
// (jfg-wer-capture.dll) into WerFault.exe when the game process dies. The
// module reads this block from the stopped process and writes the same
// crash.log as the debugger monitor. Ordinary faults keep the in-process
// unhandled-exception filter, which records them and exits before WER runs.
struct SupportWerContext {
    std::uint32_t magic;
    std::uint32_t version;
    wchar_t crash_log[1024];
};
inline constexpr std::uint32_t kSupportWerMagic = 0x5745464AU;  // "JFEW"
inline constexpr std::uint32_t kSupportWerVersion = 1U;
inline constexpr wchar_t kSupportWerModule[] = L"jfg-wer-capture.dll";
inline constexpr wchar_t kSupportWerAllowList[] =
    L"Software\\Microsoft\\Windows\\Windows Error Reporting\\RuntimeExceptionHelperModules";

// Wine and Proton provide no Windows Error Reporting; the debugger monitor stays there.
inline bool support_running_under_wine() noexcept {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll != nullptr && GetProcAddress(ntdll, "wine_get_version") != nullptr;
}

// Full path of the module next to this executable, if it exists.
inline bool support_wer_module_path(wchar_t (&path)[32768]) noexcept {
    const DWORD length = GetModuleFileNameW(nullptr, path, 32768);
    if (length == 0U || length >= 32768U) return false;
    wchar_t* leaf = std::wcsrchr(path, L'\\');
    if (leaf == nullptr || static_cast<std::size_t>(leaf + 1 - path) + std::size(kSupportWerModule) >= 32768U) return false;
    wcscpy_s(leaf + 1, 32768U - static_cast<std::size_t>(leaf + 1 - path), kSupportWerModule);
    const DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0U;
}

// Parent, after support_debug_enabled(): puts this installation's module on the
// user's runtime-exception allow list (HKCU, value name = module path, DWORD 0,
// as WER requires) and removes entries of moved or deleted installations.
inline bool support_wer_prepare() noexcept {
    wchar_t crash[32768]{};
    if (!support_sibling(L"crash.log", crash) || std::wcslen(crash) >= std::size(SupportWerContext{}.crash_log)) return false;
    wchar_t module[32768]{};
    if (!support_wer_module_path(module)) return false;
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSupportWerAllowList, 0, nullptr, 0, KEY_QUERY_VALUE | KEY_SET_VALUE,
                        nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    const std::size_t suffix = std::size(kSupportWerModule);  // includes the separator slot
    for (DWORD index = 0U;;) {
        wchar_t name[32768]{};
        DWORD name_length = 32768U, type = 0U;
        if (RegEnumValueW(key, index, name, &name_length, nullptr, &type, nullptr, nullptr) != ERROR_SUCCESS) break;
        const bool ours = name_length >= suffix && name[name_length - suffix] == L'\\' &&
                          _wcsicmp(name + name_length - suffix + 1U, kSupportWerModule) == 0;
        if (ours && _wcsicmp(name, module) != 0 && GetFileAttributesW(name) == INVALID_FILE_ATTRIBUTES &&
            RegDeleteValueW(key, name) == ERROR_SUCCESS) continue;  // the next value moved into this index
        ++index;
    }
    DWORD value = 1U, type = 0U, size = sizeof(value);
    bool listed = RegQueryValueExW(key, module, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) == ERROR_SUCCESS &&
                  type == REG_DWORD && size == sizeof(value) && value == 0U;
    if (!listed) {
        value = 0U;
        listed = RegSetValueExW(key, module, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)) == ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return listed;
}

// Child: registers the module with this process. The parent sets
// JFG_SUPPORT_WER=1 only after support_wer_prepare succeeded.
inline bool support_wer_register() noexcept {
    static SupportWerContext context{};
    wchar_t flag[2]{};
    if (GetEnvironmentVariableW(L"JFG_SUPPORT_WER", flag, 2) != 1U || flag[0] != L'1') return false;
    wchar_t crash[32768]{}, module[32768]{};
    if (!support_sibling(L"crash.log", crash) || std::wcslen(crash) >= std::size(context.crash_log) ||
        !support_wer_module_path(module)) {
        support_event("capture_monitor=wer-unavailable");
        return false;
    }
    wcscpy_s(context.crash_log, crash);
    context.version = kSupportWerVersion;
    context.magic = kSupportWerMagic;
    // With SEM_NOGPFAULTERRORBOX (inheritable from the launching process) WER
    // never calls runtime exception modules; NO_UI keeps WER without a dialog.
    SetErrorMode(GetErrorMode() & ~static_cast<UINT>(SEM_NOGPFAULTERRORBOX));
    (void)WerSetFlags(WER_FAULT_REPORTING_NO_UI);
    if (FAILED(WerRegisterRuntimeExceptionModule(module, &context))) {
        support_event("capture_monitor=wer-unavailable");
        return false;
    }
    support_event("capture_monitor=wer");
    return true;
}
}  // namespace jfg
#endif
