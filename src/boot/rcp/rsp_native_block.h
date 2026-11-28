#pragma once
#include <stdint.h>

struct rsp;
struct JfgNativeRspKernel;
// Resolve only exact local instruction sequences. The caller owns issue timing,
// deadlines and the decision to enter the block.
const struct JfgNativeRspKernel *jfg_find_native_rsp_kernel(const uint32_t *words, unsigned count);
int jfg_run_native_rsp_kernel(struct rsp *sp, const struct JfgNativeRspKernel *kernel);
