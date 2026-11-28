#include "original_rsp.h"
#include "display_work.h"
#include "rsp/decoder.h"
#include <malloc.h>
#include <intrin.h>
#include "common.h"
#include "bus/address.h"
#include "bus/controller.h"
#include "rsp/cpu.h"
#include "rsp/interface.h"
#include "rdp/interface.h"
#include "vr4300/interface.h"
#include "rsp_issue.h"

// The pinned RSP core calls the bus through its owning device. Keep RAM,
// DMA and DP state private to this measurement, including concurrent boots.
#ifdef JFG_RSP_PATH_COUNTERS
struct JfgRspPathCounters jfg_rsp_path_counters;
#endif
struct poll_sample;
// The SP can submit another word while the display processor is still
// drawing. Preserve the fetched word and its source until service starts.
struct display_word {
  uint64_t bits;
  uint32_t submitted, fetch_cost;
  uint8_t part, length, xbus;
};
struct task_bus {
  struct bus_controller bus;
  struct rsp sp;
  struct JfgRspMeasurement *result;
  const uint8_t *snapshot;
  uint8_t *pages[2048];
  uint16_t dirty[2048];
  unsigned dirty_count;
  size_t words;
  uint32_t ticks, dp[8], start_valid, packet_left, packet_length;
  uint32_t fault, timed_devices, visible, latch_cycle;
  struct JfgDisplayWork display;
  // Queued words retire in issue order. XBUS can address at most 4 KiB.
  struct JfgDpcRetirement retire[1024];
  uint32_t head, tail;
  struct display_word words_queued[1024];
  uint32_t service_head, service_before, latch_word;
  struct { uint32_t ram, cache, length, until, write; } dma[2];
  unsigned dma_count;
  struct issue_clock issue;
  struct poll_sample *poll;
  struct JfgRdramPressure pressure;
  JfgRspBusSample bus_sample;
  void *bus_user;
  uint32_t pressure_tick;
  int pressure_pending;
  struct JfgRasterTarget raster;
  uint64_t raster_launch_versions;
  // RDRAM pages this task created or copied on write (inherited by checkpoints).
  uint64_t page_versions;
};
// Written RDRAM pages are shared copy-on-write between a task and its
// checkpoints, like raster pages: a checkpoint takes references, and the task
// copies a page only when it next writes a shared one. A reference count
// precedes each 4 KiB page in one allocation.
enum { page_header = 64 };
static uint8_t *page_allocate(void) {
  uint8_t *block = malloc(page_header + 4096);
  if (!block) return NULL;
  *(volatile long *)block = 1;
  return block + page_header;
}
static volatile long *page_owners(uint8_t *page) { return (volatile long *)(page - page_header); }
static void page_release(uint8_t *page) {
  if (page && !_InterlockedDecrement(page_owners(page))) free(page - page_header);
}
// A pure status-polling loop can repeat while the emulated device is busy.
// Skip complete, identical iterations only up to the next observable event.
struct poll_sample {
  struct rsp_pipeline pipeline;
  struct issue_clock issue;
  uint32_t regs[NUM_RSP_REGISTERS];
  uint32_t cycle, reads, status_reads, head, tail, pc;
  int watching, observed;
};

// A local RSP instruction can retire before this window's CPU traffic is
// available. Only DMA timing, command fetches and display issue consume it.
static int require_bus_pressure(struct task_bus *task) {
  if (!task->pressure_pending) return 1;
  if (!task->bus_sample(task->bus_user, task->pressure_tick, &task->pressure)) {
    task->fault = 1;
    return 0;
  }
  task->pressure_pending = 0;
  return 1;
}

static int pure_poll_instruction(uint32_t word) {
  unsigned op = word >> 26;
  if (op == 0) {
    const unsigned fn = word & 63;
    return fn <= 7 || fn == 8 || fn == 9 || (fn >= 32 && fn <= 39) || fn == 42 || fn == 43;
  }
  if (op >= 1 && op <= 15) return 1;
  const unsigned reg = (word >> 11) & 31;
  return op == 16 && ((word >> 21) & 31) == 0 &&
      ((reg >= 4 && reg <= 6) || reg == 10 || reg == 11);
}

