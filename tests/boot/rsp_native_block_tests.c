#include "common.h"
#include "rsp/cpu.h"
#include "rsp/decoder.h"
#include "rsp/interface.h"
#include <stdio.h>

struct JfgNativeRspKernel;
const struct JfgNativeRspKernel *jfg_test_find_kernel(const uint32_t *, unsigned);
int jfg_test_run_kernel(struct rsp *, const struct JfgNativeRspKernel *);

static uint32_t random_word(uint32_t *seed) {
  *seed = *seed * 1664525u + 1013904223u;
  return *seed;
}

static int compare(const uint32_t *words, unsigned count, const struct JfgNativeRspKernel *kernel,
                   unsigned start, unsigned seed) {
  struct rsp initial = {0};
  if (rsp_init(&initial, NULL)) return 1;
  rsp_late_init(&initial);
  for (unsigned address = 0; address < 4096; address += 4) {
    write_sp_mem(&initial, address, random_word(&seed), ~0u);
    write_sp_mem(&initial, 4096 + address, 0, ~0u);
  }
  for (unsigned reg = 1; reg < 32; ++reg) {
    initial.regs[reg] = random_word(&seed);
    for (unsigned lane = 0; lane < 8; ++lane)
      initial.cp2.regs[reg].e[lane] = (uint16_t)random_word(&seed);
  }
  initial.regs[1] = 0x200;
  write_sp_mem(&initial, 4096 + start - 4, (seed & 1) ? 0x8c260008u : 0xac26000cu, ~0u);
  for (unsigned i = 0; i < count; ++i) write_sp_mem(&initial, 4096 + start + 4*i, words[i], ~0u);
  initial.pipeline.ifrd_latch.pc = start - 8;
  initial.regs[RSP_CP0_REGISTER_SP_STATUS] = 0;
  unsigned steps = 0;
  do {
    rsp_cycle(&initial);
    if (++steps > 12) return 2;
  } while (initial.pipeline.rdex_latch.common.pc != start || initial.pipeline.rdex_latch.iw != words[0]);
  struct rsp reference = initial, actual = initial;
  for (unsigned i = 0; i < count; ++i) {
    if (reference.pipeline.rdex_latch.opcode.id == RSP_OPCODE_SLL &&
        !reference.pipeline.rdex_latch.opcode.flags) rsp_cycle(&reference);
    rsp_cycle(&reference);
  }
  if (!jfg_test_run_kernel(&actual, kernel) || memcmp(&actual, &reference, sizeof(actual))) return 3;
  // A pending fetch or a decoded low-IMEM word can survive a memory change.
  actual = initial;
  actual.pipeline.ifrd_latch.opcode.flags ^= OPCODE_INFO_LOAD;
  reference = actual;
  if (jfg_test_run_kernel(&actual, kernel) || memcmp(&actual, &reference, sizeof(actual))) return 4;
  if (start < 128) {
    actual = initial;
    actual.opcode_cache[(start >> 2) + 2].flags ^= OPCODE_INFO_LOAD;
    reference = actual;
    if (jfg_test_run_kernel(&actual, kernel) || memcmp(&actual, &reference, sizeof(actual))) return 5;
  }
  rsp_destroy(&initial);
  return 0;
}

int main(int argc, char **argv) {
  uint32_t words[4096];
  unsigned length = 0, checks = 0;
  if (argc != 2) return 6;
  FILE *f = fopen(argv[1], "rb");
  if (!f) return 6;
  uint8_t b[4];
  while (fread(b, 1, 4, f) == 4) {
    if (length == 4096) { fclose(f); return 6; }
    words[length++] = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
  }
  fclose(f);
  for (unsigned i = 0; i < length; i += 2) {
    for (unsigned n = 4; n <= 32 && i + n <= length; ++n) {
      const struct JfgNativeRspKernel *kernel = jfg_test_find_kernel(words + i, n);
      if (!kernel) continue;
      for (unsigned trial = 0; trial < 12; ++trial) {
        const unsigned start = trial % 3 == 0 ? 48 : trial % 3 == 1 ? 512 : 4096 - 4 * n;
        const int error = compare(words + i, n, kernel, start, trial + i);
        if (error) {
          fprintf(stderr, "Kernel at word %u, length %u, PC %u failed comparison %d\n", i, n, start, error);
          return error;
        }
        ++checks;
      }
    }
  }
  printf("%u complete machine comparisons passed\n", checks);
  return checks >= 1000 ? 0 : 7;
}
