#pragma once
#include <cstdint>
struct recomp_context;
namespace jfg::boot {
// Generated OS routines that use device registers, compiled so their device
// accesses complete through the in-place MMIO logic without a page fault.
#if defined(JFG_DIRECT_IO_ACCESS_ENABLED)
bool direct_io_function(std::uint32_t,std::uint8_t*,recomp_context*);
#else
inline bool direct_io_function(std::uint32_t,std::uint8_t*,recomp_context*) {return false;}
#endif
}
