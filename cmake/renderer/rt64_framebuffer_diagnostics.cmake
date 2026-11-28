# Targeted framebuffer ownership evidence, active only with interpolation tracing.
function(jfg_flash_trace_replace before after)
 string(FIND "${contents}" "${before}" site)
 if(site EQUAL -1)
  message(FATAL_ERROR "Missing RT64 framebuffer diagnostic site")
 endif()
 string(REPLACE "${before}" "${after}" contents "${contents}")
 set(contents "${contents}" PARENT_SCOPE)
endfunction()

set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/rt64_workload_queue.cpp")
file(READ "${generated}" contents)
jfg_flash_trace_replace(
[=[                bool validTargets = getTargetsFromPair(f);
                fbManager.recordOperations]=]
[=[                bool validTargets = getTargetsFromPair(f);
                if (jfg::interpolation_trace_enabled()) {
                    const auto snapshot = jfg::presentation_snapshot(&workload);
                    const auto tick = snapshot ? snapshot->tick : 0U;
                    const unsigned flags = unsigned(fbPair.fastPaths.clearDepthOnly) |
                        (unsigned(fbPair.depthRead) << 1U) | (unsigned(fbPair.depthWrite) << 2U) |
                        (unsigned(validTargets) << 3U);
                    jfg::trace_interpolation("fbpair-record", tick,
                        fbPair.colorImage.address, fbPair.depthImage.address, f,
                        workload.fbPairCount, curFrameWeight, flags, workload.workloadId);
                    if (validTargets && colorTarget)
                        jfg::trace_interpolation("fbpair-bind", tick,
                            colorFb ? colorFb->addressStart : 0U, colorTarget->addressForName,
                            colorFb ? unsigned(colorFb->lastWriteType) : 0U,
                            depthFb ? unsigned(depthFb->lastWriteType) : 0U, curFrameWeight,
                            reinterpret_cast<std::uintptr_t>(colorTarget->texture.get()),
                            reinterpret_cast<std::uintptr_t>(overrideTarget));
                }
                fbManager.recordOperations]=])
file(WRITE "${generated}" "${contents}")

set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/rt64_present_queue.cpp")
file(READ "${generated}" contents)
jfg_flash_trace_replace(
[=[                commandList->begin();
                bool jfgPresentOverlayApplied = false;]=]
[=[                commandList->begin();
                if (colorTarget)
                    jfg::trace_interpolation("present-output-target", jfgOutputSample.tick,
                        present.screenVI.fbAddress(), colorTarget->addressForName,
                        unsigned(i), unsigned(framesToPresent), jfgOutputSample.alpha,
                        reinterpret_cast<std::uintptr_t>(colorTarget->texture.get()),
                        reinterpret_cast<std::uintptr_t>(colorTarget));
                bool jfgPresentOverlayApplied = false;]=])
file(WRITE "${generated}" "${contents}")

set(source "${jfg_rt64_root}/src/render/rt64_render_target.cpp")
# Checkout line endings are not a change to the pinned source content.
file(READ "${source}" contents)
string(REPLACE "\r\n" "\n" contents "${contents}")
string(SHA256 digest "${contents}")
if(NOT digest STREQUAL "0dee0d19a4be22c4fa34b7ef793e3d4f75a07ab0d31252f9a23a2a0355edb41d")
 message(FATAL_ERROR "Pinned RT64 framebuffer copy input differs")
endif()
jfg_flash_trace_replace(
[=[        assert(format != src->format);

        // Select shader based on the formats.
        RenderTextureLayout requiredTextureLayout]=]
[=[        assert(format != src->format);

        jfg::trace_interpolation("framebuffer-type-copy", 0U,
            src->addressForName, addressForName, unsigned(src->type), unsigned(type), 0.0f,
            reinterpret_cast<std::uintptr_t>(src->texture.get()),
            reinterpret_cast<std::uintptr_t>(texture.get()));
        // Select shader based on the formats.
        RenderTextureLayout requiredTextureLayout]=])
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/rt64_render_target.cpp")
file(WRITE "${generated}" "#include \"jfg/renderer/interpolation_bridge.hpp\"\n${contents}")
jfg_interpolation_replace_source("rt64_render_target.cpp" "${generated}")

