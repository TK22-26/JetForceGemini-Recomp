#include "jfg/boot/x64_memory_move.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <vector>

namespace {
int failures = 0;

void check(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
  }
}

jfg::boot::X64MemoryMove decode(std::initializer_list<std::uint8_t> bytes, bool* ok) {
  const std::vector<std::uint8_t> code(bytes);
  jfg::boot::X64MemoryMove move;
  *ok = jfg::boot::decode_x64_memory_move(code.data(), code.size(), move);
  return move;
}

using Kind = jfg::boot::X64MemoryMove::Kind;

void loads() {
  bool ok = false;
  auto m = decode({0x8B, 0x04, 0x0A}, &ok);  // mov eax, [rdx+rcx]
  check(ok && m.kind == Kind::load && m.width == 4 && m.destination_size == 4 && m.reg == 0 &&
            m.length == 3 && !m.sign_extend, "mov eax, [rdx+rcx]");
  m = decode({0x48, 0x63, 0x04, 0x0A}, &ok);  // movsxd rax, dword [rdx+rcx]
  check(ok && m.width == 4 && m.destination_size == 8 && m.sign_extend && m.length == 4, "movsxd");
  m = decode({0x44, 0x8B, 0x44, 0x0A, 0x10}, &ok);  // mov r8d, [rdx+rcx+0x10]
  check(ok && m.reg == 8 && m.length == 5 && m.width == 4, "mov r8d, disp8");
  m = decode({0x8B, 0x84, 0x0A, 0x00, 0x01, 0x00, 0x00}, &ok);  // mov eax, [rdx+rcx+0x100]
  check(ok && m.length == 7, "mov eax, disp32 with SIB");
  m = decode({0x8B, 0x05, 0x10, 0x20, 0x30, 0x40}, &ok);  // mov eax, [rip+disp32]
  check(ok && m.length == 6, "RIP-relative load");
  m = decode({0x8B, 0x04, 0x25, 0x00, 0x00, 0x40, 0xA4}, &ok);  // mov eax, [disp32] (SIB, no base)
  check(ok && m.length == 7, "absolute SIB load");
  m = decode({0x0F, 0xB7, 0x04, 0x0A}, &ok);  // movzx eax, word [rdx+rcx]
  check(ok && m.width == 2 && m.destination_size == 4 && !m.sign_extend && m.length == 4, "movzx m16");
  m = decode({0x48, 0x0F, 0xBF, 0x04, 0x0A}, &ok);  // movsx rax, word [rdx+rcx]
  check(ok && m.width == 2 && m.destination_size == 8 && m.sign_extend && m.length == 5, "movsx r64, m16");
  m = decode({0x0F, 0xBE, 0x0C, 0x0A}, &ok);  // movsx ecx, byte [rdx+rcx]
  check(ok && m.width == 1 && m.reg == 1 && m.sign_extend, "movsx r32, m8");
  m = decode({0x8A, 0x24, 0x0A}, &ok);  // mov ah, [rdx+rcx]
  check(ok && m.width == 1 && m.high_byte && m.reg == 0, "mov ah, m8");
  m = decode({0x48, 0x8B, 0x04, 0x0A}, &ok);  // mov rax, [rdx+rcx]
  check(ok && m.width == 8 && m.destination_size == 8, "mov rax, m64");
}

void stores() {
  bool ok = false;
  auto m = decode({0x89, 0x04, 0x0A}, &ok);  // mov [rdx+rcx], eax
  check(ok && m.kind == Kind::store_register && m.width == 4 && m.reg == 0 && m.length == 3, "mov m32, eax");
  m = decode({0x45, 0x89, 0x0C, 0x0A}, &ok);  // mov [r10+rcx], r9d
  check(ok && m.reg == 9 && m.length == 4, "mov m32, r9d");
  m = decode({0x66, 0x89, 0x04, 0x0A}, &ok);  // mov [rdx+rcx], ax
  check(ok && m.width == 2 && m.length == 4, "mov m16, ax");
  m = decode({0x88, 0x24, 0x0A}, &ok);  // mov [rdx+rcx], ah
  check(ok && m.width == 1 && m.high_byte && m.reg == 0, "mov m8, ah");
  m = decode({0x40, 0x88, 0x24, 0x0A}, &ok);  // mov [rdx+rcx], spl
  check(ok && !m.high_byte && m.reg == 4, "mov m8, spl");
  m = decode({0xC7, 0x04, 0x0A, 0x78, 0x56, 0x34, 0x12}, &ok);  // mov dword [rdx+rcx], 0x12345678
  check(ok && m.kind == Kind::store_immediate && m.width == 4 && m.immediate == 0x12345678U && m.length == 7,
        "mov m32, imm32");
  m = decode({0x48, 0xC7, 0x04, 0x0A, 0x00, 0x00, 0x00, 0x80}, &ok);  // mov qword [...], -2^31
  check(ok && m.width == 8 && m.immediate == 0xFFFFFFFF80000000ULL && m.length == 8, "mov m64, simm32");
  m = decode({0x66, 0xC7, 0x44, 0x0A, 0x04, 0x34, 0x12}, &ok);  // mov word [rdx+rcx+4], 0x1234
  check(ok && m.width == 2 && m.immediate == 0x1234U && m.length == 7, "mov m16, imm16");
  m = decode({0xC6, 0x04, 0x0A, 0x7F}, &ok);  // mov byte [rdx+rcx], 0x7f
  check(ok && m.width == 1 && m.immediate == 0x7FU && m.length == 4, "mov m8, imm8");
}

