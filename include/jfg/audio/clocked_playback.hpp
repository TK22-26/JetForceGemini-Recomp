#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace jfg::audio {

// The producer appends original stereo DMA samples. The consumer advances a
// source cursor on the audio device's clock and chooses the same waveform
// displacement for both channels. Only the producer grows the backing store.
class ClockedPlayback final {
    struct Frame {
        std::int16_t left, right;
    };
    static_assert(sizeof(Frame) == 4);

  public:
    struct Statistics {
        std::uint64_t submitted{}, consumed{}, delivered{}, missing{}, underruns{}, stretched{};
        std::uint32_t buffered{};
        bool starved{};
    };
    // drain_above/drain_target (seconds of source PCM): when nonzero, latency
    // added by earlier stretches is played out slightly faster with the same
    // pitch-preserving overlap. Draining starts above drain_above and stops
    // below drain_target; zero keeps the original unity-or-slower policy.
    void configure(unsigned frequency, double drain_above = 0.0, double drain_target = 0.0) {
        stats_ = {};
        input_.clear();
        stage_read_ = stage_size_ = stage_input_ = 0;
        position_ = 0;
        have_overlap_ = false;
        restart_clock();
        drain_above_ = drain_target < drain_above ? drain_above : 0.0;
        drain_target_ = drain_target;
        draining_ = false;
        frequency_ = frequency;
        hop_ = (std::max)(std::size_t{1}, std::size_t{frequency} * 14 / 1000);
        search_ = std::size_t{frequency} * 8 / 1000;
        overlap_.resize(hop_);
        output_.resize(hop_);
        input_.reserve(frequency / 2);
    }
    void restart_clock() noexcept {
        last_time_ = 0;
        speed_ = 1.0;
        previous_seconds_ = 0;
    }

    void push(std::span<const std::uint8_t> bytes, double now) {
        const std::size_t frames = bytes.size() / sizeof(Frame);
        if (!frames)
            return;
        const auto cursor = static_cast<std::size_t>(position_);
        // Retain one complete analysis window behind the cursor so an
        // incomplete last grain can still align to genuine source samples.
        const auto history = 2 * hop_ + search_;
        if (cursor > history + frequency_ / 4) {
            const auto discard = cursor - history;
            input_.erase(input_.begin(), input_.begin() + static_cast<std::ptrdiff_t>(discard));
            position_ -= static_cast<double>(discard);
        }
        const auto end = input_.size();
        input_.resize(end + frames);
        std::memcpy(input_.data() + end, bytes.data(), frames * sizeof(Frame));
        stats_.submitted += frames;
        const double dt = now - last_time_;
        if (previous_seconds_ > 0.0 && dt >= 0.0 && dt < 0.75) {
            const double weight = previous_seconds_ / (0.22 + previous_seconds_);
            const double period = std::clamp(dt / previous_seconds_, 0.05, 8.0);
            speed_ = 1.0 / ((1.0 - weight) / speed_ + weight * period);
        } else
            speed_ = 1.0;
        last_time_ = now;
        previous_seconds_ = static_cast<double>(frames) / frequency_;
    }

    // Called by the device. All storage is allocated outside the callback.
    // Return and count the genuine output. A short read is a real underrun.
    std::size_t read(std::span<std::uint8_t> bytes) noexcept {
        std::size_t written = 0, requested = bytes.size() / sizeof(Frame);
        while (written < requested) {
            if (stage_read_ == stage_size_ && !synthesize())
                break;
            const auto n = (std::min)(requested - written, stage_size_ - stage_read_);
            std::memcpy(bytes.data() + written * sizeof(Frame), output_.data() + stage_read_,
                        n * sizeof(Frame));
            if (stage_stretched_)
                stats_.stretched += n;
            written += n;
            stage_read_ += n;
        }
        stats_.delivered += written;
        if (written < requested) {
            std::memset(bytes.data() + written * sizeof(Frame), 0,
                        (requested - written) * sizeof(Frame));
            stats_.missing += requested - written;
            if (!stats_.starved)
                ++stats_.underruns;
            stats_.starved = true;
        } else
            stats_.starved = false;
        return written;
    }

    [[nodiscard]] Statistics statistics() const noexcept {
        auto result = stats_;
        const auto raw = input_.size() - static_cast<std::size_t>(position_);
        // A partially delivered output grain still owns a proportionate
        // number of source frames. Keep both DMA counters in source units.
        const auto staged =
            stage_size_ ? stage_input_ - (stage_input_ * stage_read_ / stage_size_) : 0;
        result.consumed = stats_.submitted - raw - staged;
        result.buffered = static_cast<std::uint32_t>(
            (std::min)(raw + staged, std::size_t{UINT32_MAX / sizeof(Frame)}));
        return result;
    }

