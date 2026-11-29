#include "jfg/audio/clocked_playback.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <span>
#include <vector>

namespace {
using jfg::audio::ClockedPlayback;
using Signal = std::vector<std::int16_t>;

void check(bool ok, const char *message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void push(ClockedPlayback &player, const Signal &samples, std::size_t first, std::size_t frames,
          double time) {
    const auto *bytes = reinterpret_cast<const std::uint8_t *>(samples.data() + 2 * first);
    player.push({bytes, frames * 4}, time);
}

std::size_t read(ClockedPlayback &player, Signal &output) {
    auto *bytes = reinterpret_cast<std::uint8_t *>(output.data());
    return player.read({bytes, output.size() * sizeof(output[0])});
}

void check_accounting(const ClockedPlayback &player) {
    const auto s = player.statistics();
    check(s.submitted == s.consumed + s.buffered, "lost or double-counted source frames");
    check(s.stretched <= s.delivered, "counted undelivered output");
}

void healthy_playback(unsigned rate) {
    Signal source(2 * rate * 4);
    std::uint32_t noise = 17;
    for (auto &value : source) {
        noise = 1664525U * noise + 1013904223U;
        value = static_cast<std::int16_t>((noise >> 17) - 16384);
    }
    ClockedPlayback player;
    player.configure(rate);
    std::size_t submitted = rate / 5, played = 0;
    push(player, source, 0, submitted, 0.0);
    player.restart_clock();
    constexpr std::array<std::size_t, 4> requests{251, 256, 373, 128};
    std::size_t callback = 0;
    while (played < 3U * rate) {
        const std::size_t frames = requests[callback++ % requests.size()];
        Signal output(2 * frames);
        check(read(player, output) == frames, "healthy source underrun");
        check(std::equal(output.begin(), output.end(), source.data() + 2 * played),
              "unity playback changed the source");
        played += frames;
        push(player, source, submitted, frames, static_cast<double>(played) / rate);
        submitted += frames;
        check_accounting(player);
    }
    check(player.statistics().stretched == 0, "healthy clock stretched");
}

void slow_source(unsigned rate, unsigned tone, double producer_speed) {
    Signal source(2 * rate * 7);
    for (std::size_t i = 0; i < source.size() / 2; ++i) {
        const auto sample = static_cast<std::int16_t>(
            14000 * std::sin(2.0 * std::numbers::pi * tone * static_cast<double>(i) / rate));
        source[2 * i] = sample;
        source[2 * i + 1] = static_cast<std::int16_t>(-sample);
    }
    ClockedPlayback player;
    player.configure(rate);
    const auto reserve = rate * 16U / 100U;
    push(player, source, 0, reserve, 0);
    player.restart_clock();
    const unsigned packet = rate / 30U;
    std::size_t submitted = reserve, played = 0, measured = 0, edges = 0;
    std::int16_t previous = 0;
    while (played < 6U * rate) {
        const auto now = static_cast<double>(played) / rate;
        if (static_cast<double>(submitted - reserve + packet) / (rate * producer_speed) <= now) {
            push(player, source, submitted, packet, now);
            submitted += packet;
        }
        Signal output(256 * 2);
        check(read(player, output) == 256, "slow producer underrun");
        for (std::size_t i = 0; i < output.size(); i += 2) {
            check(output[i] == -output[i + 1], "lost stereo phase during stretch");
            if (played >= rate) {
                edges += previous < 0 && output[i] >= 0;
                ++measured;
            }
            previous = output[i];
        }
        played += 256;
        check_accounting(player);
    }
    const double hz = static_cast<double>(edges) * rate / static_cast<double>(measured);
    check(std::abs(hz - tone) < std::max(2.0, .01 * tone), "pitch drift under sustained load");
    const auto s = player.statistics();
    check(s.underruns == 0 && s.missing == 0 && s.delivered == played, "output accounting");
    check(s.stretched > rate && s.consumed < played * 9 / 10, "duration did not adapt");
}

// Latency left by an earlier stretch is played out at a small tempo change
// with the same pitch, then unity playback resumes (AUDIT-20261124 A1).
void drains_accumulated_latency(unsigned rate, unsigned tone) {
    Signal source(2 * rate * 12);
    for (std::size_t i = 0; i < source.size() / 2; ++i) {
        const auto sample = static_cast<std::int16_t>(
            14000 * std::sin(2.0 * std::numbers::pi * tone * static_cast<double>(i) / rate));
        source[2 * i] = sample;
        source[2 * i + 1] = static_cast<std::int16_t>(-sample);
    }
    ClockedPlayback player;
    player.configure(rate, 0.21, 0.17);
    std::size_t submitted = rate * 3 / 10, played = 0, measured = 0, edges = 0;
    push(player, source, 0, submitted, 0);
    player.restart_clock();
    std::uint64_t stretched_late = 0;
    std::int16_t previous = 0;
    while (played < 9U * rate) {
        Signal output(256 * 2);
        check(read(player, output) == 256, "draining underran");
        for (std::size_t i = 0; i < output.size(); i += 2) {
            check(output[i] == -output[i + 1], "lost stereo phase while draining");
            if (played >= rate) {
                edges += previous < 0 && output[i] >= 0;
                ++measured;
            }
            previous = output[i];
        }
        played += 256;
        push(player, source, submitted, 256, static_cast<double>(played) / rate);
        submitted += 256;
        check_accounting(player);
        if (!stretched_late && played >= 8U * rate)
            stretched_late = player.statistics().stretched;
    }
    const auto s = player.statistics();
    const double buffered = static_cast<double>(s.buffered) / rate;
    // Stopping re-aligns the overlap, returning at most one search window.
    check(buffered < 0.19 && buffered > 0.16, "latency not drained to target");
    check(s.stretched > 0 && s.stretched == stretched_late, "drain did not stop at target");
    check(s.underruns == 0 && s.missing == 0, "drain output accounting");
    const double hz = static_cast<double>(edges) * rate / static_cast<double>(measured);
    check(std::abs(hz - tone) < std::max(2.0, .01 * tone), "pitch changed while draining");
    // Below the drain threshold the original unity policy is unchanged.
    ClockedPlayback steady;
    steady.configure(rate, 0.21, 0.17);
    push(steady, source, 0, rate / 5, 0);
    steady.restart_clock();
    std::size_t steady_played = 0, steady_submitted = rate / 5;
    while (steady_played < rate) {
        Signal output(256 * 2);
        check(read(steady, output) == 256, "steady drain-enabled underrun");
        check(std::equal(output.begin(), output.end(), source.data() + 2 * steady_played),
              "drain changed healthy unity playback");
        steady_played += 256;
        push(steady, source, steady_submitted, 256, static_cast<double>(steady_played) / rate);
        steady_submitted += 256;
    }
    check(steady.statistics().stretched == 0, "drain engaged below its threshold");
}

void finite_source() {
    ClockedPlayback player;
    player.configure(22018);
    Signal output(2 * 257, 42);
    check(read(player, output) == 0, "empty player supplied PCM");
    check(std::all_of(output.begin(), output.end(), [](auto x) { return x == 0; }),
          "deficit not silent");
    check(read(player, output) == 0 && player.statistics().underruns == 1,
          "double-counted starvation");
    Signal short_input(2 * 3640, 381);
    push(player, short_input, 0, 3640, 1);
    std::size_t missing = 514, supplied = 0;
    while (supplied <= 8 * 3640 + 257) {
        const auto frames = read(player, output);
        supplied += frames;
        missing += 257 - frames;
        check_accounting(player);
        if (frames != 257) {
            check(std::all_of(output.data(), output.data() + 2 * frames,
                              [](auto x) { return x == 381; }),
                  "invalid last grain");
            check(std::all_of(output.data() + 2 * frames, output.data() + output.size(),
                              [](auto x) { return x == 0; }),
                  "missing tail not silent");
            break;
        }
    }
    const auto s = player.statistics();
    check(s.buffered == 0 && s.starved && s.underruns == 2 && s.missing == missing,
          "hidden deficit");
    check(s.delivered == supplied && s.consumed == 3640, "incorrect end-of-stream counts");
    player.configure(48000);
    check(player.statistics().submitted == 0 && player.statistics().missing == 0,
          "reopen retained prior state");
}
} // namespace

int main() {
    for (const auto rate : {8000U, 22018U, 44100U, 48000U, 96000U})
        healthy_playback(rate);
    for (const auto tone : {110U, 440U, 1700U}) {
        for (const auto speed : {.18, .43, .6, .8})
            slow_source(22018, tone, speed);
    }
    for (const auto tone : {110U, 440U, 1700U})
        drains_accumulated_latency(22018, tone);
    finite_source();
}
