#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>

#include <chrono>

namespace jfg {
// A short late wake does not move every future deadline. Once an output
// misses the nearest intended slot, restart there instead of issuing two
// nearly simultaneous frames to catch up.
template<typename Clock, typename Duration>
inline std::chrono::time_point<Clock,Duration> presentation_slot_anchor(
        std::chrono::time_point<Clock,Duration> previous,
        std::chrono::time_point<Clock,Duration> actual, Duration period) {
    using Time = std::chrono::time_point<Clock,Duration>;
    if (previous == Time{} || period <= Duration::zero()) return actual;
    const auto due = previous + period;
    if (actual < due || actual - due >= period / 2) return actual;
    return due;
}
// An authored frame lasts ticks/rate seconds. PAL's 3/50 second interval
// cannot be represented by an integer FPS value. Keep this ratio through
// ownership, scheduling, interpolation weights and the presentation deadline.
inline constexpr unsigned max_continuous_presentation_fields = 6U;

struct PresentationFieldTime {
    std::uint64_t field = 0;
    std::uint64_t count = 0;
    unsigned frequency = 0;
};

struct PresentationInterval {
    unsigned ticks = 0;
    unsigned rate = 0;
    // Field indices identify adjacent scenes. Device cycles measure their duration.
    unsigned elapsed_cycles = 0;
    unsigned count_frequency = 0;

    static PresentationInterval between(unsigned ticks, unsigned rate,
            PresentationFieldTime previous, PresentationFieldTime current) noexcept {
        PresentationInterval span{ticks, rate};
        if (previous.frequency && previous.frequency == current.frequency &&
            current.field > previous.field && current.field - previous.field == ticks &&
            current.count > previous.count && current.count - previous.count <= UINT32_MAX) {
            span.elapsed_cycles = static_cast<unsigned>(current.count - previous.count);
            span.count_frequency = current.frequency;
        }
        return span;
    }
    unsigned duration_ticks() const noexcept { return count_frequency ? elapsed_cycles : ticks; }
    unsigned frequency() const noexcept { return count_frequency ? count_frequency : rate; }
    explicit operator bool() const noexcept { return ticks != 0U && rate != 0U; }
    bool operator==(const PresentationInterval& other) const noexcept {
        return ticks == other.ticks && rate == other.rate && elapsed_cycles == other.elapsed_cycles &&
            count_frequency == other.count_frequency;
    }
    bool operator!=(const PresentationInterval& other) const noexcept { return !(*this == other); }
    bool below_rate(unsigned target) const noexcept {
        return bool(*this) && std::uint64_t(target) * duration_ticks() > frequency();
    }
    double seconds() const noexcept { return *this ? double(duration_ticks()) / frequency() : 0.0; }
    std::int64_t microseconds() const noexcept {
        return *this ? static_cast<std::int64_t>(std::uint64_t(duration_ticks()) * 1000000U / frequency()) : 0;
    }
    // Compatibility/diagnostic hint only. Scheduling never divides by this.
    unsigned rate_hint() const noexcept {
        return *this ? static_cast<unsigned>((std::uint64_t(frequency()) + duration_ticks() - 1U) / duration_ticks()) : 0U;
    }
};

// A measured pair owns its remaining poses even if the next scene is queued
// early. Compare the measured cost per pose to the time left per output.
inline bool remaining_poses_fit(PresentationInterval interval, std::int64_t elapsed_us,
        std::int64_t render_us, unsigned rendered, unsigned remaining) noexcept {
    const auto duration = interval.microseconds();
    if (!rendered || !remaining || render_us <= 0 || elapsed_us < 0 || elapsed_us >= duration)
        return false;
    const auto cost_per_pose = render_us / rendered + (render_us % rendered != 0);
    return cost_per_pose <= (duration - elapsed_us) / remaining;
}

// Integer phase accumulation in units of 1/(VI rate * target rate) seconds.
// Changing the authored VI interval preserves the fractional output remainder.
// Changing the VI clock or output rate starts a new timeline. Offscreen tasks
// must not call begin/reset, because they do not own presentation time.
class PresentationCadence {
public:
    void reset() noexcept { *this = PresentationCadence{}; }
    unsigned begin(PresentationInterval interval, unsigned target) {
        if (!interval.below_rate(target))
            throw std::invalid_argument("Presentation target must exceed the authored rate");
        if (rate_ != interval.frequency() || vi_rate_ != interval.rate || target_ != target) reset();
        rate_ = interval.frequency();
        vi_rate_ = interval.rate;
        target_ = target;
        // Remove elapsed time without discarding the fractional phase. This
        // also bounds the arithmetic during arbitrarily long sessions.
        const auto elapsed = (std::min)(logical_, display_);
        logical_ -= elapsed;
        display_ -= elapsed;
        step_ = std::uint64_t(target) * interval.duration_ticks();
        logical_ += step_;
        const auto frames = static_cast<unsigned>((logical_ - display_) / rate_);
        // Fractional device time determines how many output slots belong to this
        // pair. The final slot must still display the exact authored endpoint.
        interval_start_ = display_;
        measured_span_ = interval.count_frequency ? std::uint64_t(frames) * rate_ : 0U;
        return frames;
    }
    float alpha() const noexcept {
        if (!step_) return 1.0f;
        if (measured_span_)
            return static_cast<float>((std::min)(1.0, double(display_ - interval_start_) / double(measured_span_)));
        return static_cast<float>(std::clamp(
            (double(step_) + double(display_) - double(logical_)) / double(step_), 0.0, 1.0));
    }
    // A skipped/reduced output consumes the same interval as a rendered one.
    void advance(unsigned count = 1U) noexcept { display_ += std::uint64_t(rate_) * count; }
private:
    unsigned rate_ = 0, vi_rate_ = 0, target_ = 0;
    std::uint64_t interval_start_ = 0, measured_span_ = 0;
    std::uint64_t logical_ = 0, display_ = 0, step_ = 0;
};
} // namespace jfg
