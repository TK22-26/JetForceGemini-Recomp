#include "jfg/runtime/support_snapshot.hpp"
#include <cstdlib>
#include <exception>
#include <intrin.h>
#include "jfg/runtime/support_debugger.hpp"
#include "jfg/runtime/support_wer.hpp"

LONG WINAPI fixture_crash(EXCEPTION_POINTERS *exception) {
    jfg::support_crash(exception); ExitProcess(17);
}
__declspec(noinline) void crash_leaf() { volatile int *bad = nullptr; *bad = 1; }
__declspec(noinline) void crash_parent() { crash_leaf(); volatile int keep = 1; (void)keep; }
int handled_exception() {
    __try { RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr); }
    __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
DWORD WINAPI fault_thread(void*) { __fastfail(FAST_FAIL_FATAL_APP_EXIT);return 0; }
int wmain(int argc, wchar_t **argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    // A WER-monitored child registers the module like the game child does; the
    // registration must also undo the inherited SEM_NOGPFAULTERRORBOX.
    (void)jfg::support_wer_register();
    if (argc == 2 && std::wcsncmp(argv[1], L"wer-", 4) == 0) {
        // The native parent on Windows: allow list, then a child without a debugger.
        if (!jfg::support_wer_prepare()) return 85;
        if (!SetEnvironmentVariableW(L"JFG_SUPPORT_WER", L"1")) return 86;
        wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);
        std::wstring command=L"\""+std::wstring(path)+L"\" "+(argv[1]+4);
        STARTUPINFOW start{};start.cb=sizeof(start);PROCESS_INFORMATION child{};
        if (!CreateProcessW(path,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&child))return 87;
        const auto wait=WaitForSingleObject(child.hProcess,30000);
        DWORD code=88;GetExitCodeProcess(child.hProcess,&code);CloseHandle(child.hThread);CloseHandle(child.hProcess);
        return wait==WAIT_OBJECT_0?static_cast<int>(code):89;
    }
    if (argc == 2 && std::wcscmp(argv[1], L"crash") == 0) {
        SetUnhandledExceptionFilter(fixture_crash); crash_parent(); return 1;
    }
    if (argc == 5 && std::wcscmp(argv[1], L"--crash") == 0) { Sleep(15000);return 1; }
    if (argc == 2 && std::wcsncmp(argv[1], L"parent-", 7) == 0) {
        wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);
        std::wstring command=L"\""+std::wstring(path)+L"\" "+(argv[1]+7);
        STARTUPINFOW start{};start.cb=sizeof(start);PROCESS_INFORMATION child{};
        const bool heap_test=std::wcscmp(argv[1]+7,L"retail-heap")==0;
        if(heap_test) { SetEnvironmentVariableW(L"_NO_DEBUG_HEAP",L"0");SetEnvironmentVariableW(L"JFG_HEAP_CANARY",L"inherited"); }
        auto environment=jfg::support_child_environment();if(environment.empty())return 95;
        if (!CreateProcessW(path,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|DEBUG_ONLY_THIS_PROCESS|CREATE_UNICODE_ENVIRONMENT,environment.data(),nullptr,&start,&child))return 90;
        if(heap_test) { wchar_t value[4]{};if(GetEnvironmentVariableW(L"_NO_DEBUG_HEAP",value,4)!=1 || std::wcscmp(value,L"0")!=0)return 96; }
        const auto wait=jfg::support_wait_debug_child(child,std::wcscmp(argv[1]+7,L"hang")==0?100:10000);
        DWORD code=91;GetExitCodeProcess(child.hProcess,&code);CloseHandle(child.hThread);CloseHandle(child.hProcess);
        return wait==WAIT_TIMEOUT?4:wait==WAIT_OBJECT_0?static_cast<int>(code):92;
    }
    if (argc == 2 && std::wcscmp(argv[1], L"fastfail") == 0) {
        SetUnhandledExceptionFilter(fixture_crash);__fastfail(FAST_FAIL_FATAL_APP_EXIT);
    }
    if (argc == 2 && std::wcscmp(argv[1], L"thread-fastfail") == 0) {
        HANDLE thread=CreateThread(nullptr,0,fault_thread,nullptr,0,nullptr);
        if(!thread)return 93;WaitForSingleObject(thread,INFINITE);CloseHandle(thread);return 94;
    }
    if (argc == 2 && (std::wcscmp(argv[1], L"abort") == 0 || std::wcscmp(argv[1], L"terminate") == 0)) {
        SetUnhandledExceptionFilter(fixture_crash);
        // Exercise the retail CRT reporting path even in a Debug test build.
        _set_abort_behavior(_CALL_REPORTFAULT, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        if(std::wcscmp(argv[1],L"abort")==0)std::abort();else std::terminate();
    }
    if (argc == 2 && std::wcscmp(argv[1],L"handled")==0) {
        return handled_exception();
    }
    if (argc == 2 && std::wcscmp(argv[1],L"retail-heap")==0) {
        wchar_t value[32]{};
        if(!IsDebuggerPresent() || GetEnvironmentVariableW(L"_NO_DEBUG_HEAP",value,32)!=1 || std::wcscmp(value,L"1")!=0)return 97;
        if(GetEnvironmentVariableW(L"JFG_HEAP_CANARY",value,32)!=9 || std::wcscmp(value,L"inherited")!=0)return 98;
        ULONG mode=2,actual=0;
        if(!HeapSetInformation(GetProcessHeap(),HeapCompatibilityInformation,&mode,sizeof(mode)) ||
           !HeapQueryInformation(GetProcessHeap(),HeapCompatibilityInformation,&actual,sizeof(actual),nullptr) || actual!=2)return 99;
        return 0;
    }
    if (argc == 2 && std::wcscmp(argv[1],L"normal")==0)return 0;
    // A blocked worker plus a main thread that keeps writing a heartbeat proves
    // the capture collected thread stacks and did not leave the process suspended.
    if (argc == 2 && std::wcscmp(argv[1], L"hang") == 0) {
        for (unsigned i = 0; i < 300; ++i) { jfg::support_breadcrumb(i, i, i); std::puts("alive"); std::fflush(stdout); Sleep(100); }
        return 0;
    }
    return 64;
}
