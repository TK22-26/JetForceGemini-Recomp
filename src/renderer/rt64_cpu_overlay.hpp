#pragma once
// CPU screen edits belong to the game's VI buffer, which can be older than
// SkipBuffering's scene. Retain only the changed pixels, with bounded lifetime.
#include "hle/rt64_state.h"
#include "rt64_present_source.hpp"
#include "jfg/renderer/reticle_presentation.hpp"
#include <optional>
#include "jfg/renderer/interpolation_bridge.hpp"
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
namespace jfg {
struct CpuOverlayFrame {
    RT64::FramebufferChangePool pool;
    std::uint64_t id = 0, tick = 0, sequence = 0;
    std::uint32_t address = 0, width = 0, height = 0;
    bool valid = false;
    bool from_draw = false;
};
struct CpuOverlayStorage {
    std::mutex mutex;
    std::uint64_t sequence = 0;
    std::array<std::shared_ptr<CpuOverlayFrame>, 3> frames;
    struct Scanout {
        RT64::VIHistory::Present surface{};
        std::uint64_t tick = 0;
    };
    std::array<Scanout, 3> screens{};

};
inline CpuOverlayStorage& cpu_overlay_storage() {
    static CpuOverlayStorage storage; return storage;
}
inline void release_cpu_overlays() {
    auto& storage = cpu_overlay_storage();
    const std::scoped_lock lock(storage.mutex);
    for (auto& frame : storage.frames) frame.reset();
    storage.screens = {};
}
// Changes to VI registers can fill the upstream three-event history with
// repeated observations of one buffer. Keep the last real observation of
// each distinct native screen separately. An inferred present is never proof.
inline void observe_native_scanout(const RT64::VI& vi, std::uint64_t tick) {
    auto& storage = cpu_overlay_storage();
    const std::scoped_lock lock(storage.mutex);
    if (!tick || !vi.visible() || vi.fbSiz() != G_IM_SIZ_16b ||
        vi.fbSize().x != 320U || vi.fbSize().y != 240U ||
        vi.fbAddress() > 0x800000U - 320U * 240U * 2U) {
        storage.screens = {};
        return;
    }
    for (auto& old : storage.screens) {
        if (old.tick && (old.tick > tick || tick - old.tick > 12U ||
            vi.status.word != old.surface.vi.status.word || !vi.compatibleWith(old.surface.vi))) old = {};
    }
    auto* slot = &storage.screens.front();
    for (auto& old : storage.screens) {
        if (old.tick && old.surface.vi.fbAddress() == vi.fbAddress()) { slot = &old; break; }
        if (old.tick < slot->tick) slot = &old;
    }
    *slot = {{vi, vi.fbSize().x}, tick};
}
inline std::optional<RT64::VI> confirmed_scanout(const RT64::Framebuffer& fb,
        const RT64::VI& current, std::uint64_t tick) {
    auto& storage = cpu_overlay_storage();
    const std::scoped_lock lock(storage.mutex);
    for (const auto& screen : storage.screens) {
        if (screen.tick && screen.tick <= tick && tick - screen.tick <= 12U &&
            current.visible() && current.status.word == screen.surface.vi.status.word &&
            early_present_history_match(fb, screen.surface, current)) return screen.surface.vi;
    }
    return {};
}
inline std::shared_ptr<const CpuOverlayFrame> cpu_overlay_for(
        std::uint32_t address, std::uint64_t tick, const reticle::Frame* sight=nullptr) {
    auto& storage = cpu_overlay_storage();
    const std::scoped_lock lock(storage.mutex);
    std::shared_ptr<const CpuOverlayFrame> result;
    for (const auto& frame : storage.frames) {
        if (frame && frame->valid && frame->address == address &&
            frame->tick <= tick && (tick - frame->tick <= 2U ||
                (sight && sight->address==address && frame->tick==sight->tick)) &&
            (!result || frame->tick > result->tick ||
                (frame->tick == result->tick && frame->sequence > result->sequence))) result = frame;
    }
    return result;
}
// The GPU may draw a newer world buffer while the CPU edits the VI's other buffer.
struct SceneOverlayOwner {
    std::uint32_t address = 0;
    bool ambiguous = false;
};
inline SceneOverlayOwner scene_overlay_owner(std::uint64_t tick) {
    auto& storage = cpu_overlay_storage();
    const std::scoped_lock lock(storage.mutex);
    SceneOverlayOwner owner;
    for (const auto& frame : storage.frames) {
        if (!frame || !frame->valid || !frame->from_draw || frame->tick != tick) continue;
        if (owner.address && owner.address != frame->address) return {0, true};
        owner.address = frame->address;
    }
    return owner;
}

// Submission may run on the graphics worker, while VI import runs on
// the frontend. Share the completed submission tick across those threads.
// VI edits can arrive between
// display-list submissions and must survive a skipped Present event.
inline std::atomic<std::uint64_t>& cpu_overlay_capture_tick() {
    static std::atomic<std::uint64_t> tick{0}; return tick;
}
using CpuOverlayBatch = std::array<std::shared_ptr<CpuOverlayFrame>, 3>;

inline void publish_cpu_overlay(RT64::State& state, const std::shared_ptr<CpuOverlayFrame>& frame,
        const char* event) {
    if (!frame) return;
    auto& storage = cpu_overlay_storage();
    {
        const std::scoped_lock lock(storage.mutex);
        frame->sequence = ++storage.sequence;
        frame->valid = true;
    }
    trace_interpolation(event, frame->tick, frame->address, state.lastScreenVI.fbAddress(),
        0U, 0U, 0.0f, frame->width, frame->height);
}

inline void retain_cpu_overlay(RT64::State& state, const RT64::FramebufferChange* source,
        std::uint32_t address, std::uint32_t width, std::uint32_t height,
        std::uint64_t tick, const char* event, CpuOverlayBatch* batch = nullptr, bool from_draw = false) {
    auto& storage = cpu_overlay_storage();
    std::shared_ptr<CpuOverlayFrame> frame;
    {
        const std::scoped_lock lock(storage.mutex);
        std::shared_ptr<CpuOverlayFrame>* oldest = nullptr;
        for (auto& slot : storage.frames) {
            if (!slot) { slot = std::make_shared<CpuOverlayFrame>(); oldest = &slot; break; }
            if (slot.use_count() == 1 && (!oldest || slot->tick < (*oldest)->tick)) oldest = &slot;
        }
        if (!oldest) return; // Never overwrite a mask still used by the GPU.
        frame = *oldest;
        frame->valid = false;
    }
    auto* worker = state.ext.framebufferGraphicsWorker;
    frame->pool.reset();
    auto& dest = frame->pool.use(worker, source->type, source->width, source->height,
        state.ext.shaderLibrary->usesHDR);
    const auto record = [&] {
        RenderTextureBarrier barriers[] = {
            RenderTextureBarrier(source->pixelTexture.get(), RenderTextureLayout::COPY_SOURCE),
            RenderTextureBarrier(source->booleanTexture.get(), RenderTextureLayout::COPY_SOURCE),
            RenderTextureBarrier(dest.pixelTexture.get(), RenderTextureLayout::COPY_DEST),
            RenderTextureBarrier(dest.booleanTexture.get(), RenderTextureLayout::COPY_DEST)
        };
        worker->commandList->barriers(RenderBarrierStage::COPY, barriers, 4U);
        worker->commandList->copyTexture(dest.pixelTexture.get(), source->pixelTexture.get());
        worker->commandList->copyTexture(dest.booleanTexture.get(), source->booleanTexture.get());
    };
    frame->id = dest.id;
    frame->tick = tick;
    frame->from_draw = from_draw;
    frame->address = address;
    frame->width = width;
    frame->height = height;
    if (batch) {
        // The caller already has this worker's command list open. Hold the
        // destination exclusively until the original upload fence signals.
        for (auto& pending : *batch) {
            if (!pending) {
                pending = frame;
                record();
                return;
            }
        }
        return;
    }
    {
        RT64::RenderWorkerExecution execution(worker);
        record();
    }
    publish_cpu_overlay(state, frame, event);
}
inline void record_vi_cpu_overlays(RT64::State& state, const RT64::Present& present, CpuOverlayBatch& batch) {
    if (state.ext.enhancementConfig->presentation.mode !=
            RT64::EnhancementConfiguration::Presentation::Mode::SkipBuffering ||
        diagnostic_present_overlay_baseline()) return;
    // The caller holds the screen change pool lock while recording these copies.
    for (const auto& op : present.fbOperations) {
        if (op.type != RT64::FramebufferOperation::Type::WriteChanges) continue;
        const auto* fb = state.framebufferManager.find(op.writeChanges.address);
        if (!fb || fb->addressStart != state.lastScreenVI.fbAddress() ||
            fb->lastWriteFmt != G_IM_FMT_RGBA || fb->siz != G_IM_SIZ_16b ||
            fb->width != 320U || fb->height != 240U) continue;
        const auto* source=state.ext.presentQueue->screenFbChangePool.get(op.writeChanges.id);
        if (!source || !source->used || source->type != RT64::FramebufferChange::Type::Color) continue;
        retain_cpu_overlay(state,source,fb->addressStart,fb->width,fb->height,
            cpu_overlay_capture_tick().load(std::memory_order_acquire),"cpu-vi-overlay-retained", &batch);
    }
}
// The present consumer alone retires published slots. Its immediate
// successor and its change-pool entry stay alive through this output.
inline const RT64::Present* endpoint_cpu_edit(RT64::PresentQueue& queue,
        const RT64::Present& current, std::uint32_t scene_address, std::uint64_t tick) {
    const std::scoped_lock lock(queue.cursorMutex);
    if (queue.threadCursor == queue.writeCursor || current.debuggerFramebuffer.view) return nullptr;
    const auto& next = queue.presents[queue.threadCursor];
    if (next.paused || next.debuggerFramebuffer.view || next.presentId <= current.presentId ||
        next.fbOperations.size() != 1U || next.screenVI.fbAddress() != scene_address ||
        next.screenVI.status.word != current.screenVI.status.word ||
        !next.screenVI.compatibleWith(current.screenVI)) return nullptr;
    const auto& op = next.fbOperations.front();
    if (op.type != RT64::FramebufferOperation::Type::WriteChanges ||
        op.writeChanges.address != scene_address) return nullptr;
    trace_interpolation("endpoint-queued-edit", tick, 0U, 0U, 0U, 0U, 0.0f,
        current.workloadId, next.workloadId);
    return next.workloadId == current.workloadId ? &next : nullptr;
}

inline void preserve_cpu_overlay(RT64::State& state, std::uint64_t tick, CpuOverlayBatch* batch = nullptr) {
    if (state.ext.enhancementConfig->presentation.mode !=
            RT64::EnhancementConfiguration::Presentation::Mode::SkipBuffering) return;
    for (const auto& op : state.drawFbOperations) {
        if (op.type != RT64::FramebufferOperation::Type::WriteChanges) continue;
        const auto* fb = state.framebufferManager.find(op.writeChanges.address);
        if (!fb || fb->lastWriteFmt != G_IM_FMT_RGBA || fb->siz != G_IM_SIZ_16b ||
            fb->width != 320U || fb->height != 240U) continue;
        bool screen = false;
        for (const auto& entry : state.viHistory.history) {
            if (entry.vi.fbAddress() == fb->addressStart && entry.fbWidth == fb->width &&
                entry.vi.fbSiz() == fb->siz && entry.vi.compatibleWith(state.lastScreenVI)) {
                screen = true; break;
            }
        }
        if (!screen && !confirmed_scanout(*fb, state.lastScreenVI, tick)) continue;
        auto& workload = state.ext.workloadQueue->workloads[state.ext.workloadQueue->writeCursor];
        const auto* source = workload.fbChangePool.get(op.writeChanges.id);
        if (!source || !source->used || source->type != RT64::FramebufferChange::Type::Color) continue;
        retain_cpu_overlay(state,source,fb->addressStart,fb->width,fb->height,tick,"cpu-overlay-retained", batch, true);
    }
}

// Only the explicitly requested RDRAM check captures screen edits. Other
// interpreter calls on this thread retain their original behavior.
struct DrawOverlayCapture {
    inline static thread_local DrawOverlayCapture* active = nullptr;
    DrawOverlayCapture* previous = active;
    CpuOverlayBatch pending{};
    std::uint64_t tick;
    bool joined = false;

    explicit DrawOverlayCapture(std::uint64_t vi) : tick(vi) { active = this; }
    ~DrawOverlayCapture() { active = previous; }
    DrawOverlayCapture(const DrawOverlayCapture&) = delete;
};

inline void record_draw_cpu_overlays(RT64::State& state) {
    if (auto* capture = DrawOverlayCapture::active; capture && state.drawFbDiscards.empty()) {
        preserve_cpu_overlay(state, capture->tick, &capture->pending);
        capture->joined = true;
    }
}

inline void check_rdram_and_preserve_cpu_overlay(RT64::State& state, std::uint64_t tick) {
    DrawOverlayCapture capture(tick);
    state.checkRDRAM();
    if (capture.joined) {
        for (const auto& frame : capture.pending)
            publish_cpu_overlay(state, frame, "cpu-overlay-retained");
    } else {
        preserve_cpu_overlay(state, tick);
    }
}
}
