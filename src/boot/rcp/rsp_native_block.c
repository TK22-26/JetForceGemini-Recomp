// The native microcode compiler shares the pinned vector, memory and branch
// operations. This translation unit takes the place of the pinned pipeline.c.
#include "rsp/pipeline.c"
#include "rsp_native_block.h"

struct JfgNativeRspKernel {
  unsigned start, count;
  void (*execute)(struct rsp *, unsigned pc);
};

static __forceinline void prepare_local(struct rsp *sp, unsigned pc, int memory_pending) {
  struct rsp_pipeline *p = &sp->pipeline;
  sp->regs[p->dfwb_latch.result.dest] = p->dfwb_latch.result.result;
  if (memory_pending) {
    rsp_df_stage(sp);
  } else {
    p->dfwb_latch.common = p->exdf_latch.common;
    p->dfwb_latch.result = p->exdf_latch.result;
  }
  p->exdf_latch.common.pc = pc;
  p->exdf_latch.result.dest = RSP_REGISTER_R0;
  p->exdf_latch.request.type = RSP_MEM_REQUEST_NONE;
}

static __forceinline uint32_t scalar_operand(const struct rsp *sp, unsigned reg) {
  if (!reg) return 0;
  const struct rsp_result forward = sp->pipeline.dfwb_latch.result;
  return forward.dest == reg ? forward.result : sp->regs[reg];
}
static __forceinline void scalar_op(struct rsp *sp, unsigned pc, uint32_t word,
    rsp_function operation, int memory_pending) {
  prepare_local(sp, pc, memory_pending);
  // Preserve the pinned pipeline's stored R0 as well as its two forwarded operands.
  if (sp->pipeline.dfwb_latch.result.dest) sp->regs[0] = 0;
  operation(sp, word, scalar_operand(sp, GET_RS(word)), scalar_operand(sp, GET_RT(word)));
}
static __forceinline void vector_op(struct rsp *sp, unsigned pc, uint32_t word,
    rsp_vector_function operation, int memory_pending) {
  prepare_local(sp, pc, memory_pending);
  const rsp_vect_t vs = rsp_vect_load_unshuffled_operand(sp->cp2.regs[GET_VS(word)].e);
  const rsp_vect_t vt = rsp_vect_load_and_shuffle_operand(sp->cp2.regs[GET_VT(word)].e, GET_E(word));
  rsp_vect_write_operand(sp->cp2.regs[GET_VD(word)].e, operation(sp, word, vt, vs, rsp_vzero()));
}
static __forceinline void load_bubble(struct rsp *sp, unsigned pc) {
  prepare_local(sp, pc, 1);
  if (sp->pipeline.dfwb_latch.result.dest) sp->regs[0] = 0;
  sp->pipeline.exdf_latch.result.result = 0;
}
static __forceinline void finish_local(struct rsp *sp, unsigned pc, uint32_t word,
                                       struct rsp_opcode opcode) {
  struct rsp_pipeline *p = &sp->pipeline;
  p->rdex_latch.common.pc = pc;
  p->rdex_latch.opcode = opcode;
  p->rdex_latch.iw = word;
  p->ifrd_latch.pc = (pc + 4) & 4095;
  rsp_if_stage(sp);
  // The last instruction may branch or leave a pending load-use bubble.
  rsp_cycle(sp);
}
#include "jfg_rsp_native_kernels.inc"

const struct JfgNativeRspKernel *jfg_find_native_rsp_kernel(const uint32_t *words, unsigned count) {
  if (count < 4) return NULL;
  const unsigned bucket = ((words[0] >> 5) ^ (words[1] >> 11) ^ words[1]) & 255;
  for (unsigned i = native_buckets[bucket]; i < native_buckets[bucket + 1]; ++i) {
    const struct JfgNativeRspKernel *k = &native_kernels[i];
    if (k->count == count && !memcmp(words, native_words + k->start, count * sizeof(*words))) return k;
  }
  return NULL;
}

int jfg_run_native_rsp_kernel(struct rsp *sp, const struct JfgNativeRspKernel *k) {
  if (!k) return 0;
  const unsigned pc = sp->pipeline.rdex_latch.common.pc;
  const struct rsp_opcode *ops = native_opcodes + k->start;
  // DMA may change already-fetched words. Wrapping DMEM stores can modify
  // low IMEM without replacing its decoded opcode. Honor those latches.
  if (memcmp(ops, &sp->pipeline.rdex_latch.opcode, sizeof(*ops)) ||
      memcmp(ops + 1, &sp->pipeline.ifrd_latch.opcode, sizeof(*ops)) ||
      (pc < 128 && memcmp(ops, sp->opcode_cache + (pc >> 2), k->count * sizeof(*ops)))) return 0;
  k->execute(sp, pc);
  return 1;
}
