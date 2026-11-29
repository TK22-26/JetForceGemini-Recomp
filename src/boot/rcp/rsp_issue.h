#pragma once
#include "rsp_instruction.h"
#ifndef JFG_RSP_COUNT
#define JFG_RSP_COUNT(field, n) ((void)0)
#endif
#ifdef JFG_RSP_NATIVE_BLOCKS
#include "rsp_native_block.h"
#endif

// Clock the pinned functional pipeline at RSP scalar/vector issue boundaries.
// See the SGI RSP Programmer's Guide, sections on SU/VU interaction and
// pipeline hazards. Register masks describe issue dependencies only.
struct issue_stage {
  uint32_t scalar_loads, vector_writes;
  unsigned load;
};

struct issue_clock {
  struct issue_stage prior[3];
  unsigned delay_slot, taken, single_target, refill;
};

static void advance_issue(struct issue_clock *clock, struct issue_stage stage) {
  clock->prior[2] = clock->prior[1];
  clock->prior[1] = clock->prior[0];
  clock->prior[0] = stage;
}

static int internal_load_bubble(const struct rsp *sp) {
  const struct rsp_opcode *op = &sp->pipeline.rdex_latch.opcode;
  // CEN64 injects SLL with flags zero on a stalled decode. A real SLL
  // (including NOP) has NEEDRT. Issue dependencies account for that stall.
  return op->id == RSP_OPCODE_SLL && op->flags == 0;
}

static uint32_t branch_operand(const struct rsp *sp, unsigned reg) {
  const struct rsp_result *forward = &sp->pipeline.dfwb_latch.result;
  if (!reg) return 0;
  return reg == forward->dest ? forward->result : sp->regs[reg];
}

static unsigned issue_branch_taken(const struct rsp *sp, uint32_t word, unsigned pc) {
  if (sp->pipeline.ifrd_latch.common.pc != ((pc + 8) & 4095)) return 1;
  // A taken branch to the fallthrough address still refills the pipe.
  // The branch just executed. DF/WB still holds its forwarded operand.
  const unsigned op = word >> 26;
  if (op == 0 || op == 2 || op == 3) return 1;
  const int32_t rs = (int32_t)branch_operand(sp, (word >> 21) & 31);
  const unsigned rt = (word >> 16) & 31;
  if (op == 1) return (rt & 1) ? rs >= 0 : rs < 0;
  if (op == 6 || op == 7) return op == 6 ? rs <= 0 : rs > 0;
  if ((word & 0xffff) != 1) return 0;
  const uint32_t other = branch_operand(sp, rt);
  return op == 4 ? (uint32_t)rs == other : (uint32_t)rs != other;
}

// Cache issue dependencies rather than architectural results. Delay slots and
// odd branch targets need a separate single-instruction plan. The fetched
// words validate each entry even when DMA replaces the microcode at that PC.
struct issue_group {
  uint32_t word, next_word;
  uint32_t scalar_reads, vector_reads;
  struct issue_stage result;
  unsigned store, paired, branch_slot;
};
struct issue_group_cache {
  struct issue_group pair_allowed[1024], single[1024];
};
static void decode_group(struct issue_group *group, uint32_t word, uint32_t next, unsigned allow_pair) {
  const struct issue_op first = decode_issue(word);
  struct issue_op second = {0};
  group->paired = 0;
  if (allow_pair && !first.branch) {
    const struct issue_op candidate = decode_issue(next);
    if (issue_pair(&first, &candidate)) {
      second = candidate;
      group->paired = 1;
    }
  }
  group->scalar_reads = first.scalar_reads | second.scalar_reads;
  group->vector_reads = first.vector_reads | second.vector_reads;
  group->store = first.store || second.store;
  group->branch_slot = first.branch ? 1 : second.branch ? 2 : 0;
  group->result.scalar_loads = first.scalar_loads | second.scalar_loads;
  group->result.vector_writes = first.vector_writes | second.vector_writes;
  group->result.load = first.load | second.load;
  group->word = word;
  group->next_word = next;
}
static int issue_stalled(const struct issue_group *group, const struct issue_stage prior[3]) {
  return (group->scalar_reads & (prior[0].scalar_loads | prior[1].scalar_loads)) ||
      (group->vector_reads & (prior[0].vector_writes | prior[1].vector_writes | prior[2].vector_writes)) ||
      (group->store && prior[1].load);
}