  private:
    std::uint64_t distance(std::size_t index) const noexcept {
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < hop_; i += 3) {
            const std::int64_t l = input_[index + i].left - overlap_[i].left;
            const std::int64_t r = input_[index + i].right - overlap_[i].right;
            value += static_cast<std::uint64_t>(l * l + r * r);
        }
        return value;
    }
    std::size_t align(std::size_t index, std::size_t last) const noexcept {
        const auto lo = index > search_ ? index - search_ : 0;
        const auto hi = (std::min)(last, index + search_);
        auto best = index;
        auto error = distance(best);
        const auto consider = [&](std::size_t i) {
            const auto score = distance(i);
            if (score < error) {
                best = i;
                error = score;
            }
        };
        for (auto i = lo; i <= hi && error; i += 4)
            consider(i);
        const auto begin = (std::max)(lo, best > 3 ? best - 3 : 0);
        const auto end = (std::min)(hi, best + 3);
        for (auto i = begin; i <= end && error; ++i)
            consider(i);
        return best;
    }
    bool synthesize() noexcept {
        const std::size_t cursor = static_cast<std::size_t>(position_);
        const std::size_t remaining = input_.size() - cursor;
        stage_read_ = stage_size_ = stage_input_ = 0;
        stage_stretched_ = false;
        if (!remaining) {
            have_overlap_ = false;
            return false;
        }
        const double buffered = (static_cast<double>(input_.size()) - position_) / frequency_;
        // Keep unity playback bit-exact while the producer keeps pace. A low
        // reserve can be observed here even if the game thread is stalled.
        // Times are measured in seconds of source PCM at its native DAC rate.
        constexpr double target_reserve = 0.155;
        constexpr double low_reserve = 0.125;
        constexpr double response_time = 0.18;
        // If the reserve drops below two source packets, a loading burst can
        // deliver less than a quarter of a source second per device second.
        // Allow a deeper stretch here while the cursor still advances on
        // every grain. A stopped producer must eventually report the gap.
        const double minimum_speed = 0.125 + 0.125 * std::clamp(buffered / 0.08, 0.0, 1.0);
        double speed = 1.0;
        if (buffered < low_reserve || speed_ < 0.955) {
            draining_ = false;
            speed = std::clamp(speed_ + (buffered - target_reserve) / response_time, minimum_speed,
                               1.0);
            speed = (std::min)(speed, std::clamp(buffered / target_reserve, minimum_speed, 1.0));
        } else if (drain_above_ > 0.0) {
            // A slower stretch keeps the producer's audio, so without this
            // each stall leaves the queue permanently longer (AUDIT-20261124 A1).
            // The producer-rate branch above already owns any slow source.
            if (buffered > drain_above_)
                draining_ = true;
            else if (buffered < drain_target_)
                draining_ = false;
            if (draining_)
                speed = kDrainSpeed;
        }
        // Return directly to the input once an aligned overlap has been
        // emitted. No time conversion or gain change occurs at unity speed.
        if ((!have_overlap_ && speed == 1.0) || input_.size() < 2 * hop_) {
            stage_size_ = (std::min)(remaining, hop_);
            std::memcpy(output_.data(), input_.data() + cursor, stage_size_ * sizeof(Frame));
            stage_input_ = stage_size_;
            position_ = static_cast<double>(cursor + stage_size_);
            return true;
        }
        const auto last = input_.size() - 2 * hop_;
        const auto nominal = (std::min)(cursor, last);
        const auto start = have_overlap_ ? align(nominal, last) : nominal;
        const double available = static_cast<double>(input_.size()) - position_;
        stage_size_ = (std::min)(hop_, static_cast<std::size_t>(std::ceil(available / speed)));
        for (std::size_t i = 0; i < stage_size_; ++i) {
            const auto &next = input_[start + i];
            if (!have_overlap_) {
                output_[i] = next;
                continue;
            }
            const auto mix = [&](int a, int b) {
                return static_cast<std::int16_t>(a + (b - a) * static_cast<int>(i) /
                                                         static_cast<int>(hop_));
            };
            output_[i] = {mix(overlap_[i].left, next.left), mix(overlap_[i].right, next.right)};
        }
        if (speed == 1.0 && remaining >= 2 * hop_) {
            position_ = static_cast<double>(start + stage_size_);
            have_overlap_ = false;
        } else {
            position_ =
                (std::min)(static_cast<double>(input_.size()), position_ + static_cast<double>(stage_size_) * speed);
            std::memcpy(overlap_.data(), input_.data() + start + hop_, hop_ * sizeof(Frame));
            have_overlap_ = true;
            stage_stretched_ = true;
        }
        stage_input_ = static_cast<std::size_t>(position_) - cursor;
        return true;
    }

    static constexpr double kDrainSpeed = 1.02;
    Statistics stats_{};
    double drain_above_{}, drain_target_{};
    bool draining_{};
    unsigned frequency_{};
    std::size_t hop_{}, search_{}, stage_read_{}, stage_size_{}, stage_input_{};
    std::vector<Frame> input_, output_, overlap_;
    double position_{}, last_time_{}, previous_seconds_{}, speed_{1.0};
    bool have_overlap_{}, stage_stretched_{};
};
} // namespace jfg::audio
