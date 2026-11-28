#pragma once
#include "display_work.h"
#include <algorithm>
#include <array>
#include <atomic>
#if defined(_M_X64)
#include <intrin.h>
#endif
#include <cstdint>
#include <optional>

namespace jfg::boot {
struct RdramRequests {
  std::uint64_t read{}, write{};
};
struct RdramTraffic {
  std::uint64_t video_beats{}, instruction_refills{}, data_refills{}, dirty_writebacks{};
  // Units are thousandths of one short transaction. Cache bursts carry
  // their extra payload clocks. MMIO is excluded at the cache observation.
  std::array<RdramRequests, 8> banks{};
  bool detailed{};
};

// One CPU producer and one device consumer per immutable task launch. A
// completed guest window supplies the following window, as soon as the guest reaches its boundary.
// The worker waits there until the guest supplies the next sample. Yield replays reuse these observations.
class RdramBusClock {
public:
  RdramBusClock(RdramTraffic initial, std::uint64_t first_video_beats) : last_(initial) {
    samples_[0] = sample(initial, initial, JFG_RDRAM_FIRST_WINDOW, first_video_beats, JFG_RDRAM_FIRST_WINDOW);
  }
  bool published(std::uint32_t tick) const noexcept {
    return jfg_rdram_window_index(tick) < available_.load(std::memory_order_acquire);
  }
  bool needs_sample(std::uint32_t elapsed) const noexcept {
    return jfg_rdram_window_index(elapsed) > observed_window_ && observed_window_ + 1 < samples_.size();
  }
  void observe(std::uint32_t elapsed, const RdramTraffic& now,
               std::optional<std::uint64_t> next_video_beats = {}) {
    if (!needs_sample(elapsed)) return;
    const auto ticks = elapsed - last_tick_;
    const auto end = (std::min)(jfg_rdram_window_index(elapsed),
        static_cast<std::uint32_t>(samples_.size() - 1));
    // Only the CPU writes samples. Publish complete immutable slots before
    // waking the device. A replay can read an older slot without locking.
    const auto observed_end = next_video_beats ? end - 1 : end;
    if (observed_window_ < observed_end) {
      const auto observed = sample(now, last_, ticks, now.video_beats - last_.video_beats, ticks);
      while (observed_window_ < observed_end) samples_[++observed_window_] = observed;
    }
    if (next_video_beats)
      samples_[++observed_window_] = sample(now, last_, ticks, *next_video_beats, JFG_RDRAM_WINDOW);
    available_.store(end + 1, std::memory_order_release);
    last_ = now;
    last_tick_ = elapsed;
    changed_.fetch_add(1, std::memory_order_release);
    changed_.notify_one();
  }
  bool at(std::uint32_t tick, const std::atomic<bool>& cancelled, JfgRdramPressure& result) {
    const auto index = jfg_rdram_window_index(tick);
    if (index >= samples_.size()) return false;
#if defined(_M_X64)
    unsigned spins = 0;
#endif
    for (;;) {
      const auto revision = changed_.load(std::memory_order_acquire);
      if (cancelled.load(std::memory_order_acquire)) return false;
      if (index < available_.load(std::memory_order_acquire)) break;
#if defined(_M_X64)
      if (spins++ < 48) { _mm_pause(); continue; }
#endif
      changed_.wait(revision, std::memory_order_relaxed);
    }
    result = samples_[index];
    return true;
  }
  void cancel(std::atomic<bool>& flag) {
    flag.store(true, std::memory_order_release);
    changed_.fetch_add(1, std::memory_order_release);
    changed_.notify_all();
  }
private:
  // Incremental service time relative to the standalone VI-on fixture.
  // The video-on/blank controls constrain the VI slope. For CPU bursts
  // the physical 8-byte DMA controls give 19 read and 10 write clocks.
  static JfgRdramPressure sample(const RdramTraffic& now, const RdramTraffic& previous,
                                 std::uint32_t ticks, std::uint64_t video_beats,
                                 std::uint32_t video_ticks) noexcept {
    const auto video = 19500 * video_beats / video_ticks;
    if (!now.detailed || !previous.detailed) {
      const auto refills = now.instruction_refills - previous.instruction_refills +
                           now.data_refills - previous.data_refills;
      const auto writebacks = now.dirty_writebacks - previous.dirty_writebacks;
      const auto occupied = video + 5500 * (19 * refills + 10 * writebacks) / ticks;
      const auto extra = static_cast<std::int32_t>((std::min)(occupied, std::uint64_t{8000})) - 300;
      return {extra, extra};
    }
    JfgRdramPressure result{};
    std::uint64_t reads = 0, writes = 0;
    for (unsigned bank = 0; bank < now.banks.size(); ++bank) {
      const auto rd = now.banks[bank].read - previous.banks[bank].read;
      reads += rd;
      const auto wr = now.banks[bank].write - previous.banks[bank].write;
      writes += wr;
      // A zero-area triangle stream isolates command DMA. Repeated reads
      // and writes in its bank add different stalls to the same word stream.
      result.command_bank[bank] = static_cast<std::uint32_t>((26 * rd + 19 * wr) / ticks);
      result.bank[bank] = static_cast<std::int32_t>(55 * rd / ticks);
      result.banked |= result.bank[bank] != 0;
    }
    // Calibrated with counted CPU reads/writes on the physical console.
    // Strided CPU reads compete most with framebuffer/depth writes in the
    // same bank. DMA bursts and texture reads retain their separate service.
    result.read = result.write = static_cast<std::int32_t>(video + (5 * reads + 2 * writes) / ticks) - 280;
    result.command_read = static_cast<std::uint32_t>((6 * reads + 2 * writes) / ticks);
    // The console fill and texture streams isolate sequential writes and
    // reads. Reads from another bank penalize fills more than texture loads;
    // CPU writes cause greater turnaround when the display port is reading.
    result.separate_clients = 1;
    // The same standalone RGBA16 fill took 1.511 ms with vertical output
    // blanked and 1.943 ms during active scanout. Sequential framebuffer
    // writes see a different video penalty from the other display clients.
    const auto fill_video = 8400 * video_beats / video_ticks;
    result.fill_write = static_cast<std::int32_t>(fill_video + (17 * reads + 4 * writes) / ticks) - 425;
    result.raster_write = static_cast<std::int32_t>((114 * reads + 27 * writes) / ticks);
    // The independent TMEM busy counter isolates LoadBlock from drawing.
    // Remote texture reads incur additional service when VI and CPU reads
    // coincide. CPU demand is in thousandths of a short transaction.
    const auto texture_video = 9000 * video_beats / video_ticks;
    const auto overlap = texture_video * 19 * reads / (1000ULL * ticks);
    result.texture_read = static_cast<std::int32_t>(texture_video + overlap +
        (3 * reads + 12 * writes) / ticks) - 100;
    result.texture_override = 1;
    result.dma_override = 1;
    result.dma_read = result.dma_write = static_cast<std::int32_t>(video + (18 * reads + 11 * writes) / ticks) - 280;
    return result;
  }
  std::array<JfgRdramPressure, JFG_RSP_CYCLE_LIMIT / JFG_RDRAM_WINDOW + 2> samples_{};
  std::atomic<std::uint32_t> changed_{}, available_{1};
  std::uint32_t last_tick_{}, observed_window_{};
  RdramTraffic last_;
};
} // namespace jfg::boot
