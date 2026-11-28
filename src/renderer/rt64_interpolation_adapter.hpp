#pragma once
#include <cstdlib>
#include <optional>
#include "rt64_blur_pairing.hpp"
#include "rt64_present_source.hpp"
#include "rt64_cpu_overlay.hpp"
#include "jfg/renderer/native_blur_mode.hpp"
#include "jfg/renderer/interpolation_bridge.hpp"
#include "hle/rt64_workload.h"
namespace jfg {
inline bool present_scene_at_launch() {
    static const bool enabled = [] {
#ifdef _MSC_VER
        // _dupenv_s like the neighbouring diagnostic switches: std::getenv is
        // C4996 under /WX and broke jfg_rt64_interpolation_tests.
        char* flag = nullptr;
        std::size_t length = 0;
        const bool on = _dupenv_s(&flag, &length, "JFG_DIAGNOSTIC_PRESENT_READY_SCENE") == 0 &&
            flag && flag[0] == '1' && flag[1] == 0;
        std::free(flag);
        return on;
#else
        const auto* flag = std::getenv("JFG_DIAGNOSTIC_PRESENT_READY_SCENE");
        return flag && flag[0] == '1' && flag[1] == 0;
#endif
    }();
    return enabled;
}

// A completed world can be displayed before the next VI asks for it. Only
// reuse a confirmed scanout surface at a continuous scene boundary. A blur
// pair, depth alias or ambiguous color destination must follow the real VI.
inline std::optional<RT64::VI> completed_scene_vi(const RT64::Workload& workload,
        RT64::FramebufferManager& manager, const RT64::VIHistory&,
        const RT64::VI& current) {
    const auto snapshot = presentation_snapshot(&workload);
    if (!snapshot || !snapshot->scene || !snapshot->source_interval ||
        snapshot->defer_to_blur || snapshot->blur_parent_serial || !current.visible() ||
        workload.fbPairCount == 0 || workload.fbPairCount > workload.fbPairs.size()) return {};
    std::optional<RT64::VI> selected;
    for (uint32_t i = 0; i < workload.fbPairCount; ++i) {
        const auto& pair = workload.fbPairs[i];
        if (pair.colorImage.width != 320U || pair.colorImage.fmt != G_IM_FMT_RGBA ||
            pair.colorImage.siz != G_IM_SIZ_16b || pair.drawColorRect.isEmpty() ||
            !early_present_workload_candidate(pair, true, workload.fbPairs.data(), workload.fbPairCount)) continue;
        const auto* fb = manager.find(pair.colorImage.address);
        if (!fb || fb->height != 240U) continue;
        const auto vi = confirmed_scanout(*fb, current, snapshot->tick);
        if (!vi) continue;
        if (selected && selected->fbAddress() != vi->fbAddress()) return {};
        selected = vi;
    }
    if (!selected) return {};
    const auto overlay = scene_overlay_owner(snapshot->tick);
    if (overlay.ambiguous) return {};
    if (overlay.address && overlay.address != selected->fbAddress()) {
        // The real VI selects CPU edits; SkipBuffering selects world geometry.
        const auto* screen = manager.find(overlay.address);
        return screen ? confirmed_scanout(*screen, current, snapshot->tick) : std::nullopt;
    }
    return selected;
}

// A small shadow target does not consume the displayed image. Keep every
// rendering/resource fence, but do not make its production wait for a later
// CPU VI to finish presenting an older interpolated screen sequence.
inline bool independent_shadow_workload(const RT64::Workload& workload) {
    const auto snapshot = presentation_snapshot(&workload);
    if (!snapshot || snapshot->scene || workload.paused || workload.fbPairCount == 0 ||
        workload.fbPairCount > workload.fbPairs.size()) return false;
    for (unsigned f = 0; f < workload.fbPairCount; ++f) {
        const auto& pair = workload.fbPairs[f];
        if (pair.colorImage.width != 64 || pair.colorImage.fmt != G_IM_FMT_I ||
            pair.colorImage.siz != G_IM_SIZ_8b || pair.depthRead || pair.depthWrite ||
            !pair.startFbDiscards.empty()) return false;
        const auto independent = [&](const auto& operations) {
            for (const auto& operation : operations) {
                if (operation.type == RT64::FramebufferOperation::Type::WriteChanges &&
                    operation.writeChanges.address != pair.colorImage.address) return false;
                if (operation.type == RT64::FramebufferOperation::Type::CreateTileCopy &&
                    operation.createTileCopy.address != pair.colorImage.address) return false;
                if (operation.type != RT64::FramebufferOperation::Type::None &&
                    operation.type != RT64::FramebufferOperation::Type::WriteChanges &&
                    operation.type != RT64::FramebufferOperation::Type::CreateTileCopy) return false;
            }
            return true;
        };
        if (!independent(pair.startFbOperations) || !independent(pair.endFbOperations)) return false;
    }
    return true;
}
// After a synchronous native render/readback, this CPU-owned mask has no
// remaining display work. Texture loads use the CPU-postprocessed RDRAM bytes
// when GPU copies are disabled. Never elide unknown or externally consumed work.
inline bool cpu_only_shadow_workload(const RT64::Workload& workload,
        bool render_to_ram, bool copy_with_gpu) {
    if (!render_to_ram || copy_with_gpu || workload.fbPairCount != 1 ||
        !independent_shadow_workload(workload)) return false;
    const auto& pair = workload.fbPairs[0];
    if (pair.colorImage.address > 0x800000U - 4096U ||
        pair.drawColorRect.isEmpty() || pair.drawColorRect.left(true) < 0 ||
        pair.drawColorRect.top(true) < 0 || pair.drawColorRect.right(true) > 64 ||
        pair.drawColorRect.bottom(true) > 64) return false;
    for (const auto* operations : {&pair.startFbOperations, &pair.endFbOperations})
        for (const auto& operation : *operations)
            if (operation.type != RT64::FramebufferOperation::Type::None &&
                operation.type != RT64::FramebufferOperation::Type::WriteChanges)
                return false;
    return true;
}
// Native framebuffer readback and unrelated texture uploads use separate GPU
// workers. The next pair can prepare its TMEM while the preceding readback
// executes if every RAM source is disjoint from the pending color/depth write.
inline bool independent_pair_textures(const RT64::Workload& workload,
        RT64::FramebufferManager& manager) {
    if (workload.fbPairCount != 2U || workload.fbPairs.size() < 2U ||
        workload.drawData.loadOperations.empty()) return false;
    const auto& first = workload.fbPairs[0];
    if (first.drawColorRect.isEmpty()) return false;
    const auto surface = [&](uint32_t address) -> const RT64::Framebuffer* {
        const auto* fb = manager.find(address);
        return fb && fb->addressStart == address && fb->addressEnd > address &&
            fb->addressEnd <= 0x800000U ? fb : nullptr;
    };
    const auto* color = surface(first.colorImage.address);
    const bool writesDepth = (first.depthRead || first.depthWrite) && !first.drawDepthRect.isEmpty();
    const auto* depth = writesDepth ? surface(first.depthImage.address) : nullptr;
    if (!color || (writesDepth && !depth)) return false;
    for (const auto& tile : workload.drawData.callTiles)
        if (tile.tileCopyUsed || tile.reinterpretTile) return false;
    for (const auto& load : workload.drawData.loadOperations) {
        const auto& tile = load.tile;
        const auto& texture = load.texture;
        if (tile.siz > 3U || texture.siz > 3U || !texture.width ||
            tile.lrs < tile.uls) return false;
        const bool block = load.type == RT64::LoadOperation::Type::Block;
        if (!block && (tile.lrt < tile.ult || (load.type != RT64::LoadOperation::Type::Tile &&
            load.type != RT64::LoadOperation::Type::TLUT))) return false;
        const unsigned shift = block ? 0U : 2U;
        const uint64_t left = tile.uls >> shift, top = tile.ult >> shift;
        const uint64_t width = (tile.lrs >> shift) - left;
        const uint64_t stride = (uint64_t(texture.width) << texture.siz) >> 1U;
        const uint64_t start = texture.address + top * stride + ((left << texture.siz) >> 1U);
        const uint64_t words = 1U + (load.type == RT64::LoadOperation::Type::TLUT ?
            width : width >> (4U - tile.siz));
        const uint64_t rows = block ? 0U : (tile.lrt >> 2U) - top;
        // Align outwards for RT64's word-swapped guest RAM and round up
        // TLUT reads to a full word per entry as a conservative bound.
        const uint64_t begin = start & ~uint64_t{7};
        const uint64_t end = (start + rows * stride + words * 8U + 7U) & ~uint64_t{7};
        if (end > 0x800000U) return false;
        const auto overlaps = [&](const RT64::Framebuffer* fb) {
            return fb && begin < fb->addressEnd && end > fb->addressStart;
        };
        if (overlaps(color) || overlaps(depth)) return false;
    }
    return true;
}

// Qualification can replay the same framebuffers with the original ordering.
inline bool native_texture_overlap_enabled() {
    static const bool enabled = [] {
#if defined(_MSC_VER)
        char* value = nullptr;
        size_t size = 0;
        (void)_dupenv_s(&value, &size, "JFG_DIAGNOSTIC_NATIVE_PAIR_MODE");
#else
        const auto* value = std::getenv("JFG_DIAGNOSTIC_NATIVE_PAIR_MODE");
#endif
        const bool allow = !(value && value[0] == '0' && value[1] == 0);
#if defined(_MSC_VER)
        std::free(value);
#endif
        return allow;
    }();
    return enabled;
}

// A native depth clear and the following scene can share a submission when
// neither pass consumes framebuffer data through RAM between draws.
inline bool batch_native_depth_clear(const RT64::Workload& workload, RT64::FramebufferManager& manager) {
    if (!independent_pair_textures(workload,manager)) return false;
    const auto& clear = workload.fbPairs[0];
    const auto& scene = workload.fbPairs[1];
    if (scene.drawColorRect.isEmpty() || !clear.fillRectOnly || !clear.fastPaths.clearDepthOnly || clear.depthRead || clear.depthWrite ||
        clear.colorImage.siz != G_IM_SIZ_16b || clear.colorImage.fmt != G_IM_FMT_RGBA ||
        clear.colorImage.width != scene.colorImage.width || clear.colorImage.address != scene.depthImage.address ||
        scene.colorImage.address == scene.depthImage.address || scene.colorImage.siz != G_IM_SIZ_16b ||
        scene.colorImage.fmt != G_IM_FMT_RGBA || scene.syncRequired || scene.colorImage.formatChanged ||
        scene.depthImage.formatChanged || (!scene.depthRead && !scene.depthWrite) ||
        clear.colorImage.formatChanged || !clear.startFbDiscards.empty() || !scene.startFbDiscards.empty() ||
        !clear.endFbOperations.empty() ||
        !scene.startFbOperations.empty() || !scene.endFbOperations.empty()) return false;
    const auto* depth = manager.find(clear.colorImage.address);
    const auto* color = manager.find(scene.colorImage.address);
    // The preceding VI may carry CPU rain or HUD edits for the other
    // screen buffer. Recording that update first on the same command list
    // has no effect on the two disjoint native render targets.
    for (const auto& op : clear.startFbOperations) {
        if (op.type != RT64::FramebufferOperation::Type::WriteChanges || !depth || !color) return false;
        const auto* edited = manager.find(op.writeChanges.address);
        if (!edited || edited->addressStart != op.writeChanges.address ||
            edited->addressEnd <= edited->addressStart || edited->addressEnd > 0x800000U ||
            edited->lastWriteType != RT64::Framebuffer::Type::Color ||
            edited->lastWriteFmt != G_IM_FMT_RGBA || edited->siz != G_IM_SIZ_16b ||
            !(edited->addressEnd <= depth->addressStart || depth->addressEnd <= edited->addressStart) ||
            !(edited->addressEnd <= color->addressStart || color->addressEnd <= edited->addressStart))
            return false;
    }
    return depth && color && depth->addressStart == clear.colorImage.address &&
        color->addressStart == scene.colorImage.address && depth->readHeight >= depth->height &&
        depth->height > 0 && color->height > 0 &&
        (depth->addressEnd <= color->addressStart || color->addressEnd <= depth->addressStart);
}
inline bool native_depth_batch_enabled() {
    static const bool enabled = [] {
#if defined(_MSC_VER)
        char* value = nullptr;
        size_t size = 0;
        (void)_dupenv_s(&value, &size, "JFG_DIAGNOSTIC_NATIVE_DEPTH_BATCH");
#else
        const char* value = std::getenv("JFG_DIAGNOSTIC_NATIVE_DEPTH_BATCH");
#endif
        const bool use = value && value[0] == '1' && value[1] == 0;
#if defined(_MSC_VER)
        std::free(value);
#endif
        return use;
    }();
    return enabled;
}

// RT64 builds the draw commands synchronously under the workload mutex. Scope
// presentation clipping to that single framebuffer draw and restore its exact
// native call metadata before any other pass or endpoint can inspect it.
class ScopedSpriteClipping {
public:
    ScopedSpriteClipping(RT64::Workload& workload, unsigned pair, float phase)
        : workload_(workload), pair_(pair) {
        if (phase >= 1.0f) return;
        frame_ = presentation_snapshot(&workload);
        if (frame_ && frame_->sprite_clips.empty()) frame_.reset();
        apply(phase);
    }
    ~ScopedSpriteClipping() { apply(1.0f); }
    ScopedSpriteClipping(const ScopedSpriteClipping&) = delete;
    ScopedSpriteClipping& operator=(const ScopedSpriteClipping&) = delete;
private:
    void apply(float phase) {
        if (!frame_) return;
        for (const auto& clip : frame_->sprite_clips) {
            if (clip.pair != pair_) continue;
            auto& projection = workload_.fbPairs[pair_].projections[clip.projection];
            const auto bottom = clip.at(phase);
            projection.scissorRect.lry = bottom;
            for (unsigned i = 0; i < projection.gameCallCount; ++i)
                projection.gameCalls[i].callDesc.scissorRect.lry = bottom;
        }
    }
    RT64::Workload& workload_;
    unsigned pair_;
    std::shared_ptr<const PresentationHistoryFrame> frame_;
};

// This queue slot owns copied history. Never reference an older queue slot.
inline bool apply_presentation_interpolation(RT64::Workload& workload,
        float previous_weight, float current_weight) {
    const auto snapshot = presentation_snapshot(&workload);
    if (!snapshot || snapshot->transforms.size() != workload.drawData.worldTransforms.size())
        return false;
    auto& data = workload.drawData;
    data.lerpWorldTransforms.clear();
    data.prevWorldTransforms.clear();
    data.invTWorldTransforms.clear();
    for (std::size_t i = 0; i < data.worldTransforms.size(); ++i) {
        const hlslpp::float4x4 current = data.worldTransforms[i];
        auto result = current;
        auto previous = current;
        if (snapshot->transforms[i].matched && snapshot->transforms[i].semantic_vertices) {
            const auto matrix=[](const PresentationMatrix& m) {
                return hlslpp::float4x4(m[0],m[1],m[2],m[3],m[4],m[5],m[6],m[7],
                    m[8],m[9],m[10],m[11],m[12],m[13],m[14],m[15]);
            };
            const auto& pose=snapshot->transforms[i];
            const auto world=matrix(pose.current_world);
            const auto old=matrix(pose.previous_camera), camera=matrix(pose.current_camera);
            result=hlslpp::mul(world,old*(1.0f-current_weight)+camera*current_weight);
            previous=hlslpp::mul(world,old*(1.0f-previous_weight)+camera*previous_weight);
        }
        else if (snapshot->transforms[i].matched) {
            const auto& m = snapshot->transforms[i].previous;
            const hlslpp::float4x4 old(m[0],m[1],m[2],m[3],m[4],m[5],m[6],m[7],
                m[8],m[9],m[10],m[11],m[12],m[13],m[14],m[15]);
            const auto& pose=snapshot->transforms[i];
            const float now=pose.matrix_weight(current_weight);
            const float before=pose.matrix_weight(previous_weight);
            result = old*(1.0f-now) + current*now;
            previous = old*(1.0f-before) + current*before;
        }
        data.lerpWorldTransforms.push_back(result);
        data.prevWorldTransforms.push_back(previous);
        data.invTWorldTransforms.push_back(hlslpp::transpose(hlslpp::inverse(result)));
    }
    return true;
}
inline void trace_presentation_workload(RT64::Workload& workload,
        unsigned target, unsigned frame, unsigned count, float alpha) {
    if (!interpolation_trace_enabled()) return;
    const auto snapshot = presentation_snapshot(&workload);
    if (!snapshot) return;
    std::size_t matched = 0, moving = 0;
    for (std::size_t i = 0; i < snapshot->transforms.size(); ++i) {
        if (!snapshot->transforms[i].matched) continue;
        ++matched;
        bool changed = false;
        const auto& current = workload.drawData.worldTransforms[i];
        for (std::size_t r = 0; r < 4; ++r) {
            for (std::size_t c = 0; c < 4; ++c)
                changed = changed || current.m[r][c] != snapshot->transforms[i].previous[r*4+c];
        }
        if (changed) ++moving;
    }
    trace_interpolation("render", snapshot->tick, snapshot->source_interval.rate_hint(),
        target, frame, count, alpha, matched, moving);
}
} // namespace jfg
