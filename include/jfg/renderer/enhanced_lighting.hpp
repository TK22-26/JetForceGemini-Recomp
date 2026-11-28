#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace jfg {
// Enhanced lighting: nearby effect lights never dim an actor's main light.
//
// US lightSelectNearby (0x80021B8C..0x80022024), and the copies of it in
// overlays (Mizar's slot-68 overlay at 0x0440003C), rebuild an actor's light
// parameters every update. Nearby lights fill slots from +0x30 (stride 0x20,
// intensity at slot +0x15) and raise the count at +0x0E. The main light is
// written last (0x80021F60..0x80021FD8):
//   base  = level header +0xDC and range = +0xDB - base when header +0xDF is
//           set, otherwise base = params +0x0D and range = params +0x0C - base;
//   when the brightest flagged nearby light is 0x40 or more, both are scaled
//   by (319 - brightest) >> 8 (multu, then sra 8);
//   +0x25 = base + range, +0x26 = range, +0x27 = base,
//   +0x20 = range << (+0x24).
// Beside a strong effect light that scaling darkens a lit actor: Mizar's
// ambient 255 drops to 64 while his eye-beam lights (intensity 254) are near
// (RENDER-MIZAR-DARK). Original keeps the game's attenuation.
//
// Under Enhanced shadows, lightPrepare (US 0x800221F0, which turns these
// parameters into vertex colours) sees the unscaled main light for its call
// only: the bytes are rewritten when, and only when, they are exactly the
// selector's attenuated output for one of the nearby lights' intensities,
// and the game's bytes are put back afterwards. Parameters written by any
// other code, or not attenuated, are left alone.
struct EnhancedMainLight {
  std::uint32_t params=0;
  std::array<std::uint8_t,8> saved{};  // +0x20..+0x27 as the game wrote them
};
namespace enhanced_lighting_detail {
template<class Memory>
std::array<std::uint8_t,8> main_light_bytes(const Memory& ram,std::uint32_t params) {
  std::array<std::uint8_t,8> bytes{};
  for(unsigned i=0;i<8U;++i)bytes[i]=ram.u8(params+0x20U+i);
  return bytes;
}
inline std::array<std::uint8_t,8> encode(std::uint32_t base,std::uint32_t range,unsigned shift) {
  const auto word=range<<(shift&31U);
  return {static_cast<std::uint8_t>(word>>24U),static_cast<std::uint8_t>(word>>16U),
      static_cast<std::uint8_t>(word>>8U),static_cast<std::uint8_t>(word),
      static_cast<std::uint8_t>(shift),static_cast<std::uint8_t>(base+range),
      static_cast<std::uint8_t>(range),static_cast<std::uint8_t>(base)};
}
// multu then sra 8 of the low word, as the original computes it.
inline std::uint32_t attenuate(std::uint32_t factor,std::uint32_t value) {
  const auto low=static_cast<std::uint32_t>(std::uint64_t(factor)*value);
  return static_cast<std::uint32_t>(static_cast<std::int32_t>(low)>>8);
}
} // namespace enhanced_lighting_detail

template<class Memory>
std::optional<EnhancedMainLight> enhanced_prepare_main_light(Memory& ram,
    std::uint32_t params,std::uint32_t level_header) {
  using namespace enhanced_lighting_detail;
  if(!ram.valid(params,0x90U) || !ram.valid(level_header,0xE0U))return std::nullopt;
  const auto count=static_cast<std::int16_t>(ram.u16(params+0x0EU));
  if(count<2 || count>4)return std::nullopt;
  std::uint32_t base=0,range=0;
  if(ram.u8(level_header+0xDFU)!=0U) {
    base=ram.u8(level_header+0xDCU);
    range=static_cast<std::uint32_t>(ram.u8(level_header+0xDBU))-base;
  } else {
    base=ram.u8(params+0x0DU);
    range=static_cast<std::uint32_t>(ram.u8(params+0x0CU))-base;
  }
  const unsigned shift=ram.u8(params+0x24U);
  const auto current=main_light_bytes(ram,params);
  const auto unscaled=encode(base,range,shift);
  if(current==unscaled)return std::nullopt;
  for(int slot=1;slot<count;++slot) {
    const unsigned brightest=ram.u8(params+0x10U+static_cast<unsigned>(slot)*0x20U+0x15U);
    if(brightest<0x40U)continue;
    const auto factor=319U-brightest;
    if(current!=encode(attenuate(factor,base),attenuate(factor,range),shift))continue;
    EnhancedMainLight result{params,current};
    for(unsigned i=0;i<8U;++i)ram.put8(params+0x20U+i,unscaled[i]);
    return result;
  }
  return std::nullopt;
}
template<class Memory>
void enhanced_finish_main_light(Memory& ram,const EnhancedMainLight& light) {
  if(!ram.valid(light.params,0x28U))return;
  for(unsigned i=0;i<8U;++i)ram.put8(light.params+0x20U+i,light.saved[i]);
}
} // namespace jfg