static void check_poll(struct task_bus *t, struct poll_sample *p, uint32_t yield_cycle) {
  // ticks is the start of the next SP clock. Do not cross device retirement,
  // a yield, a host progress notification, the task limit or a checkpoint.
  if (!(t->ticks & 4095U)) { p->watching = 0; return; }
  uint32_t bound = t->ticks | 4095U;
  if (bound >= JFG_RSP_CYCLE_LIMIT) bound = JFG_RSP_CYCLE_LIMIT - 1U;
  if (yield_cycle >= t->ticks && yield_cycle < bound) bound = yield_cycle;
  if (t->head != t->tail) {
    uint32_t at = t->retire[t->head & 1023].at;
    if (at <= t->ticks) { p->watching = 0; return; }
    if (at <= bound) bound = at - 1;
  }
  if (t->latch_cycle > t->ticks && t->latch_cycle <= bound) bound = t->latch_cycle - 1;
  if (t->dma_count && t->dma[0].until <= bound) bound = t->dma[0].until - 1;
  if (bound <= t->ticks || bound - t->ticks < 48) { p->watching = 0; return; }
  const uint32_t pc = t->sp.pipeline.rdex_latch.common.pc;
  if (p->watching && pc != p->pc) return;
  uint32_t distance = t->ticks - p->cycle;
  if (p->watching && distance && distance <= 32 && p->head == t->head && p->tail == t->tail &&
      memcmp(p->regs, t->sp.regs, sizeof(p->regs)) == 0 &&
      memcmp(&p->issue, &t->issue, sizeof(p->issue)) == 0 &&
      memcmp(&p->pipeline, &t->sp.pipeline, sizeof(p->pipeline)) == 0) {
    const uint32_t repeats = (bound - t->ticks) / distance;
    t->result->current_reads += repeats * (t->result->current_reads - p->reads);
    t->result->status_reads += repeats * (t->result->status_reads - p->status_reads);
    t->ticks += repeats * distance;
    p->watching = 0;
    return;
  }
  if (t->sp.pipeline.exdf_latch.request.type != RSP_MEM_REQUEST_NONE) { p->watching = 0; return; }
  p->cycle = t->ticks; p->pc = pc; p->head = t->head; p->tail = t->tail;
  p->reads = t->result->current_reads; p->status_reads = t->result->status_reads;
  p->pipeline = t->sp.pipeline;
  p->issue = t->issue;
  memcpy(p->regs, t->sp.regs, sizeof(p->regs));
  p->watching = 1;
}
// The pinned x64 RSP keeps registers, latches, decoded IMEM and vector state
// by value. Dispatch pointers refer to static functions. Rebind its two bus
// back-pointers and copy the private pages the microcode has actually written.
struct checkpoint {
  size_t storage;
  struct task_bus machine;
  struct JfgRspMeasurement counters;
};
struct JfgRspHistory {
  struct checkpoint *entries[128];
  unsigned count;
  size_t bytes;
  uint32_t interval;
  // Raster and RDRAM page versions at the newest stored checkpoint.
  uint64_t raster_versions, page_versions;
};
// A yield replays from the newest checkpoint at or before the requested
// cycle while the CPU waits for the yielded state, so the spacing is the
// CPU's worst-case wait. The storage bound coarsens it when memory is tight.
enum { checkpoint_spacing = 16384 };
struct JfgRspHistory *jfg_rsp_history_create(void) {
  struct JfgRspHistory *history = calloc(1, sizeof(*history));
  if (history) history->interval = checkpoint_spacing;
  return history;
}
static void release_pages(struct task_bus *t) {
  for (unsigned i = 0; i < t->dirty_count; ++i) page_release(t->pages[t->dirty[i]]);
  t->dirty_count = 0;
  jfg_raster_release(t->raster.memory);
  t->raster.memory = NULL;
}
void jfg_rsp_history_destroy(struct JfgRspHistory *h) {
  if (!h) return;
  for (unsigned i = 0; i < h->count; ++i) {
    release_pages(&h->entries[i]->machine);
    _aligned_free(h->entries[i]);
  }
  free(h);
}
static int copy_machine(struct task_bus *dest, const struct task_bus *source,
                        struct JfgRspMeasurement *counters) {
  *dest = *source;
  dest->result = counters;
  dest->poll = NULL;
  if (source->raster.memory) {
    dest->raster.memory = jfg_raster_fork(source->raster.memory);
    if (!dest->raster.memory) return 0;
  }
  dest->bus.rdp = (struct rdp *)dest;
  dest->sp.bus = &dest->bus;
  for (unsigned i = 0; i < source->dirty_count; ++i)
    _InterlockedIncrement(page_owners(dest->pages[source->dirty[i]]));
  return 1;
}
static void save_checkpoint(struct JfgRspHistory *h, const struct task_bus *t, int bounded) {
  // A checkpoint shares raster pages copy-on-write with the running task and
  // with earlier checkpoints. It exclusively retains at most the page versions
  // written since the previous checkpoint (or since launch), not the whole
  // surface; charging the whole surface filled the bound after a few
  // checkpoints and forced long yield replays (PERF-DEVICE-CLOCK-20261124).
  // RDRAM pages are shared the same way: charge the versions written since.
  const uint64_t versions = jfg_raster_versions(t->raster.memory);
  const uint64_t since = h->count ? h->raster_versions : t->raster_launch_versions;
  const uint64_t pages_since = h->count ? t->page_versions - h->page_versions : t->page_versions;
  const size_t size = sizeof(struct checkpoint) + (size_t)(page_header + 4096U) * pages_since +
      jfg_raster_version_bytes(versions > since ? versions - since : 0);
  // Preserve checkpoints across the whole task within the same storage bound.
  // A large shared raster surface can fill the history early. Keep a coarser
  // grid when memory is tight so later yields still have a nearby prefix.
  const size_t limit = 8U * 1024U * 1024U;
  // Checkpoint spacing bounds yield replay work independently of the bus
  // sample rate. Copying the pipeline at every bus sample serializes the
  // two processors. Older requests can still replay from the launch state.
  // A rolling history replaces its oldest checkpoint at the storage limit.
  // Keep that aligned machine allocation for the incoming snapshot.
  struct checkpoint *replacement = NULL;
  if (bounded) {
    if (size > limit) return;
    while (h->count && (h->count >= 4 || h->bytes + size > limit)) {
      struct checkpoint *discard = h->entries[0];
      h->bytes -= discard->storage;
      release_pages(&discard->machine);
      if (replacement) _aligned_free(discard);
      else replacement = discard;
      --h->count;
      memmove(h->entries, h->entries + 1, h->count * sizeof(*h->entries));
    }
  }
  if (size > limit || (!bounded && t->ticks % h->interval)) return;
  while (h->count >= 128 || h->bytes + size > limit) {
    h->interval *= 2;
    unsigned kept = 0;
    for (unsigned i = 0; i < h->count; ++i) {
      struct checkpoint *entry = h->entries[i];
      if (entry->machine.ticks % h->interval == 0) {
        h->entries[kept++] = entry;
      } else {
        h->bytes -= entry->storage;
        release_pages(&entry->machine);
        _aligned_free(entry);
      }
    }
    h->count = kept;
    if (t->ticks % h->interval) return;
  }
  struct checkpoint *p = replacement ? replacement : _aligned_malloc(sizeof(*p), 64);
  if (!p) return;
  p->storage = size;
  p->counters = *t->result;
  if (!copy_machine(&p->machine, t, &p->counters)) { _aligned_free(p); return; }
  h->entries[h->count++] = p;
  h->bytes += size;
  h->raster_versions = versions;
  h->page_versions = t->page_versions;
}
static struct task_bus *owner(const struct bus_controller *bus) {
  return (struct task_bus *)bus;
}
int bus_read_word(const struct bus_controller *bus, uint32_t address, uint32_t *out) {
  struct task_bus *task = owner(bus);
  if ((address & 3) || address / 4 >= task->words) { task->fault = 1; *out = 0; return -1; }
  task->result->read_words++;
  const uint8_t *page = task->pages[address >> 12];
  memcpy(out, page ? page + (address & 4095) : task->snapshot + address, sizeof(*out));
  return 0;
}
static uint8_t *writable_page(struct task_bus *task, uint32_t address) {
  const unsigned index = address >> 12;
  uint8_t *page = task->pages[index];
  if (page) {
    if (*page_owners(page) == 1) return page;
    // Shared with a checkpoint: this task takes its own copy.
    uint8_t *copy = page_allocate();
    if (!copy) return NULL;
    memcpy(copy, page, 4096);
    page_release(page);
    task->pages[index] = copy;
    ++task->page_versions;
    return copy;
  }
  const size_t begin = address & ~4095U;
  const size_t remaining = task->words * 4U - begin;
  page = page_allocate();
  if (page) {
    memcpy(page, task->snapshot + begin, remaining < 4096U ? remaining : 4096U);
    task->pages[index] = page;
    task->dirty[task->dirty_count++] = (uint16_t)index;
    ++task->page_versions;
  }
  return page;
}
int bus_write_word(struct bus_controller *bus, uint32_t address, uint32_t val, uint32_t mask) {
  struct task_bus *task = owner(bus);
  if ((address & 3) || address / 4 >= task->words) { task->fault = 1; return -1; }
  task->result->written_words++;
  uint8_t *page = writable_page(task, address);
  if (!page) { task->fault = 1; return -1; }
  uint32_t word;
  uint8_t *dest = page + (address & 4095);
  memcpy(&word, dest, sizeof(word));
  word = (word & ~mask) | (val & mask);
  memcpy(dest, &word, sizeof(word));
  return 0;
}
void signal_rcp_interrupt(struct vr4300 *cpu, enum rcp_interrupt_mask mask) { (void)cpu; (void)mask; }
void clear_rcp_interrupt(struct vr4300 *cpu, enum rcp_interrupt_mask mask) { (void)cpu; (void)mask; }

