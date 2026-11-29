#pragma once

// Decoder for the plain x64 moves that compiled guest code uses to reach N64
// device registers (MEM_W/MEM_H/MEM_B loads and stores). The MMIO fault handler
// uses it to complete an access in place instead of single-stepping the
// instruction against a temporarily unprotected page. The faulting address
// comes from the exception record, so only the instruction's length, kind,
// width and register or immediate operand are decoded here. Anything else is
// rejected, and the caller keeps the single-step path for it.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace jfg::boot {

struct X64MemoryMove {
  enum class Kind : std::uint8_t { load, store_register, store_immediate };
  Kind kind = Kind::load;
  std::uint8_t length = 0;            // instruction bytes
  std::uint8_t width = 0;             // memory operand bytes: 1, 2, 4 or 8
  std::uint8_t destination_size = 0;  // load: register bytes written
  bool sign_extend = false;           // load: movsx/movsxd
  bool high_byte = false;             // AH/CH/DH/BH operand (no REX prefix)
  std::uint8_t reg = 0;               // 0..15 in encoding order (RAX..R15)
  std::uint64_t immediate = 0;        // store_immediate, little-endian width bytes
};

// Bytes of the instruction at `address` that the decoder may read: at most 15
// (the x64 instruction limit). An instruction can straddle a page boundary,
// depending only on code layout. The bytes past the boundary are included only
// when the caller has established that the next page is committed and readable.
// Without them a straddling move is truncated, the decoder rejects it, and the
// caller single-steps an access it could have completed in place.
[[nodiscard]] constexpr std::size_t x64_instruction_window(std::uintptr_t address,
                                                           bool next_page_readable) noexcept {
  constexpr std::size_t kMaximum = 15U;
  constexpr std::uintptr_t kPage = 0x1000U;
  const auto to_boundary = static_cast<std::size_t>(kPage - (address & (kPage - 1U)));
  return to_boundary >= kMaximum || next_page_readable ? kMaximum : to_boundary;
}