static void rsp_issue_cycle(struct rsp *sp, struct issue_clock *clock, struct issue_group_cache *cache) {
  const struct issue_stage idle = {0};
  JFG_RSP_COUNT(issue_calls, 1);
  if (clock->refill) {
    JFG_RSP_COUNT(issue_refill, 1);
    clock->refill = 0;
    advance_issue(clock, idle);
    return;
  }
  if (internal_load_bubble(sp)) rsp_cycle(sp);
  const unsigned pc = sp->pipeline.rdex_latch.common.pc & 4095;
  const unsigned next_pc = sp->pipeline.ifrd_latch.common.pc & 4095;
  const uint32_t word = sp->pipeline.rdex_latch.iw, next_word = sp->pipeline.ifrd_latch.iw;
  const unsigned pair = !clock->delay_slot && !clock->single_target && next_pc == ((pc + 4) & 4095);
  struct issue_group *group = &(pair ? cache->pair_allowed : cache->single)[pc >> 2];
  if (group->word != word || (pair && group->next_word != next_word))
    decode_group(group, word, next_word, pair);
  const struct issue_stage *prior = clock->prior;
  if (issue_stalled(group, prior)) {
    JFG_RSP_COUNT(issue_stall, 1);
    advance_issue(clock, idle);
    return;
  }
  JFG_RSP_COUNT(issue_rsp_cycles, 1 + group->paired);
  JFG_RSP_COUNT(issue_paired, group->paired);
  rsp_cycle(sp);
  if (group->paired && !(sp->regs[RSP_CP0_REGISTER_SP_STATUS] & 1)) {
    if (internal_load_bubble(sp)) rsp_cycle(sp);
    rsp_cycle(sp);
  }
  advance_issue(clock, group->result);
  clock->refill = clock->delay_slot && clock->taken;
  clock->single_target = clock->refill && (next_pc & 4);
  clock->delay_slot = group->branch_slot != 0;
  if (clock->delay_slot) {
    const unsigned first = group->branch_slot == 1;
    clock->taken = issue_branch_taken(sp, first ? word : next_word, first ? pc : next_pc);
  }
}

// Outside a device event the functional pipeline is independent of the
// scalar/vector scoreboard. Execute straight-line issue groups together when
// their fetched instructions and entry scoreboard match a previously decoded
// block. Native kernels and the fallback both preserve pipeline and DMEM state.
struct issue_block {
  uint32_t words[issue_block_words + 1];
  struct issue_stage before[3], after[3];
  unsigned instructions, ticks, checked, writes_memory, ends_in_branch;
#ifdef JFG_RSP_NATIVE_BLOCKS
  const struct JfgNativeRspKernel *kernel;
#endif
};

// A loop can reach the same instructions with two different sets of
// outstanding loads. Each plan keeps the entry scoreboard it was proven for.
struct issue_block_set {
  struct issue_block primary, alternate;
};

static void decode_block(struct issue_block *block, const struct issue_clock *entry,
                         const uint8_t *imem, unsigned available) {
  const struct issue_stage idle = {0};
  struct issue_clock clock = *entry;
  unsigned used = 0, ticks = 0;
  block->writes_memory = 0;
  block->ends_in_branch = 0;
  const unsigned count = available < issue_block_words + 1 ? available : issue_block_words + 1;
  memcpy(block->words, imem, count * sizeof(uint32_t));
  while (used + 1 < count && used < issue_block_words - 1) {
    const uint32_t first = block->words[used], next = block->words[used + 1];
    block->checked = used + 2;
    if (!local_instruction(first) && !local_branch(first)) break;
    struct issue_group group;
    decode_group(&group, first, next, 1);
    if (group.paired && !local_instruction(next) && !local_branch(next)) break;
    const unsigned first_op = first >> 26, next_op = next >> 26;
    if ((first_op >= 40 && first_op <= 43) || first_op == 0x3a ||
        (group.paired && ((next_op >= 40 && next_op <= 43) || next_op == 0x3a)))
      block->writes_memory = 1;
    while (issue_stalled(&group, clock.prior)) {
      advance_issue(&clock, idle);
      ++ticks;
    }
    advance_issue(&clock, group.result);
    ++ticks;
    used += 1 + group.paired;
    if (group.branch_slot) {
      block->ends_in_branch = 1;
      break;
    }
  }
  block->instructions = used;
  block->ticks = ticks;
  memcpy(block->before, entry->prior, sizeof(block->before));
  memcpy(block->after, clock.prior, sizeof(block->after));
}