static void retire_words(struct task_bus *task) {
  while (task->head != task->tail && task->retire[task->head & 1023].at <= task->ticks) {
    task->visible = task->retire[task->head & 1023].address;
    task->head++;
  }
}

// Interpose the DMA commands and their busy/status reads. Other instruction and
// register semantics use the pinned scalar/vector pipeline.
void jfg_cen64_mfc0(struct rsp *, uint32_t, uint32_t, uint32_t);
void jfg_cen64_mtc0(struct rsp *, uint32_t, uint32_t, uint32_t);
void RSP_MFC0(struct rsp *sp, uint32_t iw, uint32_t rs, uint32_t rt) {
  struct task_bus *t = owner(sp->bus);
  const unsigned reg = GET_RD(iw) & 15;
  if (!t->timed_devices || reg < 4 || reg > 6) { jfg_cen64_mfc0(sp, iw, rs, rt); return; }
  // A proven, side-effect-free loop may also wait for SP DMA or SIG0.
  // check_poll stops before transfer completion, an external yield or any
  // progress boundary, so reads see the same values as single stepping.
  if (t->poll) t->poll->observed = 1;
  const uint32_t busy = t->dma_count != 0, full = t->dma_count == 2;
  uint32_t value = reg == 4 ? (sp->regs[RSP_CP0_REGISTER_SP_STATUS] & ~12U) | (busy << 2) | (full << 3)
                           : reg == 5 ? full : busy;
  sp->pipeline.exdf_latch.result.dest = GET_RT(iw);
  sp->pipeline.exdf_latch.result.result = value;
}
void RSP_MTC0(struct rsp *sp, uint32_t iw, uint32_t rs, uint32_t rt) {
  struct task_bus *t = owner(sp->bus);
  const unsigned reg = GET_RD(iw) & 15;
  if (reg == 4) {
    for (unsigned i = 0; i < 8; ++i) {
      const unsigned clear = 1U << (9 + 2 * i), signal = 1U << i;
      if (rt & clear) {
        t->result->set_signals &= ~signal;
        t->result->clear_signals |= signal;
      } else if (rt & (clear << 1)) {
        t->result->clear_signals &= ~signal;
        t->result->set_signals |= signal;
      }
    }
  }
  if (!t->timed_devices || (reg != 2 && reg != 3)) { jfg_cen64_mtc0(sp, iw, rs, rt); return; }
  if (t->dma_count >= 2) { t->fault = 1; return; }
  const unsigned slot = t->dma_count++;
  t->dma[slot].ram = sp->regs[RSP_CP0_REGISTER_DMA_DRAM];
  t->dma[slot].cache = sp->regs[RSP_CP0_REGISTER_DMA_CACHE];
  t->dma[slot].length = rt;
  t->dma[slot].write = reg == 3;
  sp->regs[reg == 3 ? RSP_CP0_REGISTER_DMA_WRITE_LENGTH : RSP_CP0_REGISTER_DMA_READ_LENGTH] = rt;
  const uint32_t n = ((rt & 4095) | 7) + 1, rows = ((rt >> 12) & 255) + 1;
  uint32_t duration;
  if (rows == 1) {
    // Original hardware, matched 64-transfer programs with and without DMA.
    // The read/write intercepts include the initial five beats.
    const uint32_t extra_beats = n > 40 ? (n - 40) / 8 : 0;
    duration = (reg == 3 ? 10 : 19) + (extra_beats * 1255 + 500) / 1000;
  } else {
    // Multi-row and strided requests retain the original per-row estimate.
    const uint32_t slope = ((n - 8) * 5448 + 29999) / 30000;
    duration = rows * (slope > n / 8 ? slope : n / 8);
  }
  if (!require_bus_pressure(t)) return;
  if (t->pressure.read || t->pressure.write || t->pressure.banked || t->pressure.dma_override) {
    const uint32_t beats = n / 8 * rows;
    int64_t bank_cost = 0;
    if (t->pressure.banked) {
      uint32_t address = t->dma[slot].ram & 0xfffff8;
      const uint32_t stride = n + ((rt >> 20) & 4095);
      for (unsigned row = 0; row < rows; ++row, address += stride)
        bank_cost += jfg_rdram_bank_cost(&t->pressure, address, n / 8);
    }
    if (t->pressure.dma_override) {
      const int64_t delta = (int64_t)beats * (reg == 2 ? t->pressure.dma_read : t->pressure.dma_write);
      duration = jfg_rdram_service(duration, 0, 0, &t->pressure, bank_cost + delta);
    } else duration = jfg_rdram_service(duration, reg == 2 ? beats : 0, reg == 3 ? beats : 0, &t->pressure, bank_cost);
    if (duration < beats) duration = beats;
  }
  t->dma[slot].until = (slot ? t->dma[slot - 1].until : t->ticks) + duration;
  t->result->dma_cycles += duration;
}
// A completed single-row transfer inside one DMEM and RDRAM page has
// no intermediate device event. Convert the words together at retirement.
// Instruction loads, wrapping, out-of-range and strided transfers retain
// the pinned core's register, decoder and bus handling.
static int transfer_data_page(struct task_bus *task) {
  struct rsp *sp = &task->sp;
  const uint32_t command = task->dma[0].length;
  const uint32_t dram = task->dma[0].ram & ~7U;
  const uint32_t cache = task->dma[0].cache & ~7U;
  const uint32_t address = dram & 0x7ffff8U;
  const uint32_t local = cache & 0x1ff8U;
  const unsigned size = ((command & 4095U) | 7U) + 1U;
  if (((command >> 12) & 255U) || local + size > 4096U ||
      (address & 4095U) + size > 4096U || address + size > task->words * 4U)
    return 0;
  const unsigned page_index = address >> 12;
  const unsigned offset = address & 4095U;
  uint8_t *page = task->pages[page_index];
  const uint8_t *source;
  uint8_t *destination;
  if (task->dma[0].write) {
    page = writable_page(task, address);
    if (!page) { task->fault = 1; return 1; }
    source = sp->mem + local;
    destination = page + offset;
    task->result->written_words += size / 4U;
  } else {
    source = page ? page + offset : task->snapshot + address;
    destination = sp->mem + local;
    task->result->read_words += size / 4U;
  }
  for (unsigned i = 0; i < size; i += 4U) {
    uint32_t word;
    memcpy(&word, source + i, sizeof(word));
    word = byteswap_32(word);
    memcpy(destination + i, &word, sizeof(word));
  }
  sp->regs[RSP_CP0_REGISTER_DMA_DRAM] = dram + size + (command >> 20);
  sp->regs[RSP_CP0_REGISTER_DMA_CACHE] = cache + size;
  return 1;
}
static void finish_dma(struct task_bus *t) {
  if (!t->dma_count || t->ticks < t->dma[0].until) return;
  struct rsp *sp = &t->sp;
  const unsigned reg = t->dma[0].write ? RSP_CP0_REGISTER_DMA_WRITE_LENGTH : RSP_CP0_REGISTER_DMA_READ_LENGTH;
  const uint32_t ram = sp->regs[RSP_CP0_REGISTER_DMA_DRAM], cache = sp->regs[RSP_CP0_REGISTER_DMA_CACHE], len = sp->regs[reg];
  sp->regs[RSP_CP0_REGISTER_DMA_DRAM] = t->dma[0].ram;
  sp->regs[RSP_CP0_REGISTER_DMA_CACHE] = t->dma[0].cache;
  sp->regs[reg] = t->dma[0].length;
  if (!transfer_data_page(t)) {
    if (t->dma[0].write) rsp_dma_write(sp); else rsp_dma_read(sp);
  }
  if (ram != t->dma[0].ram) sp->regs[RSP_CP0_REGISTER_DMA_DRAM] = ram;
  if (cache != t->dma[0].cache) sp->regs[RSP_CP0_REGISTER_DMA_CACHE] = cache;
  if (len != t->dma[0].length) sp->regs[reg] = len;
  if (--t->dma_count) t->dma[0] = t->dma[1];
}

