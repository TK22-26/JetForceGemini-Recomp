#pragma once
#include <stddef.h>
#include <stdint.h>
#include "display_work.h"
#include "raster_memory.h"

#ifdef __cplusplus
extern "C" {
#endif
struct JfgDpcRetirement { uint32_t address, at; };
// CPU-visible display processor state outlives an OSTask. Remaining
// deadlines are relative to the last SP break, in RCP cycles.
struct JfgDpcState {
  struct JfgDisplayWork display;
  struct JfgDpcRetirement retired[1024];
  uint32_t regs[8], visible, latch, start_valid, count;
  uint32_t packet_left, packet_length;
};
typedef int (*JfgRspProgress)(void *user, uint32_t cycles, uint32_t full_sync);
struct JfgRspMeasurement {
  struct JfgDpcState display_after_break;
  uint32_t break_cycles, full_sync_cycles, signals, yield_address, yield_size;
  uint32_t packets, transfer_words, read_words, written_words;
  uint32_t set_signals, clear_signals, current_reads, status_reads, raster_cycles;
  uint32_t pixels, spans, texture_bytes, dma_cycles, reused_cycles, full_sync_commands;
  uint8_t yield_data[4096];
};
// All images use native-endian 32-bit words. Writes are confined to scratch
// memory. The caller publishes accepted yield data at the guest SP interrupt.
int jfg_measure_original_rsp(const uint8_t *sp_image, uint32_t pc, uint32_t status,
    const uint8_t *snapshot, size_t length, uint32_t yield_cycle, unsigned timed_devices,
    const struct JfgDpcState *initial, uint32_t idle_cycles,
    JfgRspProgress progress, void *user,
    struct JfgRspMeasurement *result);
// A history belongs to one immutable launch image. A single device worker
// may reuse its earlier pipeline state when the CPU asserts SIG0.
struct JfgRspHistory;
struct JfgRspHistory *jfg_rsp_history_create(void);
void jfg_rsp_history_destroy(struct JfgRspHistory *history);
typedef int (*JfgRspBusSample)(void *user, uint32_t cycles, struct JfgRdramPressure *pressure);
int jfg_measure_rsp_with_bus(const uint8_t *sp_image, uint32_t pc, uint32_t status,
    const uint8_t *snapshot, size_t length, uint32_t yield_cycle, unsigned timed_devices,
    const struct JfgDpcState *initial, uint32_t idle_cycles,
    JfgRspProgress progress, void *user, struct JfgRspHistory *history,
    const struct JfgRasterMemory *raster_in, struct JfgRasterMemory **raster_out,
    JfgRspBusSample bus_sample, void *bus_user, struct JfgRspMeasurement *result);
int jfg_measure_rsp_with_raster(const uint8_t *sp_image, uint32_t pc, uint32_t status,
    const uint8_t *snapshot, size_t length, uint32_t yield_cycle, unsigned timed_devices,
    const struct JfgDpcState *initial, uint32_t idle_cycles,
    JfgRspProgress progress, void *user, struct JfgRspHistory *history,
    const struct JfgRasterMemory *raster_in, struct JfgRasterMemory **raster_out,
    struct JfgRspMeasurement *result);
int jfg_measure_rsp_with_history(const uint8_t *sp_image, uint32_t pc, uint32_t status,
    const uint8_t *snapshot, size_t length, uint32_t yield_cycle, unsigned timed_devices,
    const struct JfgDpcState *initial, uint32_t idle_cycles,
    JfgRspProgress progress, void *user,
    struct JfgRspHistory *history, struct JfgRspMeasurement *result);
#ifdef JFG_RSP_PATH_COUNTERS
// Analysis builds only: where the timing model spends its cycles.
struct JfgRspPathCounters {
  uint64_t loop_cycles, issue_calls, issue_refill, issue_stall, issue_rsp_cycles, issue_paired;
  uint64_t unaligned_cycles, block_attempts, refuse_state, refuse_fetch, refuse_short, refuse_deadline,
      refuse_low_memory, block_decodes, native_blocks, native_ticks, native_instructions,
      fallback_blocks, fallback_ticks, fallback_instructions, poll_watch_cycles;
  uint64_t raster_rows, raster_pixels;
};
extern struct JfgRspPathCounters jfg_rsp_path_counters;
#define JFG_RSP_COUNT(field, n) (jfg_rsp_path_counters.field += (uint64_t)(n))
#else
#define JFG_RSP_COUNT(field, n) ((void)0)
#endif
#ifdef __cplusplus
}
#endif
