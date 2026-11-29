// Compile local instruction sequences from a privately supplied RSP program.
// Kernel selection in the runtime verifies the fetched words and opcode state.
#include "common.h"
#include "rsp/decoder.h"
#include "rsp_instruction.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RSP_BUILD_OP(name, function, flags) #function
#include "rsp/opcodes_priv.h"
#define X(op) op,
static const char *const scalar_names[] = {
#include "rsp/opcodes.md"
};
static const char *const vector_names[] = {
#include "rsp/vector_opcodes.md"
};
#undef X

struct instruction {
  uint32_t word;
  struct rsp_opcode op;
  const char *handler;
  unsigned block_size;
};

static int local_word(uint32_t word) { return local_instruction(word) || local_branch(word); }

static unsigned block_size(const struct instruction *code, unsigned available) {
  unsigned used = 0;
  // The live block checks one lookahead instruction for issue pairing.
  while (used + 1 < available && used < issue_block_words - 1) {
    const uint32_t first = code[used].word, next = code[used + 1].word;
    if (!local_word(first)) break;
    const struct issue_op a = decode_issue(first), b = decode_issue(next);
    const int paired = issue_pair(&a, &b);
    if (paired && !local_word(next)) break;
    used += 1 + paired;
    if (a.branch || (paired && b.branch)) break;
  }
  if (used < 4) return 0;
  for (unsigned i = 0; i + 1 < used; ++i)
    if (!strcmp(code[i].handler, "INVALID") || !strcmp(code[i].handler, "VINVALID")) return 0;
  return used;
}

static void declare_handlers(FILE *out, const char *const *names, unsigned count, int vector) {
  for (unsigned i = 0; i < count; ++i)
    fprintf(out, vector ? "rsp_vect_t RSP_%s(struct rsp *, uint32_t, rsp_vect_t, rsp_vect_t, rsp_vect_t);\n"
                        : "void RSP_%s(struct rsp *, uint32_t, uint32_t, uint32_t);\n", names[i]);
}

static void emit_kernel(FILE *out, const struct instruction *code, unsigned start, unsigned count) {
  fprintf(out, "static void block_%u(struct rsp *sp, unsigned pc) {\n", start);
  for (unsigned i = 0; i + 1 < count; ++i) {
    const struct instruction *op = &code[start + i], *next = op + 1;
    const int memory = !i || ((op[-1].op.flags & (OPCODE_INFO_LOAD | OPCODE_INFO_STORE)) != 0);
    fprintf(out, "  %s_op(sp, pc + %u, 0x%08xu, RSP_%s, %d);\n",
            (op->op.flags & OPCODE_INFO_VECTOR) ? "vector" : "scalar", 4 * i, op->word, op->handler, memory);
    if (!(op->op.flags & OPCODE_INFO_LOAD)) continue;
    const unsigned rs = (next->op.flags & OPCODE_INFO_NEEDRS) ? GET_RS(next->word) : 0;
    const unsigned rt = (next->op.flags & OPCODE_INFO_NEEDRT) ? GET_RT(next->word) : 0;
    if (rs || rt) {
      fprintf(out, "  if (sp->pipeline.exdf_latch.result.dest == %uu", rs ? rs : rt);
      if (rs && rt && rs != rt) fprintf(out, " || sp->pipeline.exdf_latch.result.dest == %uu", rt);
      fprintf(out, ") load_bubble(sp, pc + %u);\n", 4 * (i + 1));
    }
  }
  const unsigned end = start + count - 1;
  fprintf(out, "  finish_local(sp, pc + %u, 0x%08xu, native_opcodes[%u]);\n}\n",
          4 * (count - 1), code[end].word, end);
}

static void emit(FILE *out, struct instruction *code, unsigned count) {
  declare_handlers(out, scalar_names, NUM_RSP_OPCODES, 0);
  declare_handlers(out, vector_names, NUM_RSP_VECTOR_OPCODES, 1);
  fputs("static const uint32_t native_words[] = {\n", out);
  for (unsigned i = 0; i < count; ++i) fprintf(out, "  0x%08xu,\n", code[i].word);
  fputs("};\nstatic const struct rsp_opcode native_opcodes[] = {\n", out);
  for (unsigned i = 0; i < count; ++i) fprintf(out, "  {%uu, %uu},\n", code[i].op.id, code[i].op.flags);
  fputs("};\n", out);
  for (unsigned i = 0; i < count; ++i)
    if (code[i].block_size) emit_kernel(out, code, i, code[i].block_size);
  unsigned buckets[257], emitted = 0;
  fputs("static const struct JfgNativeRspKernel native_kernels[] = {\n", out);
  for (unsigned bucket = 0; bucket < 256; ++bucket) {
    buckets[bucket] = emitted;
    for (unsigned i = 0; i + 1 < count; ++i) {
      if (!code[i].block_size) continue;
      const unsigned key = ((code[i].word >> 5) ^ (code[i+1].word >> 11) ^ code[i+1].word) & 255;
      if (key == bucket) {
        fprintf(out, "  {%uu, %uu, block_%u},\n", i, code[i].block_size, i);
        ++emitted;
      }
    }
  }
  if (!emitted) fputs("  {0, 0, NULL}\n", out);
  buckets[256] = emitted;
  fputs("};\nstatic const unsigned native_buckets[257] = {\n", out);
  for (unsigned i = 0; i <= 256; ++i) fprintf(out, "%u,%s", buckets[i], i % 16 == 15 ? "\n" : " ");
  fputs("\n};\n", out);
}

static int append_program(const char *path, struct instruction **storage, unsigned *count) {
  FILE *in = fopen(path, "rb");
  if (!in) return 0;
  if (fseek(in, 0, SEEK_END)) { fclose(in); return 0; }
  const long bytes = ftell(in);
  if (bytes < 16 || bytes > 65536 || (bytes & 3) || fseek(in, 0, SEEK_SET)) {
    fclose(in);
    return 0;
  }
  const unsigned words = (unsigned)bytes / 4;
  struct instruction *expanded = realloc(*storage, (*count + words) * sizeof(*expanded));
  if (!expanded) { fclose(in); return 0; }
  *storage = expanded;
  struct instruction *program = expanded + *count;
  for (unsigned i = 0; i < words; ++i) {
    uint8_t b[4];
    if (fread(b, 1, 4, in) != 4) { fclose(in); return 0; }
    program[i].word = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
    program[i].op = *rsp_decode_instruction(program[i].word);
    const struct rsp_opcode op = program[i].op;
    program[i].handler = (op.flags & OPCODE_INFO_VECTOR) ? vector_names[op.id] : scalar_names[op.id];
    program[i].block_size = 0;
  }
  fclose(in);
  // DMA entry alignment and lookahead are relative to this program. A block
  // cannot consume an instruction from the next independent microcode image.
  for (unsigned i = 0; i + 1 < words; i += 2)
    program[i].block_size = block_size(program + i, words - i);
  *count += words;
  return 1;
}

int main(int argc, char **argv) {
  if (argc != 3 && argc != 4) return 1;
  struct instruction *code = NULL;
  unsigned count = 0;
  if (!append_program(argv[1], &code, &count) ||
      (argc == 4 && !append_program(argv[3], &code, &count))) {
    free(code);
    return 1;
  }
  FILE *out = fopen(argv[2], "wb");
  if (!out) { free(code); return 1; }
  emit(out, code, count);
  free(code);
  const int failed = ferror(out);
  return fclose(out) || failed;
}
