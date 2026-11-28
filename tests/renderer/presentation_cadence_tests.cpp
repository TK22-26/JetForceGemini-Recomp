#include "jfg/renderer/presentation_cadence.hpp"
#include <cstdlib>
static void require(bool value) { if (!value) std::abort(); }
int main() {
    {
        // The NTSC Bog programs roughly 59.826 fields per second. Keep partial
        // output slots over mixed updates and present both ends of each pair.
        constexpr unsigned frequency = 46'875'000, cycles_per_field = 783'520, target = 120;
        jfg::PresentationCadence cadence;
        jfg::PresentationFieldTime stamp{1, cycles_per_field, frequency};
        std::uint64_t total = 0, outputs = 0;
        for (unsigned i = 0; i < 1800; ++i) {
            const unsigned fields = 3 + i % 4;
            const jfg::PresentationFieldTime next{stamp.field + fields,
                stamp.count + fields * cycles_per_field, frequency};
            const auto interval = jfg::PresentationInterval::between(fields, 60, stamp, next);
            const auto slots = cadence.begin(interval, target);
            total += fields * cycles_per_field;
            outputs += slots;
            require(outputs == total * target / frequency);
            require(cadence.alpha() == 0.0f && slots > 1U);
            cadence.advance(slots - 1U);
            require(cadence.alpha() > 0.0f && cadence.alpha() < 1.0f);
            cadence.advance();
            require(cadence.alpha() == 1.0f);
            stamp = next;
        }
        require(outputs > total / cycles_per_field * 2U);
        const jfg::PresentationInterval nominal{4U, 60U};
        require(jfg::PresentationInterval::between(4, 60, {}, stamp) == nominal);
        require(jfg::PresentationInterval::between(4, 60, stamp, stamp) == nominal);
        require(jfg::PresentationInterval::between(4, 60, {3, 1000, frequency},
            {8, 3000, frequency}) == nominal);
    }
    // Rational scheduling uses the same class as the RT64 workload adapter.
    // Long mixed PAL intervals must emit exactly floor(total VI * target / 50)
    // outputs, with no rounding to 16/17 FPS or phase reset on cadence changes.
    for (unsigned rate : {50U, 60U}) for (unsigned target : {60U, 120U, 144U, 165U, 360U, 1000U}) {
        jfg::PresentationCadence cadence;
        std::uint64_t elapsed = 0, outputs = 0;
        for (unsigned sample = 0; sample < 20000U; ++sample) {
            const unsigned ticks = 2U + sample % 5U;
            const jfg::PresentationInterval interval{ticks, rate};
            const auto count = cadence.begin(interval, target);
            elapsed += ticks;
            require(count && outputs + count == elapsed * target / rate);
            float previous = cadence.alpha();
            require(previous >= 0.0f && previous <= 1.0f);
            for (unsigned frame = 0; frame < count; ++frame) {
                cadence.advance();
                const auto alpha = cadence.alpha();
                require(alpha >= previous && alpha <= 1.0f);
                previous = alpha;
            }
            outputs += count;
        }
    }
    {
        jfg::PresentationCadence rendered, skipped;
        for (unsigned sample = 0; sample < 1000U; ++sample) {
            const jfg::PresentationInterval interval{3U + sample % 4U, 50U};
            const auto count = rendered.begin(interval,144U);
            require(skipped.begin(interval,144U) == count);
            // Frame reduction, early workload termination, and a costly frame
            // all consume presentation slots without altering the next phase.
            for (unsigned frame = 0; frame < count; ++frame) rendered.advance();
            skipped.advance(count);
            require(rendered.alpha() == skipped.alpha());
        }
        require(rendered.begin({3U,50U},120U) == 7U); // Output rate change resets.
        rendered.advance(7U);
        require(rendered.begin({3U,60U},120U) == 6U); // VI rate change resets.
        rendered.advance(6U);rendered.reset();
        require(rendered.begin({3U,50U},120U) == 7U);
        const jfg::PresentationInterval pal{3U,50U};
        require(pal.microseconds()==60000 && pal.seconds()==0.06);
        require(pal.below_rate(17U) && !pal.below_rate(16U));
        require(!jfg::PresentationInterval{}.below_rate(120U));
        bool rejected=false;try {rendered.begin({3U,50U},16U);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected);
    }
    {
        const jfg::PresentationInterval bog{4U, 60U};
        require(jfg::remaining_poses_fit(bog, 6005, 5874, 7U, 1U));
        require(jfg::remaining_poses_fit(bog, 64666, 3000, 3U, 2U));
        require(!jfg::remaining_poses_fit(bog, 64667, 3000, 3U, 2U));
        require(!jfg::remaining_poses_fit(bog, 64666, 3001, 3U, 2U));
        require(!jfg::remaining_poses_fit(bog, 66666, 1, 1U, 1U));
        require(!jfg::remaining_poses_fit({}, 0, 1, 1U, 1U));
        require(!jfg::remaining_poses_fit(bog, 0, 0, 1U, 1U));
        require(!jfg::remaining_poses_fit(bog, 0, 1, 0U, 1U));
        require(!jfg::remaining_poses_fit(bog, 0, 1, 1U, 0U));
    }
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono;
    const auto period = duration_cast<Clock::duration>(milliseconds(8));
    const auto origin = Clock::time_point{seconds(1)};
    require(jfg::presentation_slot_anchor(Clock::time_point{}, origin, period) == origin);
    auto anchor = origin;
    for (unsigned i = 1; i <= 1000; ++i) {
        const auto due = origin + period * i;
        anchor = jfg::presentation_slot_anchor(anchor, due + milliseconds(1), period);
        require(anchor == due);
    }
    const auto late = anchor + 5 * period;
    require(jfg::presentation_slot_anchor(anchor, late, period) == late);
    require(jfg::presentation_slot_anchor(anchor, anchor, period) == anchor);
    return 0;
}