# Report the shape and latency of native texture uploads when queue tracing is enabled.
set(source "${jfg_rt64_root}/src/render/rt64_texture_cache.cpp")
file(READ "${source}" contents)
string(REPLACE "\r\n" "\n" contents "${contents}")
string(SHA256 digest "${contents}")
if(NOT digest STREQUAL "723d43fe5ba112452264f15ce075fdd4b7e525bd01f5d483c73f78e7d1f4e9fc")
    message(FATAL_ERROR "Pinned RT64 texture cache input differs from upload diagnostics")
endif()
jfg_flash_trace_replace([=[        TextureUpload newUpload;]=] [=[        if (jfg::interpolation_trace_enabled()) {
            const auto vi = jfg::frame_diagnostic_state().vi.load(std::memory_order_relaxed);
            jfg::trace_interpolation("texture-new", vi, width, height, loadTile.fmt, loadTile.siz,
                decodeTMEM ? 1.0f : 0.0f, hash, creationFrame);
        }
        TextureUpload newUpload;]=])
jfg_flash_trace_replace([=[                const size_t queueSize = queueCopy.size();]=] [=[                const bool jfgTrace = jfg::interpolation_trace_enabled();
                const auto jfgStart = jfgTrace ? jfg::frame_clock_us() : 0;
                const size_t queueSize = queueCopy.size();]=])
jfg_flash_trace_replace([=[                directWorker->wait();]=] [=[                const auto jfgWait = jfgTrace ? jfg::frame_clock_us() : 0;
                directWorker->wait();
                if (jfgTrace) {
                    const auto vi = jfg::frame_diagnostic_state().vi.load(std::memory_order_relaxed);
                    jfg::trace_interpolation("texture-batch", vi, uint32_t(queueSize),
                        uint32_t(resolvedPathQueueCopy.size()), uint32_t(streamResultQueueCopy.size()), 0U,
                        0.0f, jfgWait - jfgStart, jfg::frame_clock_us() - jfgWait);
                }]=])
# A short animation can revisit a texture after RT64's minimum eviction age.
# Keep a bounded set of the ordinary immutable TMEM entries for those cycles.
jfg_flash_trace_replace([=[        auto it = accessList.rbegin();
        while (it != accessList.rend()) {]=] [=[        uint64_t extraTextureBytes = 0;
        auto it = accessList.rbegin();
        while (it != accessList.rend()) {]=])
jfg_flash_trace_replace([=[            if (age >= maxAge) {
                const uint32_t textureIndex = it->first;]=] [=[            if (age >= maxAge) {
                const uint32_t textureIndex = it->first;
                const Texture *const texture = textures[textureIndex];
                if (age < MinimumMaxAge * 4 && texture && texture->decodeTMEM &&
                    textureReplacements[textureIndex] == nullptr &&
                    texture->width > 0 && texture->height > 0 &&
                    texture->width <= 256 && texture->height <= 256) {
                    // Charge the raw TMEM and decoded RGBA objects separately
                    // in 64 KiB units. Only otherwise-evictable entries count.
                    constexpr uint64_t allocationUnit = 64U * 1024U;
                    constexpr uint64_t retentionBudget = 8U * 1024U * 1024U;
                    const uint64_t rgba = uint64_t(texture->width) * texture->height * 4U;
                    const uint64_t bytes = allocationUnit +
                        ((rgba + allocationUnit - 1U) / allocationUnit) * allocationUnit;
                    if (extraTextureBytes + bytes <= retentionBudget) {
                        extraTextureBytes += bytes;
                        ++it;
                        continue;
                    }
                }]=])
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/rt64_texture_cache.cpp")
file(WRITE "${generated}" "#include \"jfg/renderer/frame_diagnostics_state.hpp\"\n#include \"jfg/renderer/interpolation_bridge.hpp\"\n${contents}")
jfg_interpolation_replace_source("rt64_texture_cache.cpp" "${generated}")