int read_dp_regs(void *opaque, uint32_t address, uint32_t *out) {
  struct task_bus *task = opaque;
  const unsigned reg = (address >> 2) & 7;
  *out = task->dp[reg];
  if (task->poll && (reg == 2 || reg == 3)) task->poll->observed = 1;
  if (reg == 2) task->result->current_reads++;
  if (reg == 3) task->result->status_reads++;
  if (task->timed_devices) {
    retire_words(task);
    if (reg == 2 && task->head != task->tail) *out = task->visible;
    if (reg == 3 && task->latch_cycle > task->ticks) *out |= 1024;
  }
  return 0;
}
static unsigned packet_words(unsigned op) {
  static const unsigned triangles[8] = {4, 6, 12, 14, 12, 14, 20, 22};
  if (op >= 8 && op <= 15) return triangles[op - 8];
  return op == 0x24 || op == 0x25 ? 2 : 1;
}
// Only issue words whose start is covered by the current bus observation.
// DPC_CURRENT exposes the original address when that word is accepted.
static void service_display(struct task_bus *task) {
  while (task->service_head != task->tail) {
    const unsigned slot = task->service_head & 1023;
    const struct display_word *word = &task->words_queued[slot];
    uint32_t accepted = word->submitted > task->display.ready ?
        word->submitted : task->display.ready;
    if (accepted >= task->service_before) return;
    task->display.command_fetch_milliclocks += word->fetch_cost;
    task->display.packet[word->part] = word->bits;
    if (word->part + 1U == word->length) {
      if (!require_bus_pressure(task)) return;
      accepted = jfg_display_issue_bus(&task->display, word->length, word->submitted,
          &task->raster, word->xbus, task->pressure);
      if (task->raster.failed) { task->fault = 1; return; }
      task->result->raster_cycles += task->display.ready - accepted;
    }
    task->retire[slot].at = accepted;
    if (task->latch_cycle == UINT32_MAX && task->latch_word == task->service_head)
      task->latch_cycle = accepted;
    ++task->service_head;
  }
}
int write_dp_regs(void *opaque, uint32_t address, uint32_t value, uint32_t mask) {
  struct task_bus *task = opaque;
  const unsigned reg = (address >> 2) & 7;
  (void)mask;
  if (reg == 3) {
    if (value & 1) task->dp[3] &= ~1U;
    if (value & 2) task->dp[3] |= 1;
  } else if (reg == 0 && !task->start_valid) {
    task->dp[0] = value & 0xfffff8;
    task->start_valid = 1;
    task->dp[3] |= 1024;
  } else if (reg == 1) {
    task->dp[1] = value & 0xfffff8;
    if (task->timed_devices) retire_words(task);
    if (task->start_valid) {
      if (task->head != task->tail) {
        task->latch_word = task->tail - 1;
        task->latch_cycle = task->retire[task->latch_word & 1023].at;
      }
      task->dp[2] = task->dp[0];
      task->start_valid = 0;
      task->dp[3] &= ~1024U;
    }
    if (task->head == task->tail) task->visible = task->dp[2];
    while (task->dp[2] < task->dp[1] && !task->fault) {
      uint32_t hi;
      const uint32_t pos = task->dp[2];
      if (task->dp[3] & 1) read_sp_mem(&task->sp, pos & 4095, &hi);
      else bus_read_word(&task->bus, pos, &hi);
      if (!task->packet_left) {
        const unsigned op = (hi >> 24) & 63;
        task->packet_length = task->packet_left = packet_words(op);
        task->result->packets++;
        // The ideal-device fixture records issue time. Timed runs use raster retirement.
        if (op == 0x29) {
          task->result->full_sync_cycles = task->ticks;
          task->result->full_sync_commands++;
        }
      }
      if (task->timed_devices) {
        if (task->tail - task->head == 1024) retire_words(task);
        if (task->tail - task->head == 1024) { task->fault = 1; return -1; }
        const unsigned slot = task->tail & 1023;
        const unsigned xbus = task->dp[3] & 1;
        uint32_t lo = 0;
        if (xbus) read_sp_mem(&task->sp, (pos + 4) & 4095, &lo);
        else bus_read_word(&task->bus, pos + 4, &lo);
        struct display_word *word = &task->words_queued[slot];
        word->bits = ((uint64_t)hi << 32) | lo;
        word->submitted = task->ticks;
        if (!xbus && !require_bus_pressure(task)) return -1;
        word->fetch_cost = xbus ? 0 : jfg_display_fetch_cost(pos, &task->pressure);
        word->part = (uint8_t)(task->packet_length - task->packet_left);
        word->length = (uint8_t)task->packet_length;
        word->xbus = (uint8_t)xbus;
        task->retire[slot].at = UINT32_MAX;
        task->retire[slot].address = pos + 8;
        ++task->tail;
        service_display(task);
        if (task->fault) return -1;
      }
      task->packet_left--;
      task->result->transfer_words++;
      task->dp[2] += 8;
    }
  }
  return 0;
}

