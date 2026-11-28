#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

namespace jfg::rain {
inline constexpr unsigned screen_width = 320, screen_height = 240;
inline constexpr unsigned screen_pixels = screen_width * screen_height;
struct ProjectedDrop {
    unsigned slot;
    int x0, y0, x1, y1;
    std::uint32_t color;
    std::array<float, 3> world;
};
struct RainPixel {
    unsigned offset;
    std::uint16_t before, after;
    bool clear;
};
struct ProjectedRain {
    std::uint64_t tick = 0;
    unsigned address = 0, points = 0, count = 0, level = 0;
    std::vector<ProjectedDrop> drops;
    std::vector<RainPixel> edits;
};
struct RainHistory {
    struct NativeScreen {
        unsigned address = 0;
        std::uint64_t tick = 0;
        std::array<std::uint16_t,screen_pixels> words{};
    };
    std::mutex mutex;
    std::array<NativeScreen,3> screens{};
    std::array<std::shared_ptr<const ProjectedRain>,6> frames{};
    std::array<std::uint64_t,6> cuts{};
    unsigned next_screen = 0, next_frame = 0, next_cut = 0;
};
inline RainHistory& rain_history() {
    static RainHistory storage;
    return storage;
}
inline bool presentation_rain_enabled() {
    static const bool enabled = [] {
#if defined(_MSC_VER)
        char* raw = nullptr;
        std::size_t size = 0;
        (void)_dupenv_s(&raw,&size,"JFG_DIAGNOSTIC_RAIN_INTERPOLATION");
#else
        const char* raw = std::getenv("JFG_DIAGNOSTIC_RAIN_INTERPOLATION");
#endif
        const bool active = !raw || (raw[0] == '1' && raw[1] == 0);
#if defined(_MSC_VER)
        std::free(raw);
#endif
        return active;
    }();
    return enabled;
}
inline void keep_native_rain_screen(unsigned address,std::uint64_t tick,const void* pixels) {
    auto& history = rain_history();
    const std::scoped_lock lock(history.mutex);
    auto& screen = history.screens[(history.next_screen++) % history.screens.size()];
    screen.address = address;
    screen.tick = tick;
    std::memcpy(screen.words.data(),pixels,screen_pixels*sizeof(std::uint16_t));
}
inline bool publish_projected_rain(std::shared_ptr<ProjectedRain> frame,
        const std::uint16_t* before, const std::uint8_t* after) {
    auto& history = rain_history();
    const std::scoped_lock lock(history.mutex);
    const RainHistory::NativeScreen* base = nullptr;
    for (const auto& screen : history.screens) {
        if (screen.address == frame->address && screen.tick <= frame->tick &&
            frame->tick-screen.tick <= 8 && (!base || base->tick < screen.tick)) base = &screen;
    }
    if (!base) return false;
    for (unsigned i=0;i<screen_pixels;++i) {
        std::uint16_t value;
        std::memcpy(&value,after+2U*i,sizeof(value));
        if (before[i] != value)
            frame->edits.push_back({i^1U,before[i],value,before[i] == base->words[i]});
    }
    history.frames[(history.next_frame++) % history.frames.size()] = std::move(frame);
    return true;
}
inline void mark_rain_cut(std::uint64_t tick) {
    auto& history = rain_history();
    const std::scoped_lock lock(history.mutex);
    history.cuts[history.next_cut++ % history.cuts.size()] = tick;
}
struct RainInterval {
    std::shared_ptr<const ProjectedRain> previous, current;
};
inline RainInterval rain_interval(unsigned address,std::uint64_t tick) {
    const auto& frame_matches = [=](const auto& f) {
        return f && f->address == address && f->tick <= tick && tick-f->tick <= 6;
    };
    auto& history = rain_history();
    const std::scoped_lock lock(history.mutex);
    RainInterval out;
    for (const auto& f : history.frames)
        if (frame_matches(f) && (!out.current || f->tick > out.current->tick)) out.current = f;
    if (!out.current) return {};
    for (const auto& f : history.frames)
        if (f && f->tick < out.current->tick && (!out.previous || f->tick > out.previous->tick))
            out.previous = f;
    if (!out.previous || out.current->tick-out.previous->tick > 6 ||
        out.previous->points != out.current->points || out.previous->count != out.current->count ||
        out.previous->level != out.current->level) return {};
    for (const auto cut : history.cuts)
        if (cut && cut >= out.previous->tick && cut <= tick) return {};
    return out;
}
// One VI present can draw several images while the guest publishes newer rain.
class PresentedRainInterval {
public:
    const RainInterval& resolve(unsigned address, std::uint64_t tick) {
        if (address != address_ || tick != tick_) {
            address_ = address;
            tick_ = tick;
            frames_ = {};
        }
        if (!frames_.current) frames_ = rain_interval(address, tick);
        return frames_;
    }
private:
    unsigned address_ = 0;
    std::uint64_t tick_ = 0;
    RainInterval frames_;
};

inline void reset_rain_history() {
    auto& history = rain_history();
    const std::scoped_lock lock(history.mutex);
    for (auto& s : history.screens) s.address = 0;
    history.frames.fill({});
    history.cuts.fill(0);
}
} // namespace jfg::rain