static unsigned run_issue_block(struct rsp *sp, struct issue_clock *clock,
                                struct issue_block_set *blocks, unsigned before_event) {
  const unsigned pc = sp->pipeline.rdex_latch.common.pc & 4095;
  // Some pinned-core local memory stores can straddle the end of DMEM.
  // Low IMEM is safe when neither an in-flight store nor this block can write it.
  if (pc > 4080 || clock->delay_slot || clock->refill || clock->single_target ||
      internal_load_bubble(sp) || sp->pipeline.ifrd_latch.common.pc != pc + 4 ||
      sp->pipeline.ifrd_latch.pc != ((pc + 8) & 4095) ||
      sp->pipeline.dfwb_latch.result.dest == RSP_CP0_REGISTER_SP_STATUS ||
      sp->pipeline.exdf_latch.result.dest == RSP_CP0_REGISTER_SP_STATUS) { JFG_RSP_COUNT(refuse_state, 1); return 0; }
  struct issue_block *block = &blocks[pc >> 4].primary;
  struct issue_block *other = &blocks[pc >> 4].alternate;
  if (other->checked && !memcmp(other->before, clock->prior, sizeof(other->before))) {
    struct issue_block *swap = block;
    block = other;
    other = swap;
  }
  const uint8_t *imem = sp->mem + 4096 + pc;
  uint32_t fetched[2];
  memcpy(fetched, imem, sizeof(fetched));
  if (fetched[0] != sp->pipeline.rdex_latch.iw || fetched[1] != sp->pipeline.ifrd_latch.iw) { JFG_RSP_COUNT(refuse_fetch, 1); return 0; }
  const int same_code = block->checked &&
      !memcmp(block->words, imem, block->checked * sizeof(uint32_t));
  if (same_code && block->instructions < 4) { JFG_RSP_COUNT(refuse_short, 1); return 0; }
  if (!same_code || memcmp(block->before, clock->prior, sizeof(block->before))) {
    if (same_code && !other->checked) block = other;
    JFG_RSP_COUNT(block_decodes, 1);
    decode_block(block, clock, imem, (4096 - pc) / 4);
#ifdef JFG_RSP_NATIVE_BLOCKS
    block->kernel = jfg_find_native_rsp_kernel(block->words, block->instructions);
#endif
  }
  if (block->instructions < 4) { JFG_RSP_COUNT(refuse_short, 1); return 0; }
  if (block->ticks >= before_event) { JFG_RSP_COUNT(refuse_deadline, 1); return 0; }
  if (pc < 128 && (block->writes_memory || sp->pipeline.exdf_latch.request.type != RSP_MEM_REQUEST_NONE)) {
    JFG_RSP_COUNT(refuse_low_memory, 1); return 0; }
#ifdef JFG_RSP_NATIVE_BLOCKS
  if (jfg_run_native_rsp_kernel(sp, block->kernel)) {
    JFG_RSP_COUNT(native_blocks, 1); JFG_RSP_COUNT(native_ticks, block->ticks);
    JFG_RSP_COUNT(native_instructions, block->instructions);
  } else
#endif
  {
    JFG_RSP_COUNT(fallback_blocks, 1); JFG_RSP_COUNT(fallback_ticks, block->ticks);
    JFG_RSP_COUNT(fallback_instructions, block->instructions);
    for (unsigned i = 0; i < block->instructions; ++i) {
      if (internal_load_bubble(sp)) rsp_cycle(sp);
      rsp_cycle(sp);
    }
  }
  memcpy(clock->prior, block->after, sizeof(block->after));
  if (block->ends_in_branch) {
    // The functional core has evaluated the branch. Its delay slot and any
    // refill belong to the next issue group, as in single-instruction execution.
    const unsigned last = block->instructions - 1U;
    clock->delay_slot = 1;
    clock->taken = issue_branch_taken(sp, block->words[last], pc + 4U * last);
  }
  return block->ticks;
}