static uint32_t remaining(uint32_t time, uint32_t elapsed) {
  return time > elapsed ? time - elapsed : 0;
}
static void restore_display(struct task_bus *t, const struct JfgDpcState *s, uint32_t idle) {
  if (!s) { t->dp[3] = 0x80; return; }
  t->display = s->display;
  t->display.ready = remaining(t->display.ready, idle);
  t->display.sync = t->display.pixels = t->display.spans = t->display.tex_bytes = 0;
  t->display.depth_write_beats = t->display.depth_read_beats = t->display.color_write_beats = 0;
  memcpy(t->dp, s->regs, sizeof(t->dp));
  t->visible = s->visible;
  t->latch_cycle = remaining(s->latch, idle);
  t->start_valid = s->start_valid;
  t->packet_left = s->packet_left;
  t->packet_length = s->packet_length;
  for (unsigned i = 0; i < s->count; i++) {
    if (s->retired[i].at <= idle) t->visible = s->retired[i].address;
    else {
      t->retire[t->tail] = s->retired[i];
      t->retire[t->tail++].at -= idle;
    }
  }
  t->service_head = t->tail;
}
static void save_display(struct task_bus *t, struct JfgDpcState *s) {
  retire_words(t);
  s->display = t->display;
  s->display.ready = remaining(t->display.ready, t->ticks);
  s->latch = remaining(t->latch_cycle, t->ticks);
  s->visible = t->visible;
  s->start_valid = t->start_valid;
  s->packet_left = t->packet_left;
  s->packet_length = t->packet_length;
  memcpy(s->regs, t->dp, sizeof(t->dp));
  for (uint32_t i = t->head; i != t->tail; i++) {
    s->retired[s->count] = t->retire[i & 1023];
    s->retired[s->count++].at -= t->ticks;
  }
}
int jfg_measure_rsp_with_bus(const uint8_t *image, uint32_t pc, uint32_t status,
    const uint8_t *snapshot, size_t length, uint32_t yield_cycle, unsigned timed_devices,
    const struct JfgDpcState *initial, uint32_t idle_cycles,
    JfgRspProgress progress, void *user,
    struct JfgRspHistory *history, const struct JfgRasterMemory *raster_in,
    struct JfgRasterMemory **raster_out, JfgRspBusSample bus_sample, void *bus_user, struct JfgRspMeasurement *result) {
  if (raster_out) *raster_out = NULL;
  if (!image || !snapshot || !result || !length || length > 0x800000 || (length & 3)) return 0;
  struct task_bus *task = _aligned_malloc(sizeof(*task), 64);
  if (!task) return 0;
  memset(task, 0, sizeof(*task));
  memset(result, 0, sizeof(*result));
  const struct checkpoint *previous = NULL;
  if (history && yield_cycle != UINT32_MAX) {
    for (unsigned i = history->count; i && !previous; --i)
      if (history->entries[i-1]->machine.ticks <= yield_cycle) previous = history->entries[i-1];
  }
  if (previous) {
    *result = previous->counters;
    if (!copy_machine(task, &previous->machine, result)) { _aligned_free(task); return 0; }
    result->reused_cycles = task->ticks;
  } else {
    task->result = result;
    task->timed_devices = timed_devices;
    task->display.scissor[2] = 4095;
    task->display.scissor[3] = 4095;
    task->bus.rdp = (struct rdp *)task;
    task->snapshot = snapshot;
    task->words = length / 4;
    if (rsp_init(&task->sp, &task->bus)) { _aligned_free(task); return 0; }
    rsp_late_init(&task->sp);
    for (unsigned i = 0; i < 8192; i += 4) {
      uint32_t word;
      memcpy(&word, image + i, 4);
      write_sp_mem(&task->sp, i, word, ~0U);
    }
    task->sp.pipeline.ifrd_latch.pc = pc & 4095;
    task->sp.regs[RSP_CP0_REGISTER_SP_STATUS] = status & ~3U;
    restore_display(task, initial, idle_cycles);
    if (timed_devices) {
      task->raster.memory = jfg_raster_fork(raster_in);
      if (!task->raster.memory) { rsp_destroy(&task->sp); _aligned_free(task); return 0; }
      task->raster_launch_versions = jfg_raster_versions(task->raster.memory);
      task->raster.snapshot = snapshot;
      task->raster.size = length;
    }
  }
  // Rebind the callback even when the pipeline was restored for a yield.
  task->bus_sample = bus_sample;
  task->bus_user = bus_user;
  if (!bus_sample) {
    task->service_before = UINT32_MAX;
    task->pressure_pending = 0;
  }
  struct poll_sample poll = {0};
  task->poll = timed_devices ? &poll : NULL;
  struct issue_group_cache issue_cache = {0};
  struct issue_block_set blocks[256] = {0};
  while (!(task->sp.regs[RSP_CP0_REGISTER_SP_STATUS] & 1) && !task->fault &&
         task->ticks < JFG_RSP_CYCLE_LIMIT) {
    if (bus_sample && task->ticks == jfg_rdram_window_start(jfg_rdram_window_index(task->ticks))) {
      task->pressure_tick = task->ticks;
      task->pressure_pending = 1;
      task->service_before = jfg_rdram_window_start(jfg_rdram_window_index(task->ticks) + 1);
      service_display(task);
      if (task->fault) break;
    }
    if (task->ticks == yield_cycle) task->sp.regs[RSP_CP0_REGISTER_SP_STATUS] |= 0x80;
    uint32_t boundary = (task->ticks | (JFG_RSP_PROGRESS_INTERVAL - 1U)) + 1;
    if (boundary > JFG_RSP_CYCLE_LIMIT) boundary = JFG_RSP_CYCLE_LIMIT;
    if (yield_cycle > task->ticks && yield_cycle < boundary) boundary = yield_cycle;
    do {
      JFG_RSP_COUNT(loop_cycles, 1);
      JFG_RSP_COUNT(poll_watch_cycles, poll.watching != 0);
      JFG_RSP_COUNT(unaligned_cycles, (task->sp.pipeline.rdex_latch.common.pc & 15) != 0);
      if (poll.watching && (task->ticks - poll.cycle > 32 ||
          !pure_poll_instruction(task->sp.pipeline.rdex_latch.iw) ||
          !pure_poll_instruction(task->sp.pipeline.ifrd_latch.iw) || internal_load_bubble(&task->sp))) {
        poll.watching = 0;
      }
      if (timed_devices && !poll.watching && !(task->sp.pipeline.rdex_latch.common.pc & 15)) {
        // A block ends strictly before any event the surrounding loop owns.
        uint32_t deadline = boundary;
        if (task->dma_count && task->dma[0].until < deadline) deadline = task->dma[0].until;
        if (deadline > task->ticks + 3) {
          JFG_RSP_COUNT(block_attempts, 1);
          const unsigned clocks = run_issue_block(&task->sp, &task->issue, blocks, deadline - task->ticks);
          if (clocks) {
            task->ticks += clocks;
            continue;
          }
        }
      }
      if (timed_devices) rsp_issue_cycle(&task->sp, &task->issue, &issue_cache);
      else rsp_cycle(&task->sp);
      task->ticks++;
      if (task->dma_count) finish_dma(task);
      if (poll.observed) {
        poll.observed = 0;
        check_poll(task, &poll, yield_cycle);
      }
    } while (task->ticks < boundary && !(task->sp.regs[RSP_CP0_REGISTER_SP_STATUS] & 1) && !task->fault);
    if (history && yield_cycle == UINT32_MAX &&
        !(task->ticks & (bus_sample ? JFG_RSP_LIVE_CHECKPOINT_INTERVAL - 1 : checkpoint_spacing - 1)))
      save_checkpoint(history, task, bus_sample != NULL);
    if (progress && !(task->ticks & (JFG_RSP_PROGRESS_INTERVAL - 1)) &&
        !progress(user, task->ticks, timed_devices ? task->display.sync : result->full_sync_cycles)) {
      task->fault = 1;
      break;
    }
  }
  // Preserve any remaining display work after an SP break. Its duration
  // uses the most recent bus observation until a separate DP event owns it.
  if (!task->fault) {
    task->service_before = UINT32_MAX;
    service_display(task);
  }
  save_display(task, &result->display_after_break);
  result->break_cycles = task->ticks;
  if (timed_devices) result->full_sync_cycles = task->display.sync;
  result->pixels = task->display.pixels;
  result->spans = task->display.spans;
  result->texture_bytes = task->display.tex_bytes;
  result->signals = (task->sp.regs[RSP_CP0_REGISTER_SP_STATUS] >> 7) & 255;
  if (result->signals & 2) {
    memcpy(&result->yield_address, image + 0xff8, 4);
    memcpy(&result->yield_size, image + 0xffc, 4);
    result->yield_address &= 0x7fffff;
    if (!result->yield_size || result->yield_size > sizeof(result->yield_data) ||
        result->yield_address > length || result->yield_size > length - result->yield_address)
      task->fault = 1;
    else {
      for (uint32_t offset = 0; offset < result->yield_size; ) {
        const uint32_t address = result->yield_address + offset;
        const uint32_t available = 4096 - (address & 4095);
        const uint32_t count = result->yield_size - offset < available ? result->yield_size - offset : available;
        const uint8_t *page = task->pages[address >> 12];
        memcpy(result->yield_data + offset, page ? page + (address & 4095) : snapshot + address, count);
        offset += count;
      }
    }
  }
  const int ok = !task->fault && task->ticks < JFG_RSP_CYCLE_LIMIT;
  if (ok && raster_out) {
    *raster_out = task->raster.memory;
    task->raster.memory = NULL;
  }
  rsp_destroy(&task->sp);
  release_pages(task);
  _aligned_free(task);
  return ok;
}