void rejects() {
  bool ok = true;
  decode({0xF3, 0xA5}, &ok);  // rep movsd
  check(!ok, "rep movsd rejected");
  decode({0x8B, 0xC1}, &ok);  // mov eax, ecx
  check(!ok, "register move rejected");
  decode({0x65, 0x8B, 0x04, 0x25, 0, 0, 0, 0}, &ok);  // mov eax, gs:[0]
  check(!ok, "gs override rejected");
  decode({0x0F, 0x10, 0x04, 0x0A}, &ok);  // movups
  check(!ok, "SSE move rejected");
  decode({0x01, 0x04, 0x0A}, &ok);  // add [rdx+rcx], eax
  check(!ok, "read-modify-write rejected");
  decode({0xC7, 0x0C, 0x0A, 0, 0, 0, 0}, &ok);  // C7 /1 is not mov
  check(!ok, "C7 /1 rejected");
  decode({0x8B, 0x84, 0x0A, 0x00}, &ok);  // truncated displacement
  check(!ok, "truncated instruction rejected");
  decode({0x63, 0x04, 0x0A}, &ok);  // movsxd without REX.W
  check(!ok, "32-bit movsxd rejected");
}

void effects() {
  std::array<std::uint64_t, 16> r{};
  r[0] = 0xFFFFFFFFFFFFFFFFULL;
  bool ok = false;
  auto m = decode({0x8B, 0x04, 0x0A}, &ok);
  jfg::boot::apply_x64_load(r.data(), m, 0x80000001U);
  check(r[0] == 0x80000001ULL, "32-bit load zero-extends");
  m = decode({0x48, 0x63, 0x04, 0x0A}, &ok);
  jfg::boot::apply_x64_load(r.data(), m, 0x80000001U);
  check(r[0] == 0xFFFFFFFF80000001ULL, "movsxd sign-extends");
  r[0] = 0x1122334455667788ULL;
  m = decode({0x66, 0x8B, 0x04, 0x0A}, &ok);  // mov ax, [..]
  jfg::boot::apply_x64_load(r.data(), m, 0xBEEF);
  check(r[0] == 0x112233445566BEEFULL, "16-bit load preserves upper bits");
  m = decode({0x8A, 0x24, 0x0A}, &ok);  // mov ah, [..]
  jfg::boot::apply_x64_load(r.data(), m, 0xAB);
  check(r[0] == 0x112233445566ABEFULL, "AH load");
  m = decode({0x0F, 0xBE, 0x04, 0x0A}, &ok);  // movsx eax, byte
  jfg::boot::apply_x64_load(r.data(), m, 0x80);
  check(r[0] == 0xFFFFFF80ULL, "movsx m8 to r32 zero-extends the 32-bit result");
  r[1] = 0x00000000DEADBEEFULL;
  m = decode({0x88, 0x2C, 0x0A}, &ok);  // mov [..], ch
  check(jfg::boot::x64_store_value(r.data(), m) == 0xBEU, "CH store value");
  m = decode({0x89, 0x0C, 0x0A}, &ok);  // mov [..], ecx
  check((jfg::boot::x64_store_value(r.data(), m) & 0xFFFFFFFFU) == 0xDEADBEEFU, "ECX store value");
}

// A move that straddles a page boundary (code layout decides): with only the
// bytes before the boundary it is rejected and the caller single-steps it; with
// a readable next page the whole instruction is decoded.
void page_boundary() {
  using jfg::boot::x64_instruction_window;
  check(x64_instruction_window(0x7FF6A0B25FFEU, false) == 2U, "window stops at an unreadable boundary");
  check(x64_instruction_window(0x7FF6A0B25FFEU, true) == 15U, "window crosses into a readable page");
  check(x64_instruction_window(0x7FF6A0B25F00U, false) == 15U, "window inside a page");
  check(x64_instruction_window(0x7FF6A0B25FF1U, false) == 15U, "fifteen bytes left in the page");
  check(x64_instruction_window(0x7FF6A0B25FF2U, false) == 14U, "fourteen bytes left in the page");
  check(x64_instruction_window(0x7FF6A0B26000U, false) == 15U, "page start");
  const std::array<std::uint8_t, 15> code{0x8B, 0x04, 0x30, 0x48, 0x8B, 0x5C};  // mov eax, [rax+rsi]
  jfg::boot::X64MemoryMove move;
  check(!jfg::boot::decode_x64_memory_move(code.data(), x64_instruction_window(0x7FF6A0B25FFEU, false), move),
        "truncated straddling move is rejected");
  check(jfg::boot::decode_x64_memory_move(code.data(), x64_instruction_window(0x7FF6A0B25FFEU, true), move) &&
            move.kind == Kind::load && move.width == 4 && move.reg == 0 && move.length == 3,
        "straddling move decodes with the next page");
}
}  // namespace

int main() {
  loads();
  stores();
  rejects();
  effects();
  page_boundary();
  if (failures == 0) std::puts("x64 memory move decoder: all checks passed");
  return failures == 0 ? 0 : 1;
}
