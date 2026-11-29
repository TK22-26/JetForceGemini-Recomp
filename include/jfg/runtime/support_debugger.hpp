#pragma once
#if defined(_WIN32)
#include "jfg/runtime/support_snapshot.hpp"
#include "jfg/runtime/support_log.hpp"
#include <string>
#include <algorithm>
#include <vector>

namespace jfg {
// The native parent observes only its directly created game child. Fatal context
// remains available while a separate, time-bounded helper unwinds that thread.
// Keep DbgHelp out of both the game process and this debugger event loop.
// A support observer must preserve normal allocator behavior. Windows otherwise
// enables the diagnostic heap for a process created under a native debugger,
// disabling LFH and severely slowing allocation-heavy renderer workloads.
// Override only this child's environment; retain the parent's environment and
// any explicitly attached developer debugger's policy.
inline std::wstring support_child_environment() {
    wchar_t* inherited=GetEnvironmentStringsW();
    if (!inherited) return {};
    std::vector<std::wstring> entries;
    for (const wchar_t* item=inherited;*item;item+=std::wcslen(item)+1)
        if (_wcsnicmp(item,L"_NO_DEBUG_HEAP=",15)!=0) entries.emplace_back(item);
    FreeEnvironmentStringsW(inherited);
    entries.emplace_back(L"_NO_DEBUG_HEAP=1");
    std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b) { return _wcsicmp(a.c_str(),b.c_str())<0; });
    std::wstring block;
    for (const auto& entry:entries) { block+=entry;block.push_back(L'\0'); }
    block.push_back(L'\0');return block;
}
inline bool support_debug_enabled() noexcept {
    wchar_t path[32768]{};
    if (!support_sibling(L"crash.log", path)) return false;
    if (IsDebuggerPresent()) { support_event("capture_monitor=debugger"); return false; }
    // Private fault/RAM capture retains its existing in-process diagnostic path.
    if (GetEnvironmentVariableW(L"JFG_PHASE8_RDRAM_CAPTURE", nullptr, 0) != 0) {
        support_event("capture_monitor=private"); return false;
    }
    return true;
}
// Writes the crash report of a stopped process to output (closed here): the
// fault PC as frame zero, then the helper next to helper_module (nullptr: this
// executable) unwinds the stopped thread. Shared by the debugger monitor and
// the Windows Error Reporting module, which differ only in the header.
inline void support_capture_external(HANDLE output, HANDLE process, DWORD pid, DWORD tid,
                                     const EXCEPTION_RECORD& exception, const char* header,
                                     HMODULE helper_module) noexcept {
    support_line(output,header);
    char line[128]{};
    std::snprintf(line,sizeof(line),"native_exception=0x%08lx\n",exception.ExceptionCode);
    support_line(output,line);
    if (exception.ExceptionCode == 0xc0000409U && exception.NumberParameters != 0) {
        std::snprintf(line,sizeof(line),"fastfail_subcode=%llu\n",
            static_cast<unsigned long long>(exception.ExceptionInformation[0]));
        support_line(output,line);
    }
    // The fault PC survives even if the helper cannot start or unwind.
    (void)support_frame(output,process,tid,0,reinterpret_cast<std::uint64_t>(exception.ExceptionAddress));
    FlushFileBuffers(output);
    FILETIME created{}, exited{}, kernel{}, user{};
    wchar_t helper[32768]{};
    const DWORD length=GetModuleFileNameW(helper_module,helper,32768);
    wchar_t* leaf=length && length<32768 ? std::wcsrchr(helper,L'\\') : nullptr;
    bool complete=false;
    const char* failure="diagnostic=capture-helper-unavailable\n";
    if (leaf && static_cast<std::size_t>(leaf-helper)+26U<32768U &&
        GetProcessTimes(process,&created,&exited,&kernel,&user)) {
        wcscpy_s(leaf+1,32768U-static_cast<std::size_t>(leaf+1-helper),L"jfg-support-capture.exe");
        const auto born=(static_cast<unsigned long long>(created.dwHighDateTime)<<32U)|created.dwLowDateTime;
        wchar_t command[33000]{};
        std::swprintf(command,33000,L"\"%ls\" --crash %lu %lu %llu",helper,pid,tid,born);
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        HANDLE nul=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
        HANDLE job=CreateJobObjectW(nullptr,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        STARTUPINFOW start{};start.cb=sizeof(start);start.dwFlags=STARTF_USESTDHANDLES;
        start.hStdOutput=output;start.hStdError=nul;start.hStdInput=nul;
        PROCESS_INFORMATION capture{};
        if (nul!=INVALID_HANDLE_VALUE && job &&
            SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits)) &&
            SetHandleInformation(output,HANDLE_FLAG_INHERIT,HANDLE_FLAG_INHERIT) &&
            CreateProcessW(helper,command,nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED,nullptr,nullptr,&start,&capture)) {
            if (AssignProcessToJobObject(job,capture.hProcess) && ResumeThread(capture.hThread)!=DWORD(-1)) {
                const auto wait=WaitForSingleObject(capture.hProcess,3000);
                DWORD code=1;
                complete=wait==WAIT_OBJECT_0 && GetExitCodeProcess(capture.hProcess,&code) && code==0;
                failure=wait==WAIT_TIMEOUT?"diagnostic=capture-helper-timeout\n":"diagnostic=capture-helper-failed\n";
            } else failure="diagnostic=capture-helper-failed\n";
            if (!complete) { TerminateProcess(capture.hProcess,5);WaitForSingleObject(capture.hProcess,1000); }
            CloseHandle(capture.hThread);CloseHandle(capture.hProcess);
        }
        if (job) CloseHandle(job);
        if (nul!=INVALID_HANDLE_VALUE) CloseHandle(nul);
    }
    if (!complete) { support_line(output,failure);support_line(output,"capture=failed\n"); }
    FlushFileBuffers(output);CloseHandle(output);
}
inline void support_external_crash(HANDLE process, DWORD pid, DWORD tid,
                                   const EXCEPTION_RECORD& exception) noexcept {
    HANDLE output = support_file(L"crash.log");
    if (output == INVALID_HANDLE_VALUE) { support_event("diagnostic=crash-write-failed"); return; }
    support_capture_external(output,process,pid,tid,exception,"snapshot=crash-v1\ncapture_source=external\n",nullptr);
}
inline DWORD support_wait_debug_child(const PROCESS_INFORMATION& child,DWORD timeout) noexcept {
    const auto start=GetTickCount64();
    bool initial_break=true, expired=false, fatal_recorded=false;
    ULONGLONG termination_started=0;
    for (;;) {
        const auto now=GetTickCount64();
        if (!expired && timeout!=INFINITE && now-start>=timeout) {
            expired=true;termination_started=now;TerminateProcess(child.hProcess,4);
        }
        if (expired && now-termination_started>5000) return WAIT_FAILED;
        DEBUG_EVENT event{};
        if (!WaitForDebugEvent(&event,100)) {
            if (GetLastError()==ERROR_SEM_TIMEOUT) continue;
            support_event("diagnostic=capture-monitor-failed");
            TerminateProcess(child.hProcess,4);return WAIT_FAILED;
        }
        DWORD disposition=DBG_CONTINUE;
        bool exited=false;
        if (event.dwDebugEventCode==CREATE_PROCESS_DEBUG_EVENT) {
            if (event.u.CreateProcessInfo.hFile) CloseHandle(event.u.CreateProcessInfo.hFile);
        } else if (event.dwDebugEventCode==LOAD_DLL_DEBUG_EVENT) {
            if (event.u.LoadDll.hFile) CloseHandle(event.u.LoadDll.hFile);
        } else if (event.dwDebugEventCode==EXCEPTION_DEBUG_EVENT) {
            const auto& fault=event.u.Exception;
            disposition=DBG_EXCEPTION_NOT_HANDLED;
            if (initial_break && fault.dwFirstChance && fault.ExceptionRecord.ExceptionCode==EXCEPTION_BREAKPOINT) {
                initial_break=false;disposition=DBG_CONTINUE;
            } else if (!fault.dwFirstChance && !fatal_recorded && !expired && event.dwProcessId==child.dwProcessId) {
                fatal_recorded=true;
                support_external_crash(child.hProcess,event.dwProcessId,event.dwThreadId,fault.ExceptionRecord);
            }
        } else if (event.dwDebugEventCode==EXIT_PROCESS_DEBUG_EVENT) exited=true;
        if (!ContinueDebugEvent(event.dwProcessId,event.dwThreadId,disposition)) {
            support_event("diagnostic=capture-monitor-failed");TerminateProcess(child.hProcess,4);return WAIT_FAILED;
        }
        if (exited) return WaitForSingleObject(child.hProcess,5000)==WAIT_OBJECT_0
            ? (expired?WAIT_TIMEOUT:WAIT_OBJECT_0) : WAIT_FAILED;
    }
}
} // namespace jfg
#endif