int jfg_measure_rsp_with_raster(const uint8_t *image, uint32_t pc, uint32_t status,
    const uint8_t *snapshot, size_t length, uint32_t yield_cycle, unsigned timed_devices,
    const struct JfgDpcState *initial, uint32_t idle_cycles,
    JfgRspProgress progress, void *user,
    struct JfgRspHistory *history, const struct JfgRasterMemory *raster_in,
    struct JfgRasterMemory **raster_out, struct JfgRspMeasurement *result) {
  return jfg_measure_rsp_with_bus(image, pc, status, snapshot, length, yield_cycle, timed_devices,
      initial, idle_cycles, progress, user, history, raster_in, raster_out, NULL, NULL, result);
}

int jfg_measure_rsp_with_history(const uint8_t *image, uint32_t pc, uint32_t status,
    const uint8_t *snapshot, size_t length, uint32_t yield_cycle, unsigned timed_devices,
    const struct JfgDpcState *initial, uint32_t idle_cycles, JfgRspProgress progress,
    void *user, struct JfgRspHistory *history, struct JfgRspMeasurement *result) {
  return jfg_measure_rsp_with_raster(image, pc, status, snapshot, length, yield_cycle,
      timed_devices, initial, idle_cycles, progress, user, history, NULL, NULL, result);
}

int jfg_measure_original_rsp(const uint8_t *sp_image, uint32_t pc, uint32_t status,
    const uint8_t *snapshot, size_t length, uint32_t yield_cycle, unsigned timed_devices,
    const struct JfgDpcState *initial, uint32_t idle_cycles, JfgRspProgress progress,
    void *user, struct JfgRspMeasurement *result) {
  return jfg_measure_rsp_with_history(sp_image, pc, status, snapshot, length, yield_cycle,
      timed_devices, initial, idle_cycles, progress, user, NULL, result);
}
