#pragma once
#include "jfg/renderer/rain_motion.hpp"
#include "jfg/renderer/reticle_presentation.hpp"
#include "jfg/renderer/interpolation_bridge.hpp"
#include "hle/rt64_framebuffer_changes.h"
#include "render/rt64_render_target.h"
#if defined(_WIN32)
#include "jfg_rain_overlay.dxil.h"
#include "jfg_rain_overlay.spirv.h"
#include "jfg_rain_drops.dxil.h"
#include "jfg_rain_drops.spirv.h"
#include "jfg_rain_brushvs.dxil.h"
#include "jfg_rain_brushvs.spirv.h"
#include "jfg_rain_brushps.dxil.h"
#include "jfg_rain_brushps.spirv.h"
#include "shaders/FullScreenVS.hlsl.dxil.h"
#include "shaders/FullScreenVS.hlsl.spirv.h"
#endif
namespace jfg {
class RainOverlayRenderer {
#if defined(_WIN32)
    struct Descriptors : plume::RenderDescriptorSetBase {
        unsigned color, mask, rain, brushes;
        explicit Descriptors(plume::RenderDevice* device=nullptr) {
            builder.begin();
            color=builder.addTexture(1); mask=builder.addTexture(2);
            rain=builder.addStructuredBuffer(3); brushes=builder.addStructuredBuffer(4); builder.end();
            if(device) create(device);
        }
    };
    struct Slot {
        std::unique_ptr<Descriptors> descriptors;
        std::unique_ptr<plume::RenderBuffer> pixels, brush_pixels;
        std::size_t brush_capacity=0;
    };
    rain::RainMotion motion_;
    std::vector<reticle::BrushRect> brush_rects_;
    std::unique_ptr<plume::RenderPipelineLayout> layout_;
    std::unique_ptr<plume::RenderPipeline> edits_, drops_, brush_;
    std::vector<Slot> slots_;
    std::size_t used_=0;
    void prepare(plume::RenderDevice* device,bool dxil,bool hdr) {
        using namespace plume;
        if (edits_) return;
        Descriptors set;
        RenderPipelineLayoutBuilder layout;
        layout.begin();layout.addPushConstant(0,0,16,RenderShaderStageFlag::PIXEL);
        layout.addDescriptorSet(set);layout.end();layout_=layout.create(device);
        const auto fmt=dxil?RenderShaderFormat::DXIL:RenderShaderFormat::SPIRV;
        auto vs=dxil?device->createShader(FullScreenVSBlobDXIL,FullScreenVSBlobDXIL_size,"VSMain",fmt):
            device->createShader(FullScreenVSBlobSPIRV,FullScreenVSBlobSPIRV_size,"VSMain",fmt);
        auto edit=dxil?device->createShader(JfgRainOverlayBlobDXIL,JfgRainOverlayBlobDXIL_size,"OverlayPS",fmt):
            device->createShader(JfgRainOverlayBlobSPIRV,JfgRainOverlayBlobSPIRV_size,"OverlayPS",fmt);
        auto drop=dxil?device->createShader(JfgRainDropsBlobDXIL,JfgRainDropsBlobDXIL_size,"DropPS",fmt):
            device->createShader(JfgRainDropsBlobSPIRV,JfgRainDropsBlobSPIRV_size,"DropPS",fmt);
        RenderGraphicsPipelineDesc desc;
        desc.pipelineLayout=layout_.get();desc.vertexShader=vs.get();desc.pixelShader=edit.get();
        desc.renderTargetCount=1;desc.renderTargetFormat[0]=RT64::RenderTarget::colorBufferFormat(hdr);
        desc.renderTargetBlend[0]=RenderBlendDesc::Copy();
        edits_=device->createGraphicsPipeline(desc);
        desc.pixelShader=drop.get();desc.renderTargetBlend[0]=RenderBlendDesc::AlphaBlend();
        desc.renderTargetBlend[0].srcBlend=RenderBlend::ONE;
        drops_=device->createGraphicsPipeline(desc);
        auto brush_vs=dxil?device->createShader(JfgRainBrushVSBlobDXIL,JfgRainBrushVSBlobDXIL_size,"BrushVS",fmt):
            device->createShader(JfgRainBrushVSBlobSPIRV,JfgRainBrushVSBlobSPIRV_size,"BrushVS",fmt);
        auto brush_ps=dxil?device->createShader(JfgRainBrushPSBlobDXIL,JfgRainBrushPSBlobDXIL_size,"BrushPS",fmt):
            device->createShader(JfgRainBrushPSBlobSPIRV,JfgRainBrushPSBlobSPIRV_size,"BrushPS",fmt);
        desc.vertexShader=brush_vs.get();desc.pixelShader=brush_ps.get();
        desc.renderTargetBlend[0].dstBlend=RenderBlend::ONE;
        desc.renderTargetBlend[0].srcBlendAlpha=RenderBlend::ZERO;
        desc.renderTargetBlend[0].dstBlendAlpha=RenderBlend::ONE;
        brush_=device->createGraphicsPipeline(desc);
    }
#endif
public:
    // The present worker waits its command fence after each submitted image.
    // Separate invocations on the same list keep their upload and descriptors.
    void begin_image() {
#if defined(_WIN32)
        used_=0;
#endif
    }
    bool draw(RT64::RenderWorker* worker,bool dxil,RT64::RenderTarget& target,
              const RT64::FramebufferChange& change,unsigned address,std::uint64_t tick,float alpha,
              rain::PresentedRainInterval& interval,reticle::PresentedInterval& reticle_interval) {
#if defined(_WIN32)
        using namespace plume;
        if (!(alpha>0.0f && alpha<=1.0f)) return false;
        if (target.multisampling.sampleCount>1U || change.width<rain::screen_width ||
            change.height<rain::screen_height || !change.pixelTexture || !change.booleanTexture) {
            if (jfg::interpolation_trace_enabled())
                jfg::trace_interpolation("rain-surface-unavailable", tick, address, change.width,
                    change.height, target.multisampling.sampleCount, alpha,
                    change.pixelTexture ? 1U : 0U, change.booleanTexture ? 1U : 0U);
            return false;
        }
        // Both CPU effects use the same saved framebuffer. The rain setting only
        // controls weather, so the sight can still be presented on its own.
        const rain::RainInterval no_rain{};
        const auto& frames=alpha<1.0f && rain::presentation_rain_enabled() ? interval.resolve(address,tick) : no_rain;
        unsigned moving=0;
        const auto& sight=reticle_interval.resolve(address,tick);
        bool move_reticle=reticle::sample(sight,alpha,brush_rects_);
        auto pixels=motion_.sample(frames,alpha,moving,move_reticle?&sight.current->edits:nullptr);
        if (!pixels && move_reticle) {
            move_reticle=false;
            pixels=motion_.sample(frames,alpha,moving);
        }
        if (!pixels) {
            if (jfg::interpolation_trace_enabled())
                jfg::trace_interpolation("rain-history-unavailable", tick, address,
                    frames.current ? unsigned(frames.current->drops.size()) : 0U,
                    frames.current ? unsigned(frames.current->edits.size()) : 0U,
                    moving, alpha, frames.previous ? frames.previous->tick : 0U,
                    frames.current ? frames.current->tick : 0U);
            return false;
        }
        const auto bytes=pixels->size()*sizeof(rain::OverlayPixel);
        prepare(worker->device,dxil,target.usesHDR);
        if (used_==slots_.size()) {
            Slot slot;
            slot.descriptors=std::make_unique<Descriptors>(worker->device);
            slot.pixels=worker->device->createBuffer(RenderBufferDesc::UploadBuffer(bytes,RenderBufferFlag::STORAGE));
            slots_.push_back(std::move(slot));
        }
        auto& slot=slots_[used_++];
        auto* destination=slot.pixels->map();
        std::memcpy(destination,pixels->data(),bytes);
        slot.pixels->unmap();
        const auto brush_bytes=(std::max)(std::size_t(1),brush_rects_.size())*sizeof(reticle::BrushRect);
        if (brush_bytes>slot.brush_capacity) {
            slot.brush_capacity=brush_bytes;
            slot.brush_pixels=worker->device->createBuffer(RenderBufferDesc::UploadBuffer(brush_bytes,RenderBufferFlag::STORAGE));
        }
        if (move_reticle) {
            auto* upload=slot.brush_pixels->map();
            std::memcpy(upload,brush_rects_.data(),brush_bytes);
            slot.brush_pixels->unmap();
        }
        auto& d=*slot.descriptors;
        d.setBuffer(d.brushes,slot.brush_pixels.get(),slot.brush_capacity,RenderBufferStructuredView(sizeof(reticle::BrushRect)));
        d.setTexture(d.color,change.pixelTexture.get(),RenderTextureLayout::SHADER_READ);
        d.setTexture(d.mask,change.booleanTexture.get(),RenderTextureLayout::SHADER_READ);
        d.setBuffer(d.rain,slot.pixels.get(),bytes,RenderBufferStructuredView(sizeof(rain::OverlayPixel)));
        auto* cmd=worker->commandList.get();
        target.setupColorFramebuffer(worker);
        RenderTextureBarrier barriers[]={
            RenderTextureBarrier(target.texture.get(),RenderTextureLayout::COLOR_WRITE),
            RenderTextureBarrier(change.pixelTexture.get(),RenderTextureLayout::SHADER_READ),
            RenderTextureBarrier(change.booleanTexture.get(),RenderTextureLayout::SHADER_READ)};
        cmd->barriers(RenderBarrierStage::GRAPHICS,barriers,3);
        cmd->setFramebuffer(target.textureFramebuffer.get());
        const float sx=target.resolutionScale.x,sy=target.resolutionScale.y;
        const float scale=(std::min)(sx,sy);
        const float width=rain::screen_width*scale,height=rain::screen_height*scale;
        const float left=(rain::screen_width*target.resolutionScale.x-width)*0.5f;
        const float top=(rain::screen_height*target.resolutionScale.y-height)*0.5f;
        cmd->setViewports(RenderViewport(left,top,width,height));
        cmd->setScissors(RenderRect(long(std::floor(left)),long(std::floor(top)),long(std::ceil(left+width)),long(std::ceil(top+height))));
        cmd->setVertexBuffers(0,nullptr,0,nullptr);
        cmd->setGraphicsPipelineLayout(layout_.get());
        cmd->setGraphicsDescriptorSet(d.get(),0);
        const unsigned constants[4]={rain::screen_width,rain::screen_height,0,0};
        cmd->setPipeline(edits_.get());cmd->setGraphicsPushConstants(0,constants);
        cmd->drawInstanced(3,1,0,0);
        if (moving) {cmd->setPipeline(drops_.get());cmd->drawInstanced(3,1,0,0);}
        if (move_reticle) {
            cmd->setPipeline(brush_.get());cmd->drawInstanced(6,unsigned(brush_rects_.size()),0,0);
            jfg::trace_interpolation("reticle-intermediate",tick,address,unsigned(sight.current->lines.size()),
                unsigned(brush_rects_.size()),unsigned(sight.current->edits.size()),alpha,sight.previous->tick,sight.current->tick);
        }
        target.markForResolve();
        if (moving) jfg::trace_interpolation("rain-intermediate",tick,address,unsigned(frames.current->drops.size()),moving,
            unsigned(frames.current->edits.size()),alpha,frames.previous->tick,frames.current->tick);
        return true;
#else
        (void)worker;(void)dxil;(void)target;(void)change;(void)address;(void)tick;(void)alpha;(void)interval;(void)reticle_interval;return false;
#endif
    }
};
inline RainOverlayRenderer& rain_overlay_renderer() {
    thread_local RainOverlayRenderer renderer;
    return renderer;
}
} // namespace jfg
