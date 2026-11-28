#pragma once
#include <stdint.h>

enum { issue_block_words = 32 };

struct issue_op {
  uint32_t scalar_reads, scalar_loads, vector_reads, vector_writes, element_mask;
  uint8_t control_reads, control_writes, load, store, vector, branch, vnop, vnop_conflict;
};

static inline struct issue_op decode_issue(uint32_t word) {
  struct issue_op info = {0};
  const unsigned op = word >> 26, rs = (word >> 21) & 31, rt = (word >> 16) & 31;
  const unsigned rd = (word >> 11) & 31, fn = word & 63;
  const uint32_t source = 1U << rs, target = 1U << rt, dest = 1U << rd;
  if (op == 0x12 && rs >= 16) {
    info.vector = 1;
    const uint32_t result = 1U << ((word >> 6) & 31);
    if (fn == 0x37 || fn == 0x3f) {
      info.vnop = 1;
      info.element_mask = result;
      return info;
    }
    if (fn == 0x12 || (fn >= 0x16 && fn <= 0x1f && fn != 0x1d) ||
        fn == 0x2e || fn == 0x2f || fn >= 0x38) return info;
    info.vector_writes = result;
    info.vector_reads = dest | target;
    if (fn == 2 || fn == 10 || (fn >= 0x30 && fn <= 0x36)) info.vector_reads = target;
    if (fn == 0x0b || fn == 0x1d) info.vector_reads = 0;
    if (fn >= 0x30 && fn <= 0x36) info.element_mask = dest;
    if (fn >= 0x10 && fn <= 0x15) info.control_reads = info.control_writes = 1;
    if (fn >= 0x20 && fn <= 0x27) {
      info.control_reads = info.control_writes = (fn >= 0x24 && fn <= 0x26) ? 7 : 3;
    }
  } else if (op == 0) {
    if (fn == 8 || fn == 9) {
      info.scalar_reads = source;
      info.branch = 1;
    } else if (fn <= 3) info.scalar_reads = target;
    else if (fn <= 7 || (fn >= 32 && fn <= 43)) info.scalar_reads = source | target;
  } else if (op >= 1 && op <= 7) {
    info.branch = 1;
    if (op == 1 || op >= 6) info.scalar_reads = source;
    if (op == 4 || op == 5) info.scalar_reads = source | target;
  } else if (op >= 8 && op <= 14) {
    info.scalar_reads = source;
  } else if (op == 16 || op == 18) {
    info.load = info.store = 1;
    if (rs < 4) info.scalar_loads = target & ~1U;
    else info.scalar_reads = target;
    if (op == 18) {
      if (rs == 0) info.vector_reads = dest;
      if (rs == 4) {
        info.vector_writes = dest;
        info.vnop_conflict = 1;
      }
      if (rs == 2) info.control_reads = 1U << (rd & 3);
      if (rs == 6) info.control_writes = 1U << (rd & 3);
    }
  } else if (op >= 32 && op <= 39) {
    info.scalar_reads = source;
    info.scalar_loads = target & ~1U;
    info.load = 1;
  } else if (op >= 40 && op <= 43) {
    info.scalar_reads = source | target;
    info.store = 1;
  } else if (op == 0x32 || op == 0x3a) {
    // The transposed memory forms access a group of eight vector registers.
    const uint32_t registers = rd == 11 ? 255U << (rt & ~7U) : target;
    info.scalar_reads = source;
    if (op == 0x32) {
      info.load = 1;
      info.vector_writes = registers;
      info.vnop_conflict = rd == 11;
    } else {
      info.store = 1;
      info.vector_reads = registers;
    }
  }
  return info;
}

static inline int issue_pair(const struct issue_op *first, const struct issue_op *second) {
  if (first->vector == second->vector || first->branch) return 0;
  if (first->vector_writes & (second->vector_reads | second->vector_writes)) return 0;
  if (first->control_writes & (second->control_reads | second->control_writes)) return 0;
  return !(first->vector_writes & second->element_mask) || (second->vnop && !first->vnop_conflict);
}

static inline int local_instruction(uint32_t word) {
  const unsigned op = word >> 26, function = word & 63;
  if (op == 0)
    return function <= 7 || (function >= 32 && function <= 39) || function == 42 || function == 43;
  // Immediate arithmetic, COP2 arithmetic/transfers and SP-local memory.
  return (op >= 8 && op <= 15) || op == 0x12 || (op >= 32 && op <= 43) || op == 0x32 || op == 0x3a;
}

static inline int local_branch(uint32_t word) {
  const unsigned op = word >> 26;
  return (op >= 1 && op <= 7) || (op == 0 && ((word & 63) == 8 || (word & 63) == 9));
}

