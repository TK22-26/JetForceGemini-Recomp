// Windows Error Reporting runtime exception module (jfg-wer-capture.dll).
// WerFault.exe loads it when a game process that registered it dies; see
// jfg/runtime/support_wer.hpp. It writes the game's crash.log the same way the
// debugger monitor does: header, exception code, fault PC as frame zero, then
// jfg-support-capture.exe next to this module unwinds the stopped thread.
#include "jfg/runtime/support_debugger.hpp"
#include "jfg/runtime/support_wer.hpp"

namespace {
HMODULE g_module = nullptr;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}

// Never claims the crash: WER reports it as usual, and other registered
// modules still run. Non-fatal reports and foreign contexts are ignored.
extern "C" __declspec(dllexport) HRESULT WINAPI OutOfProcessExceptionEventCallback(
        PVOID context, const PWER_RUNTIME_EXCEPTION_INFORMATION information, BOOL* claimed, PWSTR, PDWORD, PDWORD) {
    if (claimed != nullptr) *claimed = FALSE;
    if (information == nullptr || context == nullptr || !information->bIsFatal) return S_OK;
    jfg::SupportWerContext block{};
    if (!jfg::support_read(information->hProcess, reinterpret_cast<std::uint64_t>(context), &block, sizeof(block)) ||
        block.magic != jfg::kSupportWerMagic || block.version != jfg::kSupportWerVersion) return S_OK;
    block.crash_log[std::size(block.crash_log) - 1U] = L'\0';
    // The game's own filter records ordinary faults and exits before WER runs.
    // If it began a report and the process then died another way, that report
    // of this same process is kept; an older file is replaced.
    FILETIME created{}, exited{}, kernel{}, user{};
    WIN32_FILE_ATTRIBUTE_DATA existing{};
    if (GetProcessTimes(information->hProcess, &created, &exited, &kernel, &user) &&
        GetFileAttributesExW(block.crash_log, GetFileExInfoStandard, &existing) &&
        CompareFileTime(&existing.ftLastWriteTime, &created) >= 0) return S_OK;
    HANDLE output = CreateFileW(block.crash_log, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) return S_OK;
    jfg::support_capture_external(output, information->hProcess, GetProcessId(information->hProcess),
                                  GetThreadId(information->hThread), information->exceptionRecord,
                                  "snapshot=crash-v1\ncapture_source=wer\n", g_module);
    return S_OK;
}

extern "C" __declspec(dllexport) HRESULT WINAPI OutOfProcessExceptionEventSignatureCallback(
        PVOID, const PWER_RUNTIME_EXCEPTION_INFORMATION, DWORD, PWSTR, PDWORD, PWSTR, PDWORD) {
    return E_FAIL;  // only called for claimed crashes
}

extern "C" __declspec(dllexport) HRESULT WINAPI OutOfProcessExceptionEventDebuggerLaunchCallback(
        PVOID, const PWER_RUNTIME_EXCEPTION_INFORMATION, PBOOL custom, PWSTR, PDWORD, PBOOL autolaunch) {
    if (custom != nullptr) *custom = FALSE;
    if (autolaunch != nullptr) *autolaunch = FALSE;
    return S_OK;
}
