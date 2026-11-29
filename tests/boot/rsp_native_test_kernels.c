// Compile the production executor with a synthetic kernel table. Its names
// are distinct from the native library so the reference can use rsp_cycle.
#define rsp_cycle_ jfg_test_rsp_cycle_
#define rsp_pipeline_init jfg_test_rsp_pipeline_init
#define jfg_find_native_rsp_kernel jfg_test_find_kernel
#define jfg_run_native_rsp_kernel jfg_test_run_kernel
#include "../../src/boot/rcp/rsp_native_block.c"
