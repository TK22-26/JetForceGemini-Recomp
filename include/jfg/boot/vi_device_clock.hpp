#pragma once
#include "jfg/boot/device_clocks.hpp"
#include <cstdint>
#include <optional>

namespace jfg::boot {
// Register-driven scan timing. This owner keeps horizontal fractional phase,
// field parity, the five-field leap pattern and sticky VI interrupt state.
// It does not draw frames, alter guest Count or choose a host presentation FPS.
// Register masks and line/interrupt transitions were reviewed against pinned
// SDK tables and the Ares VI source; console timing parity remains unqualified.
class ViDeviceClock final {
public:
  struct Scanout {
    std::uint32_t control{}, origin{}, width{}, x_scale{}, y_scale{};
    std::uint32_t horizontal_window{}, vertical_window{};
    std::uint64_t visible_line_starts{}, source_read_beats{};
  };
  // Sample at the CPU observation time. Forecasting on a copy leaves the
  // scheduled VI event and interrupt acknowledgement on the device timeline.
  [[nodiscard]] std::optional<Scanout> scanout_at(std::uint64_t count) const noexcept {
    auto sample = *this;
    if (!sample.advance(count)) return {};
    return sample.scanout_;
  }
  [[nodiscard]] std::optional<std::uint64_t> source_beats_between(
      std::uint64_t first, std::uint64_t last) const noexcept {
    auto future = *this;
    if (!future.advance(first)) return {};
    const auto before = future.scanout_.source_read_beats;
    if (!future.advance(last)) return {};
    return future.scanout_.source_read_beats - before;
  }
  bool initialize(DeviceClocks clocks, std::uint64_t count, bool pending) noexcept {
    if (initialized_ || !clocks.valid()) return false;
    clocks_=clocks; now_=count; interrupt_=pending; initialized_=true; return true;
  }
  bool advance(std::uint64_t count) noexcept {
    if (!initialized_ || !valid_ || count<now_) return false;
    while (line_end_ && *line_end_<=count) {
      const auto boundary=*line_end_;
      if (!transition(boundary)) return false;
    }
    now_=count; return true;
  }
  bool write(std::uint32_t offset, std::uint32_t value, std::uint64_t count) noexcept {
    if (offset>0x34U || offset%4U || !advance(count)) return false;
    ++register_writes_;
    switch(offset) {
    case 0x00: scanout_.control=value; break;
    case 0x04: scanout_.origin=value&0xffffffU; break;
    case 0x08: scanout_.width=value&0xfffU; break;
    case 0x0c: coincidence_=value&1023U; break;
    case 0x10: interrupt_=false; break;
    case 0x18: vertical_=value&1023U; break;
    case 0x1c: horizontal_=value&4095U; leap_pattern_=(value>>16U)&31U; break;
    case 0x20: leap_[0]=value&4095U; leap_[1]=(value>>16U)&4095U; break;
    case 0x24: scanout_.horizontal_window=value&0x03ff03ffU; break;
    case 0x28: scanout_.vertical_window=value&0x03ff03ffU; break;
    case 0x30: scanout_.x_scale=value; break;
    case 0x34: scanout_.y_scale=value; break;
    default: break; // Other VI registers are retained by the renderer's MMIO image.
    }
    if (!active()) { line_end_.reset(); line_=0; }
    else if (!line_end_ && !schedule(count)) return false;
    return true;
  }
  [[nodiscard]] std::optional<std::uint32_t> current(std::uint64_t count) noexcept {
    if (!advance(count)) return {};
    // Each of 26 standalone and six in-game NTSC-U samples read zero
    // after clearing VI_CONTROL, at different SP completion times.
    if (scanout_.control == 0) return 0;
    return (line_<<1U)|field_;
  }
  // Forecast the first fetch of this field on a copy. Software can finish
  // programming the VI during vertical blank before this observation is due.
  [[nodiscard]] std::optional<std::uint64_t> first_visible_line_in_field() const noexcept {
    const auto horizontal = scanout_.horizontal_window;
    const auto vertical = scanout_.vertical_window;
    const auto top = vertical >> 16U;
    if (!line_end_ || !valid_ || !(scanout_.control & 2U) ||
        (horizontal >> 16U) >= (horizontal & 1023U) || top >= (vertical & 1023U) ||
        ((line_ << 1U) | field_) >= top) return {};
    auto future = *this;
    while (future.line_end_) {
      const auto boundary = *future.line_end_;
      if (!future.transition(boundary) || !future.line_) return {};
      if (future.scanout_.visible_line_starts != scanout_.visible_line_starts) return boundary;
    }
    return {};
  }

