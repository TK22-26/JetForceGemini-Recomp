#pragma once
#include "jfg/renderer/rain_presentation.hpp"
#include "jfg/runtime/execution_local.hpp"
#include <bit>
namespace jfg::boot::native::detail {
// Scoped to the original rain routine. Its line helper also draws unrelated
// effects elsewhere, so identify a particle by its caller and array cursor.
class RainPresentationCapture {
    struct CaptureTag {};
    static RainPresentationCapture*& current_capture() {
        return jfg::runtime::execution_local<RainPresentationCapture*, CaptureTag>();
    }
    RainPresentationCapture* parent_ = nullptr;
    State* state_ = nullptr;
    std::shared_ptr<jfg::rain::ProjectedRain> frame_;
    std::vector<std::uint16_t> before_;
public:
    RainPresentationCapture(State& state,std::uint32_t target,const recomp_context& ctx) {
        using namespace jfg::rain;
        if (target != game_code("game.rainFastDraw") && target != game_code("game.cpuLine")) return;
        if (!state.presentation_identity_enabled || !presentation_rain_enabled()) return;
        NativeGameMemory ram({state.rdram,kRdramSize});
        const auto stack = static_cast<std::uint32_t>(ctx.r29);
        if (target == game_code("game.cpuLine")) {
            auto* active = current_capture();
            if (!active || !active->frame_ || !ram.valid(stack,0x20) ||
                std::uint32_t(ctx.r31) != game_code("game.rainFastDraw")+0x19CU) return;
            auto& frame = *active->frame_;
            const auto remaining = static_cast<unsigned>(ctx.r16);
            if (remaining >= frame.count) return;
            const auto slot = frame.count - 1U - remaining;
            const auto point = frame.points + slot*12U;
            if (std::uint32_t(ctx.r17) != point+12U ||
                (std::uint32_t(ctx.r4)&0x1FFFFFFFU) != frame.address ||
                ctx.r5 != screen_width || ctx.r6 != screen_height) return;
            const auto x0 = std::int32_t(ctx.r7), y0 = std::int32_t(ram.u32(stack+16));
            const auto x1 = std::int32_t(ram.u32(stack+20)), y1 = std::int32_t(ram.u32(stack+24));
            if (unsigned(x0)>=screen_width || unsigned(x1)>=screen_width ||
                unsigned(y0)>=screen_height || unsigned(y1)>=screen_height) return;
            frame.drops.push_back({slot,x0,y0,x1,y1,ram.u32(stack+28),{
                std::bit_cast<float>(ram.u32(point)),std::bit_cast<float>(ram.u32(point+4)),
                std::bit_cast<float>(ram.u32(point+8))}});
            return;
        }
        const auto address = std::uint32_t(ctx.r4), count = std::uint32_t(ctx.r7);
        if (ctx.r5 != screen_width || ctx.r6 != screen_height || !count || count>4096U ||
            (address&3U) || !ram.valid(address,screen_pixels*2) || !ram.valid(stack,0x18U)) return;
        const auto points = ram.u32(stack+16);
        if (!ram.valid(points,count*12U)) return;
        // A spatial or full-screen fade transforms line colors at the leaf.
        // Its authored image continues through the original presentation path.
        const auto* post = state.rain_fade.post;
        if (post && (post->fade.simple_in || post->fade.spatial.supported)) {
            mark_rain_cut(state.vi_retraces);
            return;
        }
        frame_ = std::make_shared<ProjectedRain>();
        frame_->tick = state.vi_retraces;
        frame_->address = address&0x1FFFFFFFU;
        frame_->count = count;
        frame_->points = points;
        frame_->level = game_view(ram).u32(game_data_ref("globals.currentLevel"));
        before_.resize(screen_pixels);
        std::memcpy(before_.data(),state.rdram+frame_->address,screen_pixels*2);
        parent_ = current_capture();
        current_capture() = this;
        state_ = &state;
    }
    ~RainPresentationCapture() {
        if (!state_) return;
        current_capture() = parent_;
        const bool published = jfg::rain::publish_projected_rain(frame_,before_.data(),state_->rdram+frame_->address);
        if (state_->gameplay_trace) {
            const auto clear = std::count_if(frame_->edits.begin(),frame_->edits.end(),
                [](const auto& edit) {return edit.clear;});
            state_->gameplay_trace.event("rain-history",{frame_->tick,frame_->address,frame_->points,frame_->count,
                frame_->drops.size(),frame_->edits.size(),static_cast<std::uint64_t>(clear),published});
        }
    }
};
} // namespace jfg::boot::native::detail
