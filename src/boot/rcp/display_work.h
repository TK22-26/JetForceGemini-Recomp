#pragma once
#include <stdint.h>

// Marginal RCP clocks per 64-bit RDRAM transfer, in thousandths of a
// clock, relative to the video-on calibration used by the device fixtures.
struct JfgRdramPressure { int32_t read, write;
  uint32_t banked;
  int32_t bank[8];
  int32_t raster_write;
  int32_t dma_read, dma_write;
  uint32_t dma_override;
  int32_t texture_read;
  uint32_t texture_override;
  // Incremental DPC command-fetch clocks per word, in thousandths.
  uint32_t command_read, command_bank[8];
  int32_t fill_write;
  uint32_t separate_clients; };
enum { JFG_RDRAM_WINDOW = 32768, JFG_RDRAM_FIRST_WINDOW = 8192, JFG_RSP_PROGRESS_INTERVAL = 4096,
       JFG_RSP_LIVE_CHECKPOINT_INTERVAL = 32768, JFG_RSP_CYCLE_LIMIT = 12500000 };
// There is no CPU observation at task launch. Sample the initial burst
// before switching to the normal service interval for the remainder.
static inline uint32_t jfg_rdram_window_index(uint32_t tick) {
  return tick < JFG_RDRAM_FIRST_WINDOW ? 0 : 1 + (tick - JFG_RDRAM_FIRST_WINDOW) / JFG_RDRAM_WINDOW;
}
static inline uint32_t jfg_rdram_window_start(uint32_t index) {
  return index ? JFG_RDRAM_FIRST_WINDOW + (index - 1) * JFG_RDRAM_WINDOW : 0;
}

// Sum the marginal service for a contiguous run of aligned 64-bit transfers.
static inline int64_t jfg_rdram_bank_cost(const struct JfgRdramPressure *pressure,
                                           uint32_t address, uint32_t beats) {
  int64_t cost = 0;
  address &= ~7U;
  while (beats) {
    const uint32_t available = (0x100000U - (address & 0xfffffU)) / 8;
    const uint32_t take = beats < available ? beats : available;
    cost += (int64_t)take * pressure->bank[(address >> 20) & 7U];
    address += take * 8;
    beats -= take;
  }
  return cost;
}
static inline uint32_t jfg_rdram_service(uint32_t baseline, uint32_t reads, uint32_t writes,
                                         const struct JfgRdramPressure *pressure, int64_t bank_cost) {
  const int64_t delta = (int64_t)reads * pressure->read + (int64_t)writes * pressure->write + bank_cost;
  const int64_t cycles = (int64_t)baseline + (delta >= 0 ? delta + 500 : delta - 500) / 1000;
  return cycles > 0 ? (uint32_t)cycles : 1;
}

// Display-processor work in RCP clocks. Geometry and texture coordinates
// are the original emitted RDP packets, before RT64 or host presentation.
struct JfgDisplayWork {
  uint64_t mode, packet[22];
  uint32_t ready, sync, pixels, spans, tex_bytes;
  uint32_t command_fetch_milliclocks;
  uint32_t color, depth, texture_bits, primitive_z, fill_color;
  uint32_t depth_write_beats, color_write_beats, depth_read_beats;
  uint16_t width, texture_width;
  uint32_t texture_address;
  uint16_t scissor[4];
  uint8_t field_enable, field_odd, color_bits;
};
static inline uint32_t jfg_display_fetch_cost(uint32_t address, const struct JfgRdramPressure *pressure) {
  return pressure->command_read + pressure->command_bank[(address >> 20) & 7U];
}
// Charge the original command source address before advancing DPC_CURRENT.
static inline void jfg_display_fetch_word(struct JfgDisplayWork *work, uint32_t address,
                                         const struct JfgRdramPressure *pressure) {
  work->command_fetch_milliclocks += jfg_display_fetch_cost(address, pressure);
}
#ifdef __cplusplus
extern "C" {
#endif
struct JfgRasterTarget;
uint32_t jfg_display_issue_bus(struct JfgDisplayWork *work, unsigned words, uint32_t now,
    struct JfgRasterTarget *target, int xbus, struct JfgRdramPressure pressure);
uint32_t jfg_display_issue_memory(struct JfgDisplayWork *work, unsigned words, uint32_t now,
                                  struct JfgRasterTarget *target, int xbus);
uint32_t jfg_display_issue(struct JfgDisplayWork *work, unsigned words, uint32_t now);
#ifdef __cplusplus
}
#endif
