#pragma once
#include "jfg/renderer/rain_presentation.hpp"
#include <map>
#include <optional>
#include <tuple>

namespace jfg::reticle {
struct LineKey {
    unsigned player, weapon, definition, ordinal, style;
    bool operator!=(const LineKey& other) const {
        return std::tie(player,weapon,definition,ordinal,style) !=
            std::tie(other.player,other.weapon,other.definition,other.ordinal,other.style);
    }
};
struct BrushPixel {
    unsigned offset, add_rgb;
    std::uint16_t before, after;
};
struct Line {
    LineKey key{};
    int x0=0, y0=0, x1=0, y1=0;
    std::vector<BrushPixel> pixels;
    // The GPU sight uses this submission while the CPU paints the preceding bank.
    std::optional<std::array<int,2>> submitted_origin;
};
struct Frame {
    std::uint64_t tick=0;
    unsigned address=0, level=0;
    std::vector<Line> lines;
    std::vector<rain::RainPixel> edits;
};
struct History {
    std::array<std::shared_ptr<const Frame>,8> frames{};
    unsigned next=0;
    std::mutex mutex;
};
inline History& history() {
    static History value;
    return value;
}
inline void reset() {
    auto& h=history();
    std::scoped_lock lock(h.mutex);
    h.frames.fill({});
}
inline void publish(std::shared_ptr<Frame> frame,const std::uint8_t* framebuffer) {
    // Each plot knows its original RGB5551 input and output. Two strokes can meet at a T.
    // Keep the first input and final output, in original draw order.
    std::map<unsigned,rain::RainPixel> pixels;
    bool valid=true;
    for (const auto& line:frame->lines) for (const auto& brush:line.pixels) {
        const auto [it,inserted]=pixels.try_emplace(brush.offset,
            rain::RainPixel{brush.offset,brush.before,brush.after,false});
        if (!inserted) {
            valid &= it->second.after==brush.before;
            it->second.after=brush.after;
        }
    }
    if (valid && !pixels.empty()) {
        auto& h=rain::rain_history();
        std::scoped_lock lock(h.mutex);
        const rain::RainHistory::NativeScreen* base=nullptr;
        for (const auto& screen:h.screens)
            if (screen.address==frame->address && screen.tick<=frame->tick && frame->tick-screen.tick<=8 &&
                (!base || screen.tick>base->tick)) base=&screen;
        if (base) {
            for (auto& [pos,edit]:pixels) {
                std::uint16_t final_word;
                std::memcpy(&final_word,framebuffer+(pos^1U)*2,sizeof(final_word));
                if (final_word!=edit.after) {valid=false;break;}
                edit.clear=edit.before==base->words[pos^1U];
                if (edit.before!=edit.after) frame->edits.push_back(edit);
            }
        } else valid=false;
    }
    if (!valid) {frame->edits.clear();frame->lines.clear();}
    auto& h=history();std::scoped_lock lock(h.mutex);
    h.frames[h.next++%h.frames.size()]=std::move(frame);
}
struct Interval {std::shared_ptr<const Frame> previous,current;};
inline Interval interval(unsigned address,std::uint64_t tick) {
    auto& h=history();std::scoped_lock lock(h.mutex);Interval result;
    for (const auto& f:h.frames)
        if (f && f->address==address && f->tick<=tick && tick-f->tick<=6 &&
            (!result.current || f->tick>result.current->tick)) result.current=f;
    if (!result.current || result.current->edits.empty()) return {};
    for (const auto& f:h.frames)
        if (f && f->tick<result.current->tick && (!result.previous || f->tick>result.previous->tick)) result.previous=f;
    if (!result.previous || result.current->tick-result.previous->tick>6 ||
        result.current->level!=result.previous->level) return {};
    return result;
}
class PresentedInterval {
    Interval pair_;
    unsigned address_=0;
    std::uint64_t tick_=0;
public:
    const Interval& resolve(unsigned address,std::uint64_t tick) {
        if (address!=address_ || tick!=tick_ || !pair_.current) {
            address_=address;tick_=tick;pair_=interval(address,tick);
        }
        return pair_;
    }
};
// Pixel rectangles are drawn at output resolution. Fractional translations retain a crisp
// native-pixel footprint even when the sight moves only one native pixel in an update.
struct BrushRect {float x,y,width,height; unsigned rgb;};
inline bool sample(const Interval& pair,float alpha,std::vector<BrushRect>& rects) {
    rects.clear();
    if (!pair.previous || !pair.current || !(alpha>=0 && alpha<=1) ||
        pair.current->lines.size()!=pair.previous->lines.size() || pair.current->edits.empty()) return false;
    bool moving=false;
    for (std::size_t i=0;i<pair.current->lines.size();++i) {
        const auto& a=pair.previous->lines[i];
        const auto& b=pair.current->lines[i];
        if (a.key!=b.key || b.pixels.empty() || !a.submitted_origin || !b.submitted_origin ||
            (*a.submitted_origin)[0]!=b.x0 || (*a.submitted_origin)[1]!=b.y0) return false;
        const int dx=(*b.submitted_origin)[0]-b.x0, dy=(*b.submitted_origin)[1]-b.y0;
        moving |= dx!=0 || dy!=0;
        for (const auto& p:b.pixels)
            rects.push_back({float(p.offset%rain::screen_width)+static_cast<float>(dx)*alpha,
                float(p.offset/rain::screen_width)+static_cast<float>(dy)*alpha,1,1,p.add_rgb});
    }
    return moving;
}
} // namespace jfg::reticle