[[nodiscard]] inline bool decode_x64_memory_move(const std::uint8_t* code,
                                                 std::size_t available,
                                                 X64MemoryMove& move) noexcept {
  move = {};
  std::size_t i = 0;
  bool operand16 = false;
  // Legacy prefixes. CS/DS/ES/SS overrides are ignored in 64-bit mode; FS/GS,
  // address-size, LOCK and REP change the access and are not accepted.
  while (i < available && i < 4U) {
    const auto prefix = code[i];
    if (prefix == 0x66U) {
      operand16 = true;
      ++i;
    } else if (prefix == 0x2EU || prefix == 0x3EU || prefix == 0x26U || prefix == 0x36U) {
      ++i;
    } else if (prefix == 0xF0U || prefix == 0xF2U || prefix == 0xF3U || prefix == 0x64U ||
               prefix == 0x65U || prefix == 0x67U) {
      return false;
    } else {
      break;
    }
  }
  std::uint8_t rex = 0;
  if (i < available && (code[i] & 0xF0U) == 0x40U) rex = code[i++];
  const bool wide = (rex & 8U) != 0U;
  const bool extend_reg = (rex & 4U) != 0U;
  if (i >= available) return false;
  const auto opcode = code[i++];
  const std::uint8_t full = wide ? 8U : operand16 ? 2U : 4U;
  bool byte_register = false;
  unsigned immediate_bytes = 0U;
  switch (opcode) {
  case 0x8BU:  // mov r, r/m
    move.kind = X64MemoryMove::Kind::load;
    move.width = move.destination_size = full;
    break;
  case 0x89U:  // mov r/m, r
    move.kind = X64MemoryMove::Kind::store_register;
    move.width = full;
    break;
  case 0x8AU:  // mov r8, r/m8
    move.kind = X64MemoryMove::Kind::load;
    move.width = move.destination_size = 1U;
    byte_register = true;
    break;
  case 0x88U:  // mov r/m8, r8
    move.kind = X64MemoryMove::Kind::store_register;
    move.width = 1U;
    byte_register = true;
    break;
  case 0xC7U:  // mov r/m, imm16/32 (sign-extended imm32 with REX.W)
    move.kind = X64MemoryMove::Kind::store_immediate;
    move.width = full;
    immediate_bytes = operand16 ? 2U : 4U;
    break;
  case 0xC6U:  // mov r/m8, imm8
    move.kind = X64MemoryMove::Kind::store_immediate;
    move.width = 1U;
    immediate_bytes = 1U;
    break;
  case 0x63U:  // movsxd r64, r/m32
    if (!wide || operand16) return false;
    move.kind = X64MemoryMove::Kind::load;
    move.width = 4U;
    move.destination_size = 8U;
    move.sign_extend = true;
    break;
  case 0x0FU: {
    if (i >= available) return false;
    const auto second = code[i++];
    if (second != 0xB6U && second != 0xB7U && second != 0xBEU && second != 0xBFU) return false;
    move.kind = X64MemoryMove::Kind::load;
    move.width = (second == 0xB6U || second == 0xBEU) ? 1U : 2U;
    move.destination_size = full;
    move.sign_extend = second == 0xBEU || second == 0xBFU;
    break;
  }
  default:
    return false;
  }
  if (i >= available) return false;
  const auto modrm = code[i++];
  const unsigned mod = modrm >> 6U;
  const unsigned reg_field = (modrm >> 3U) & 7U;
  const unsigned rm = modrm & 7U;
  if (mod == 3U) return false;  // register operand: not a memory access
  if (move.kind == X64MemoryMove::Kind::store_immediate && reg_field != 0U) return false;
  if (rm == 4U) {
    if (i >= available) return false;
    const auto sib = code[i++];
    if (mod == 0U && (sib & 7U) == 5U) i += 4U;
  } else if (mod == 0U && rm == 5U) {
    i += 4U;  // RIP-relative displacement
  }
  if (mod == 1U) i += 1U;
  if (mod == 2U) i += 4U;
  if (i + immediate_bytes > available) return false;
  if (immediate_bytes != 0U) {
    std::uint64_t value = 0;
    std::memcpy(&value, code + i, immediate_bytes);
    if (immediate_bytes == 4U && wide && (value & 0x80000000ULL))
      value |= 0xFFFFFFFF00000000ULL;  // REX.W C7 sign-extends imm32
    move.immediate = value;
    i += immediate_bytes;
  }
  if (move.kind != X64MemoryMove::Kind::store_immediate) {
    const unsigned reg = reg_field | (extend_reg ? 8U : 0U);
    if (byte_register && rex == 0U && reg_field >= 4U) {
      move.high_byte = true;  // AH, CH, DH, BH
      move.reg = static_cast<std::uint8_t>(reg_field - 4U);
    } else {
      move.reg = static_cast<std::uint8_t>(reg);
    }
  }
  if (i > 15U) return false;
  move.length = static_cast<std::uint8_t>(i);
  return true;
}

// Register-file effect of a decoded load: `registers` holds RAX..R15 in
// encoding order; `value` is the little-endian memory operand.
inline void apply_x64_load(std::uint64_t* registers, const X64MemoryMove& move,
                           std::uint64_t value) noexcept {
  const unsigned bits = move.width * 8U;
  if (bits < 64U) {
    const std::uint64_t mask = (std::uint64_t{1} << bits) - 1U;
    value &= mask;
    if (move.sign_extend && (value >> (bits - 1U)) != 0U) value |= ~mask;
  }
  auto& target = registers[move.reg];
  switch (move.destination_size) {
  case 8U: target = value; break;
  case 4U: target = value & 0xFFFFFFFFULL; break;  // 32-bit writes zero-extend
  case 2U: target = (target & ~std::uint64_t{0xFFFF}) | (value & 0xFFFFU); break;
  default:
    if (move.high_byte)
      target = (target & ~std::uint64_t{0xFF00}) | ((value & 0xFFU) << 8U);
    else
      target = (target & ~std::uint64_t{0xFF}) | (value & 0xFFU);
    break;
  }
}

// Value a decoded store writes (its low `width` bytes are stored).
[[nodiscard]] inline std::uint64_t x64_store_value(const std::uint64_t* registers,
                                                   const X64MemoryMove& move) noexcept {
  if (move.kind == X64MemoryMove::Kind::store_immediate) return move.immediate;
  const auto source = registers[move.reg];
  return move.high_byte ? (source >> 8U) & 0xFFU : source;
}

}  // namespace jfg::boot