  [[nodiscard]] std::optional<std::uint64_t> deadline() const noexcept {
    if (!initialized_ || !valid_ || !active() || !line_end_) return {};
    // No code or memory observation occurs here: forecast this device alone.
    // Two maximal fields include every reachable parity/coincidence state.
    auto future=*this;
    for (unsigned i=0;i<1026U;++i) {
      const auto boundary=*future.line_end_; const auto before=future.events_;
      if (!future.transition(boundary)) return {};
      if (future.events_!=before) return boundary;
    }
    return {}; // A coincidence outside the programmed field never interrupts.
  }
  [[nodiscard]] bool interrupt() const noexcept { return interrupt_; }
  [[nodiscard]] std::uint64_t events() const noexcept { return events_; }
  [[nodiscard]] DeviceClocks clocks() const noexcept { return clocks_; }
private:
  // Clearing VI_CONTROL stops the scan and its coincidence interrupts. On
  // NTSC-U the first line-2 interrupt after re-enabling took one scanline.
  [[nodiscard]] bool active() const noexcept {
    return scanout_.control != 0 && vertical_ != 0 && horizontal_ != 0;
  }
  bool schedule(std::uint64_t count) noexcept {
    const std::uint32_t video_ticks=line_==1U ? leap_[(leap_pattern_>>leap_counter_)&1U] : horizontal_+1U;
    // A zero leap duration is representable; the next ordinary line still
    // advances. Retain the remainder instead of rounding each scan line.
    const auto scaled=std::uint64_t(video_ticks)*clocks_.count_hz+fraction_;
    const auto duration=scaled/clocks_.video_hz;
    if (count>UINT64_MAX-duration) { valid_=false; line_end_.reset(); return false; }
    fraction_=scaled%clocks_.video_hz; line_end_=count+duration; return true;
  }
  // Estimated source demand in 64-bit transfers. The horizontal span is in
  // output pixels. VI scale and filter mode determine the source footprint.
  // Conditional AA coverage and reuse between lines are unknown to the VI clock.
  std::uint32_t source_beats(std::uint32_t halfline) const noexcept {
    const auto &s = scanout_;
    const auto horizontal = (s.horizontal_window & 1023U) - (s.horizontal_window >> 16);
    const auto x = s.x_scale & 4095U;
    // VI_WIDTH is the stride between source rows. A zero stride repeats
    // addresses, and the physical VI still fetches across the output line.
    if (!x) return 0;
    const auto x_fraction = (s.x_scale >> 16) & 1023U;
    const auto pixels = (x_fraction + horizontal * x + 1023U) >> 10;
    const auto bytes = pixels * ((s.control & 1U) ? 4U : 2U);
    const auto line = (halfline - (s.vertical_window >> 16)) / 2U;
    const auto y = (s.y_scale >> 16) + line * (s.y_scale & 4095U);
    const auto aa = (s.control >> 8) & 3U;
    const auto rows = 1U + (aa != 3U && (y & 1023U) != 0U) + (aa == 0U ? 2U : 0U);
    return rows * ((bytes + 7U) / 8U);
  }
  bool transition(std::uint64_t count) noexcept {
    ++line_;
    if (((line_<<1U)|field_)>=vertical_+1U) {
      line_=0; if (!(vertical_&1U)) field_^=1U;
      leap_counter_=(leap_counter_+1U)%5U;
    }
    // Count scanline starts in the enabled output window. VI filtering and
    // source-line reuse affect actual RDRAM requests within that window.
    const auto halfline = (line_ << 1U) | field_;
    const auto h = scanout_.horizontal_window, v = scanout_.vertical_window;
    if ((scanout_.control & 2U) && (h >> 16) < (h & 1023U) &&
        (v >> 16) <= halfline && halfline < (v & 1023U)) {
      ++scanout_.visible_line_starts;
      scanout_.source_read_beats += source_beats(halfline);
    }
    bool coincidence=false;
    if ((vertical_&1U) || (coincidence_&1U)) coincidence=line_==(coincidence_>>1U);
    else {
      coincidence=(!field_ && halfline==coincidence_) || (field_ && halfline+1U==coincidence_) ||
          (!field_ && halfline==vertical_ && coincidence_==0U);
    }
    if (coincidence) { interrupt_=true; ++events_; }
    return schedule(count);
  }
  friend class ViScanoutCursor;
  std::uint64_t register_writes_{};
  Scanout scanout_{};
  DeviceClocks clocks_{};
  std::optional<std::uint64_t> line_end_;
  std::uint64_t now_=0, fraction_=0, events_=0;
  std::uint32_t vertical_=0, horizontal_=0, coincidence_=0, leap_pattern_=0;
  std::uint32_t leap_[2]{},line_=0,field_=0,leap_counter_=0;
  bool initialized_=false, valid_=true, interrupt_=false;
};
// The RSP samples frequent intervals between VI register writes. Retain the
// phase at the last observation so each actual scanline is traversed once.
// The lookahead uses a copy and leaves the device's interrupt latch alone.
class ViScanoutCursor final {
public:
  struct Window {
    ViDeviceClock::Scanout current;
    std::uint64_t next_beats;
  };
  [[nodiscard]] std::optional<Window> observe(const ViDeviceClock& device,
      std::uint64_t first, std::uint64_t last) noexcept {
    if (last < first || first < device.now_) return {};
    if (source_ != &device || cursor_.register_writes_ != device.register_writes_ ||
        first < cursor_.now_ || cursor_.now_ < device.now_ || !cursor_.initialized_) {
      cursor_ = device;
      source_ = &device;
    }
    if (!cursor_.advance(first)) return {};
    auto forecast = cursor_;
    if (!forecast.advance(last)) return {};
    return Window{cursor_.scanout_,
        forecast.scanout_.source_read_beats - cursor_.scanout_.source_read_beats};
  }
private:
  const ViDeviceClock* source_{};
  ViDeviceClock cursor_{};
};
} // namespace jfg::boot
