#pragma once
#if defined(_WIN32)
#include "jfg/runtime/support_snapshot.hpp"
#include <dbghelp.h>
namespace jfg {
inline bool support_remote_thread(HANDLE process,DWORD pid,DWORD tid,HANDLE output) noexcept {
    HANDLE thread=OpenThread(THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,tid);
    if (!thread) return false;
    CONTEXT context{};context.ContextFlags=CONTEXT_FULL;
    unsigned frames=0;
    SymSetOptions(SYMOPT_DEFERRED_LOADS|SYMOPT_FAIL_CRITICAL_ERRORS|SYMOPT_NO_PROMPTS|SYMOPT_IGNORE_NT_SYMPATH);
    if (GetProcessIdOfThread(thread)==pid && GetThreadContext(thread,&context) && SymInitialize(process,"",TRUE)) {
        STACKFRAME64 stack{};
        stack.AddrPC.Offset=context.Rip;stack.AddrPC.Mode=AddrModeFlat;
        stack.AddrStack.Offset=context.Rsp;stack.AddrStack.Mode=AddrModeFlat;
        stack.AddrFrame.Offset=context.Rbp;stack.AddrFrame.Mode=AddrModeFlat;
        for (unsigned i=0;i<48 && stack.AddrPC.Offset;++i) {
            // Parent retained frame zero before spawning us.
            if (support_frame(output,process,tid,i+1,stack.AddrPC.Offset)) ++frames;
            const auto pc=stack.AddrPC.Offset,sp=stack.AddrStack.Offset;
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64,process,thread,&stack,&context,nullptr,SymFunctionTableAccess64,SymGetModuleBase64,nullptr)) break;
            if (i==0 && pc==stack.AddrPC.Offset && sp==stack.AddrStack.Offset &&
                !StackWalk64(IMAGE_FILE_MACHINE_AMD64,process,thread,&stack,&context,nullptr,SymFunctionTableAccess64,SymGetModuleBase64,nullptr)) break;
            if (pc==stack.AddrPC.Offset && sp==stack.AddrStack.Offset) break;
        }
        SymCleanup(process);
    }
    CloseHandle(thread);return frames!=0;
}
} // namespace jfg
#endif
