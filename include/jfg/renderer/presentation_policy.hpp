#pragma once
#include "jfg/renderer/presentation_cadence.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
namespace jfg {
// Immutable for a runtime session; apply settings by starting a new session.
inline std::atomic<unsigned> &presentation_policy_bits() {
  static std::atomic<unsigned> bits{1U};
  return bits;
}
inline void configure_presentation_policy(bool vsync, bool unlimited) {
  presentation_policy_bits().store((vsync ? 1U : 0U) | (unlimited ? 2U : 0U));
}
inline bool presentation_vsync() {
  return (presentation_policy_bits().load() & 1U) != 0;
}
inline bool presentation_unlimited() {
  return presentation_policy_bits().load() == 2U;
}
inline bool presentation_unlimited_requested() {
  return (presentation_policy_bits().load() & 2U) != 0;
}
// Sentinels, not FPS limits. Uncapped output uses a two-target
// producer/consumer ring and samples interpolation from monotonic time within
// each source frame.
// The active RT64 capture owner requests an actual draw even when its VI
// refers to a scene whose interpolation sequence was already consumed.
inline std::atomic<bool>& presentation_capture_pending() {
  static std::atomic<bool> pending{false};
  return pending;
}
inline constexpr std::uint32_t kUnlimitedPresentation = 0x7fffffffU;
inline constexpr std::uint32_t kPresentationRingSize = 2U;
enum class QueuedPresentation { display, skip_request, skip_sequence };
// A newer VI can display a finite sequence that the older VI has not
// consumed. Preserve the producer's ring-release path for uncapped output.
inline constexpr QueuedPresentation queued_presentation(bool empty, bool paused,
        unsigned count, bool has_edits, bool same_request = true) noexcept {
  if (empty || paused || count <= 1U || count == kUnlimitedPresentation)
    return QueuedPresentation::skip_sequence;
  return same_request && !has_edits ? QueuedPresentation::skip_request : QueuedPresentation::display;
}
// Requests issued by the original VI form a contiguous run. A fenced or
// synthetic presentation breaks it. Work submitted by the RSP alone never
// advances this clock.
class DeviceFieldQueue {
public:
  void observe(std::uint64_t request, std::uint64_t now_us, PresentationFieldTime field = {}) {
    const std::scoped_lock lock(mutex_);
    const bool continuous = request && first_ && request == latest_ + 1U;
    if (!continuous) first_ = request;
    input_deadline_us_.store(0, std::memory_order_relaxed);
    const auto work_us = sampled_us_ && now_us > sampled_us_ ? now_us - sampled_us_ : 0U;
    sampled_us_ = 0;
    grace_us_ = record_interval(continuous, field, work_us);
    previous_ = field;
    latest_ = request;
    time_us_ = now_us;
  }

  // Both timestamps belong to the guest thread. The first accepted reply
  // measures the work up to the next original screen submission.
  void sampled(std::uint64_t now_us) {
    const std::scoped_lock lock(mutex_);
    if (latest_ && !sampled_us_) sampled_us_ = now_us;
  }

  // The host may wait to acquire the pad only while already rendered poses
  // can cover that wait. Reserve the longest recently observed production
  // time and at least one output slot. Start with one native field until
  // both a controller reply and the following screen have been observed.
  void displayed(std::uint64_t request, std::uint64_t now_us, unsigned rate,
                 unsigned ready_poses, PresentationInterval interval) {
    const std::scoped_lock lock(mutex_);
    if (!request || request != latest_ || !first_ || !rate || !interval.ticks ||
        !interval.count_frequency || !interval.elapsed_cycles) return;
    const auto field_us = std::uint64_t(interval.elapsed_cycles) * 1'000'000U /
                          interval.count_frequency / interval.ticks;
    const auto ready_us = std::uint64_t(ready_poses) * 1'000'000U / rate;
    const auto slot_us = (1'000'000ULL + rate - 1U) / rate;
    const auto reserve_us = work_reserve_us_ ? (std::max<std::uint64_t>)(slot_us, work_reserve_us_) : field_us;
    const auto slack = ready_us > reserve_us ? ready_us - reserve_us : 0U;
    input_deadline_us_.store(now_us + slack, std::memory_order_relaxed);
  }

  std::uint64_t input_deadline() const noexcept {
    return input_deadline_us_.load(std::memory_order_relaxed);
  }

  unsigned expired_intermediates(std::uint64_t request, std::uint64_t now_us,
                                 unsigned rate, unsigned remaining) const {
    const std::scoped_lock lock(mutex_);
    if (!request || !first_ || request < first_ || request >= latest_ ||
        !rate || !remaining || now_us <= time_us_) return 0U;
    if (latest_ - request > 1U) return remaining;
    const auto period = (1'000'000ULL + rate - 1U) / rate;
    const auto elapsed = now_us - time_us_;
    if (elapsed <= grace_us_) return 0U;
    const auto missed = (elapsed - grace_us_) / period;
    return missed < remaining ? static_cast<unsigned>(missed) : remaining;
  }

private:
  struct SourceInterval { std::uint64_t end = 0; unsigned cycles = 0; std::uint64_t work_us = 0; };

  std::uint64_t record_interval(bool continuous, PresentationFieldTime field, std::uint64_t work_us) {
    work_reserve_us_ = 0;
    const auto fields = field.field - previous_.field;
    const auto cycles = field.count - previous_.count;
    if (!continuous || !field.frequency || field.frequency != previous_.frequency ||
        field.field <= previous_.field || fields > max_continuous_presentation_fields ||
        field.count <= previous_.count || cycles > UINT32_MAX) {
      intervals_.fill({});
      cursor_ = 0;
      return 0U;
    }

    // Once a newer screen is available, retirement may use the variation in
    // recent native update durations plus one scanout field. A short update
    // following a long one can arrive while several valid older poses remain.
    // The second pending successor still takes precedence immediately.
    std::uint64_t longest = 0;
    // Both the cadence horizon and the input work reserve use only the last
    // second; an older spike must age out (AUDIT-20261124 A8).
    for (const auto& span : intervals_) {
      if (span.cycles && field.count - span.end <= field.frequency) {
        longest = (std::max)(longest, std::uint64_t(span.cycles));
        work_reserve_us_ = (std::max)(work_reserve_us_, span.work_us);
      }
    }
    work_reserve_us_ = (std::max)(work_reserve_us_, work_us);
    intervals_[cursor_] = {field.count, static_cast<unsigned>(cycles), work_us};
    cursor_ = (cursor_ + 1U) % intervals_.size();
    const auto horizon = (longest ? longest : cycles) + cycles / fields;
    return horizon > cycles ? (horizon - cycles) * 1'000'000ULL / field.frequency : 0U;
  }

  std::atomic<std::uint64_t> input_deadline_us_{};
  mutable std::mutex mutex_;
  // One second of original display changes at either supported VI rate.
  std::array<SourceInterval, 64> intervals_{};
  std::size_t cursor_ = 0;
  PresentationFieldTime previous_{};
  std::uint64_t grace_us_ = 0;
  std::uint64_t sampled_us_ = 0, work_reserve_us_ = 0;
  std::uint64_t first_ = 0, latest_ = 0, time_us_ = 0;
};

inline DeviceFieldQueue& device_field_queue() {
  static DeviceFieldQueue queue;
  return queue;
}

inline unsigned presentation_target(unsigned requested, unsigned display) {
  if (presentation_unlimited())
    return kUnlimitedPresentation;
  if (presentation_unlimited_requested())
    return display ? display : 60U;
  return presentation_vsync() && display && requested > display ? display
                                                                : requested;
}
} // namespace jfg
