#include "jfg/boot/direct_io_access.hpp"
#include <cstdint>
#include <type_traits>
extern "C" {
#include "recomp.h"
#include "funcs.h"
// guest_memory.cpp: completes one device-register access through the in-place
// MMIO logic. False when the address is not a device register, the in-place
// mode is off, or the device rejects it; the caller then performs the original
// access, which takes the usual trap.
bool jfg_io_access(std::uint8_t* host, unsigned width, bool write, std::uint64_t* value);
}
namespace jfg::boot::direct_io_detail {
// Host offsets 0x24000000-0x3FFFFFFF of the guest backing hold the device
// registers, cartridge domains and PIF (KSEG1 0xA4000000-0xBFFFFFFF). RAM and
// its uncached alias are below; they never leave the inline path.
inline bool device_window(const std::uint8_t* rdram, const std::uint8_t* host) {
  const auto offset = static_cast<std::uintptr_t>(host - rdram);
  return offset - 0x24000000U < 0x1C000000U;
}
// Stands in for the generated MEM_* lvalue: the same host address, the same
// width and type; a read or write of a device register runs the device logic.
template <typename T> struct IoRef {
  std::uint8_t* rdram;
  std::uint8_t* host;
  operator T() const {
    if (device_window(rdram, host)) {
      std::uint64_t value = 0U;
      if (jfg_io_access(host, sizeof(T), false, &value)) return static_cast<T>(value);
    }
    return *reinterpret_cast<T*>(host);
  }
  const IoRef& operator=(T value) const {
    if (device_window(rdram, host)) {
      std::uint64_t raw = static_cast<std::make_unsigned_t<T>>(value);
      if (jfg_io_access(host, sizeof(T), true, &raw)) return *this;
    }
    *reinterpret_cast<T*>(host) = value;
    return *this;
  }
};
}
// Same address expressions as recomp.h; only the access itself changes.
#undef MEM_W
#undef MEM_H
#undef MEM_B
#undef MEM_HU
#undef MEM_BU
#define MEM_W(offset, reg) (::jfg::boot::direct_io_detail::IoRef<int32_t>{rdram, \
    rdram + ((((reg) + (offset))) - 0xFFFFFFFF80000000)})
#define MEM_H(offset, reg) (::jfg::boot::direct_io_detail::IoRef<int16_t>{rdram, \
    rdram + ((((reg) + (offset)) ^ 2) - 0xFFFFFFFF80000000)})
#define MEM_B(offset, reg) (::jfg::boot::direct_io_detail::IoRef<int8_t>{rdram, \
    rdram + ((((reg) + (offset)) ^ 3) - 0xFFFFFFFF80000000)})
#define MEM_HU(offset, reg) (::jfg::boot::direct_io_detail::IoRef<uint16_t>{rdram, \
    rdram + ((((reg) + (offset)) ^ 2) - 0xFFFFFFFF80000000)})
#define MEM_BU(offset, reg) (::jfg::boot::direct_io_detail::IoRef<uint8_t>{rdram, \
    rdram + ((((reg) + (offset)) ^ 3) - 0xFFFFFFFF80000000)})
namespace jfg::boot::direct_io_detail {
#pragma warning(push, 0)
// The generated C body declares the same timing helpers as the ordinary guest code.
extern "C" {
#include JFG_DIRECT_IO_ACCESS_BODY
}
#pragma warning(pop)
}
namespace jfg::boot {
bool direct_io_function(std::uint32_t target,std::uint8_t* ram,recomp_context* cpu) {
 return direct_io_detail::io_dispatch(target,ram,cpu);
}
}
