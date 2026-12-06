#pragma once
#include "jfg/renderer/reticle_presentation.hpp"

namespace jfg::boot::native::detail {
// The target overlay queues lines on the game stack. A later CPU effect consumes
// the other queue bank and issues individual additive plots on the framebuffer.
class ReticleCapture {
    static constexpr auto output=game_code("game.fxOutputLines");
    static constexpr auto rg=output-0x6A0, rgb=output-0x76C;
    struct DrawTag {};struct OutputTag {};
    static ReticleCapture*& draw_scope() {return jfg::runtime::execution_local<ReticleCapture*,DrawTag>();}
    static ReticleCapture*& output_scope() {return jfg::runtime::execution_local<ReticleCapture*,OutputTag>();}
    State* state_=nullptr;
    const recomp_context* ctx_=nullptr;
    ReticleCapture* parent_=nullptr;
    unsigned target_=0,player_=0,weapon_=0,ordinal_=0,bank_=0,count_=0;
    std::uint64_t draw_serial_=0;
    unsigned line_index_=0,offset_=0,add_=0,sight_matrix_=0;
    unsigned sight_list_pointer_=0,sight_list_start_=0;
    std::uint16_t before_=0;
    jfg::reticle::LineKey key_{};
    std::vector<State::QueuedReticleLine> queued_;
    std::shared_ptr<jfg::reticle::Frame> frame_;
    // Read only the commands emitted by this target draw after its matrix push.
    void capture_sight(NativeGameMemory& ram) const {
        if (!sight_matrix_ || !sight_list_pointer_) return;
        const auto end=ram.u32(sight_list_pointer_);
        if ((sight_list_start_&7U) || (end&7U) || end<sight_list_start_ ||
            end-sight_list_start_<16U || end-sight_list_start_>512U ||
            !ram.valid(sight_list_start_,end-sight_list_start_)) return;
        unsigned vertices=0,triangles=0;
        for (auto p=sight_list_start_;p<=end-16U;p+=8U) {
            const auto source=ram.u32(p+4U);
            if (ram.u32(p)!=(0x04600080U | ((source&6U)<<16U)) ||
                ram.u32(p+8U)!=0x05300040U) continue;
            if (vertices) return;
            vertices=source;
            triangles=ram.u32(p+12U);
        }
        if (vertices && triangles)
            state_->presentation_identities.aim_sight({state_->rdram,kRdramSize},
                sight_matrix_,vertices,triangles,player_,weapon_,state_->vi_retraces,draw_serial_);
    }
    static bool calls(NativeGameMemory& ram,unsigned pc,unsigned address) {
        const auto ins=ram.u32(pc);
        return (ins>>26)==3U && ((pc&0xF0000000U)|((ins&0x03ffffffU)<<2))==address;
    }
public:
    static constexpr bool observes(unsigned target) {
        return target==output || target==rg || target==rgb || target==game_code("game.camPushModelMtx") ||
            target==game_code("game.fxDrawLine") ||
            target==game_overlay_token("overlay.target.draw");
    }
    ReticleCapture(State& state,unsigned target,const recomp_context& ctx) {
        if (!state.presentation_identity_enabled) return;
        NativeGameMemory ram({state.rdram,kRdramSize});
        if (target==game_overlay_token("overlay.target.draw")) {
            player_=std::uint32_t(ctx.r4);
            if (!ram.valid(player_,0x5c4)) return;
            const auto game=game_view(ram).u32(game_data_ref("globals.selectedPlayer"));
            const auto ch=ram.u8(player_+game_member("layout.playerControl.characterFlags"))&3U;
            if (ch>=3 || !ram.valid(game,0x538)) return;
            weapon_=ram.u8(game+jfg::game::records::character_array_offset+
                ch*jfg::game::records::character_stride+0x70U);
            draw_serial_=++state.reticle_draw_serial;
            parent_=draw_scope();draw_scope()=this;
        } else if (target==game_code("game.camPushModelMtx")) {
            parent_=draw_scope();
            const auto matrix_pointer=std::uint32_t(ctx.r5);
            if (!parent_ || !ram.valid(matrix_pointer,4)) return;
            const auto list_pointer=std::uint32_t(ctx.r4);
            const auto matrix=ram.u32(matrix_pointer);
            if (!ram.valid(matrix,64) || !ram.valid(list_pointer,4)) return;
            parent_->sight_matrix_=matrix;
            parent_->sight_list_pointer_=list_pointer;
            parent_->sight_list_start_=ram.u32(list_pointer);
            return;
        } else if (target==game_code("game.fxDrawLine")) {
            auto* draw=draw_scope();
            if (!draw) return;
            draw_serial_=draw->draw_serial_;
            bank_=ram.u32(game_data("diagnostic.dialogueMode"));
            if (bank_>1 || !ram.valid(std::uint32_t(ctx.r29),0x14)) return;
            count_=ram.u32(game_data("diagnostic.dialogueState")+4*bank_);
            key_={draw->player_,draw->weapon_,std::uint32_t(ctx.r18),draw->ordinal_++,
                  ram.u32(std::uint32_t(ctx.r29)+16)&255U};
            if (count_>=148) return;
        } else if (target==output) {
            bank_=ram.u32(game_data("diagnostic.dialogueMode"))^1U;
            if (bank_>1) return;
            const auto output_serial=state.reticle_output_serial++;
            queued_.swap(state.reticle_queues[bank_]);
            const auto address=game_view(ram).u32(game_data_ref("globals.currentScreen"));
            if (!ram.valid(address,jfg::rain::screen_pixels*2U)) return;
            frame_=std::make_shared<jfg::reticle::Frame>();
            frame_->tick=state.vi_retraces;frame_->address=address&0x1fffffffU;
            frame_->level=game_view(ram).u32(game_data_ref("globals.currentLevel"));
            if (calls(ram,output+0x3A8,rg) && calls(ram,output+0x498,rgb)) {
                const auto& submitted=state.reticle_queues[bank_^1U];
                if (submitted.empty() && !queued_.empty()) {
                    const auto last_draw=queued_.front().draw_serial;
                    if (std::all_of(queued_.begin(),queued_.end(),[&](const auto& q) {
                            return q.draw_serial==last_draw && q.output_serial+1==output_serial;
                        })) frame_->released_draw=last_draw;
                }
                // On acquisition the line queue has no earlier bank to paint.
                // Use the actual clipped entries submitted with this first GPU sight.
                if (queued_.empty() && !submitted.empty()) {
                    for (const auto& q:submitted) {
                        const auto brush=jfg::reticle::submitted_axis_stroke(q.line);
                        if (q.output_serial!=output_serial || q.draw_serial!=submitted.front().draw_serial || !brush) {
                            frame_->starting_brush.clear();
                            break;
                        }
                        frame_->starting_brush.push_back(*brush);
                    }
                    if (!frame_->starting_brush.empty()) frame_->starting_draw=submitted.front().draw_serial;
                }
                for (auto& q:queued_) {
                    auto& line=q.line;
                    const auto next=std::find_if(submitted.begin(),submitted.end(),[&](const auto& v) {
                        return !(line.key!=v.line.key) && q.output_serial+1==output_serial &&
                               v.output_serial==output_serial;
                    });
                    if (next!=submitted.end() && line.x1-line.x0==next->line.x1-next->line.x0 &&
                        line.y1-line.y0==next->line.y1-next->line.y0) {
                        line.submitted_origin={{next->line.x0,next->line.y0}};
                        line.submitted_draw=next->draw_serial;
                    }
                    frame_->lines.push_back(std::move(line));
                }
            }
            parent_=output_scope();output_scope()=this;
        } else {
            auto* active=output_scope();
            if (!active || !active->frame_ || active->frame_->lines.empty()) return;
            const auto caller=std::uint32_t(ctx.r31);
            const auto sp=std::uint32_t(ctx.r29);
            if (caller<output || caller>=output+0x9B0 || !ram.valid(sp+0xA0,4)) return;
            const auto entry=ram.u32(sp+0xA0);
            const auto& queue=active->queued_;
            const auto it=std::find_if(queue.begin(),queue.end(),[&](const auto& x){return x.entry==entry;});
            if (it==queue.end()) return;
            const unsigned diff=(std::uint32_t(ctx.r4)&0x1fffffffU)-active->frame_->address;
            if ((diff&1U) || diff/2>=jfg::rain::screen_pixels) return;
            const unsigned red=ctx.r5&255U,green=ctx.r6&255U,blue=target==rgb?(ctx.r7&255U):0U;
            if (red>31 || green>31 || blue>31) {active->frame_->lines.clear();return;}
            line_index_=static_cast<unsigned>(it-queue.begin());
            offset_=diff/2;add_=(red<<16)|(green<<8)|blue;
            before_=ram.u16(std::uint32_t(ctx.r4));
            parent_=active;
        }
        state_=&state;target_=target;ctx_=&ctx;
    }
    ~ReticleCapture() {
        if (!state_) return;
        NativeGameMemory ram({state_->rdram,kRdramSize});
        if (target_==game_overlay_token("overlay.target.draw")) {
            draw_scope()=parent_;
            capture_sight(ram);
            return;
        }
        if (target_==game_code("game.fxDrawLine")) {
            const auto entry=std::uint32_t(ctx_->r2);
            if (ram.u32(game_data("diagnostic.dialogueState")+bank_*4)!=count_+1 ||
                !ram.valid(entry,8)) return;
            auto& q=state_->reticle_queues[bank_];
            if (!count_) q.clear();
            const auto packed=ram.u32(entry+4);
            jfg::reticle::Line line{key_,std::int16_t(ram.u16(entry)),int(packed>>20),
                std::int16_t(ram.u16(entry+2)),int((packed>>8)&0xfff)};
            q.push_back({entry,state_->reticle_output_serial,draw_serial_,std::move(line)});
        } else if (target_==output) {
            output_scope()=parent_;
            if (state_->gameplay_trace && !frame_->lines.empty()) {
                unsigned pixels=0;
                for (const auto& line:frame_->lines) pixels+=unsigned(line.pixels.size());
                state_->gameplay_trace.event("reticle-history",{frame_->tick,frame_->address,frame_->lines.size(),pixels});
            }
            jfg::reticle::publish(frame_,state_->rdram+frame_->address);
        } else if (line_index_<parent_->frame_->lines.size()) {
            const auto addr=0x80000000U | (parent_->frame_->address+offset_*2);
            parent_->frame_->lines[line_index_].pixels.push_back({offset_,add_,before_,ram.u16(addr)});
        }
    }
};
} // namespace jfg::boot::native::detail
