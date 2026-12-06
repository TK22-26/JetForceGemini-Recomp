# Applied only to already hash-checked RT64 build-tree copies.
function(jfg_video_replace needle replacement)
    string(FIND "${contents}" "${needle}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Missing pinned RT64 video-settings patch site: ${needle}")
    endif()
    string(REPLACE "${needle}" "${replacement}" contents "${contents}")
    set(contents "${contents}" PARENT_SCOPE)
endfunction()


# Queue producers must release the cursor mutex while blocked. The pinned
# implementation repeatedly acquired it in a busy loop, competing with the
# consumer that needs the same lock to release the occupied slot.
function(jfg_video_patch_cursor queue suffix ring running)
    set(old "    void ${queue}::advanceToNext${suffix}() {
        int nextWriteCursor = (writeCursor + 1) % ${ring}.size();

        // Stall the thread until the barrier is lifted if we're trying to write on a")
    # Match the complete pinned function, including its explanatory sentence.
    if(suffix STREQUAL "Workload")
        string(APPEND old " workload being used by the GPU.")
    else()
        string(APPEND old " present being used by the GPU.")
    endif()
    string(APPEND old "
        bool waitForBarrier;
        do {
            const std::scoped_lock lock(cursorMutex);
            waitForBarrier = (nextWriteCursor == barrierCursor);
        } while (waitForBarrier);

        // Modify the cursor and notify anything waiting on the queue.
        {
            const std::scoped_lock lock(cursorMutex);
            writeCursor = nextWriteCursor;
        }

        cursorCondition.notify_all();
    }")
    set(replacement "    void ${queue}::advanceToNext${suffix}() {
        std::unique_lock<std::mutex> lock(cursorMutex);
        const int nextWriteCursor = (writeCursor + 1) % ${ring}.size();
        cursorCondition.wait(lock, [&]() {
            return nextWriteCursor != barrierCursor || !${running};
        });
        if (!${running}) return;
        writeCursor = nextWriteCursor;
        lock.unlock();
        cursorCondition.notify_all();
    }")
    jfg_video_replace("${old}" "${replacement}")
    jfg_video_replace("    void ${queue}::threadAdvanceBarrier() {
        std::scoped_lock<std::mutex> cursorLock(cursorMutex);
        barrierCursor = (barrierCursor + 1) % ${ring}.size();
    }" "    void ${queue}::threadAdvanceBarrier() {
        {
            std::scoped_lock<std::mutex> cursorLock(cursorMutex);
            barrierCursor = (barrierCursor + 1) % ${ring}.size();
        }
        cursorCondition.notify_all();
    }")
    set(contents "${contents}" PARENT_SCOPE)
endfunction()

function(jfg_video_patch_workload)
    jfg_video_patch_cursor(WorkloadQueue Workload workloads threadsRunning)
    jfg_video_replace([=[                curFrameCounters.count = displayFrames;]=] [=[                curFrameCounters.count = displayFrames;
                if (!jfgOffscreen) jfg::record_presentation_sequence(&curFrameCounters,
                    jfgSnapshot ? jfgSnapshot->tick : 0U);]=])

    jfg_video_replace([=[                ext.presentQueue->waitForPresentId(workload.presentId);]=] [=[                const auto jfgWaitStart = std::chrono::steady_clock::now();
                const bool jfgIndependentShadow = jfg::independent_shadow_workload(workload);
                if (!jfgIndependentShadow) ext.presentQueue->waitForPresentId(workload.presentId);
                if (jfgIndependentShadow) jfg::trace_interpolation("shadow-independent",
                    jfg::presentation_snapshot(&workload)->tick, workload.presentId,
                    workload.workloadId, workload.fbPairCount, 0U, 0.0f, 0U, 0U);
                if (jfg::interpolation_trace_enabled()) {
                    const auto snapshot = jfg::presentation_snapshot(&workload);
                    jfg::trace_interpolation("workload-wait", snapshot ? snapshot->tick : 0U,
                        workload.presentId, workload.workloadId, 0U, 0U, 0.0f,
                        std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now()-jfgWaitStart).count(),
                        snapshot && !snapshot->scene ? 1U : 0U);
                }]=])
    jfg_video_replace([=[                    // Add total time the frame took to render.]=] [=[                    if (jfgSnapshot && !jfgOffscreen) {
                        const unsigned outputIndex = !overrideTarget ? UINT32_MAX : overrideModifier - 1U;
                        jfg::record_presentation_output(&curFrameCounters, outputIndex,
                            {jfgSnapshot->tick, workload.viOriginalRate, frame, displayFrames, curFrameWeight}, jfgSnapshot->reticle);
                    }
                    // Add total time the frame took to render.]=])

    jfg_video_replace([=[                            skipWorkloadNow = ((frame + 1) < displayFrames) && (writeCursor != threadCursor);]=] [=[                            for (uint32_t next = threadCursor; frame + 1U < displayFrames &&
                                    next != writeCursor; next = (next + 1U) % uint32_t(workloads.size())) {
                                const auto queued = jfg::presentation_snapshot(&workloads[next]);
                                if (queued && !queued->scene) continue;
                                const bool continuous = !jfgUnlimited && !jfgOffscreen && jfgSnapshot &&
                                    jfgSnapshot->source_interval && queued && !queued->defer_to_blur &&
                                    queued->source_interval && queued->source_interval.rate == jfgInterval.rate &&
                                    queued->tick > jfgSnapshot->tick &&
                                    queued->tick - jfgSnapshot->tick == queued->source_interval.ticks;
                                // The frame just rendered is already in renderTimeTotalMicro.
                                skipWorkloadNow = !continuous || !jfg::remaining_poses_fit(jfgInterval,
                                    workloadTimer.elapsedMicroseconds(), renderTimeTotalMicro,
                                    framesRendered + 1U, displayFrames - frame - 1U);
                                break;
                            }]=])
    jfg_video_replace([=[            // Limit the target rate to the rate detected by the swap chain.
            if ((ext.sharedResources->swapChainRate > 0) && (workloadConfig.targetRate > ext.sharedResources->swapChainRate)) {
                workloadConfig.targetRate = ext.sharedResources->swapChainRate;
            }]=] [=[            workloadConfig.targetRate = jfg::presentation_target(workloadConfig.targetRate,
                ext.sharedResources->swapChainRate);]=])
    jfg_video_replace([=[                // Estimate amount of frames to render based on how many display frames it'd take to reach the next logical frame.]=] [=[                const bool jfgUnlimited = jfg::presentation_unlimited() && generateInterpolatedFrames && !jfgOffscreen;
                float jfgPreviousAlpha = 0.0f;
                // Estimate amount of frames to render based on how many display frames it'd take to reach the next logical frame.]=])
    jfg_video_replace([=[                if (generateInterpolatedFrames) {
                    logicalTicks += workloadConfig.targetRate;]=] [=[                if (jfgUnlimited) {
                    displayFrames = jfg::kUnlimitedPresentation;
                    frameReduction = false;
                }
                else if (generateInterpolatedFrames) {
                    logicalTicks += workloadConfig.targetRate;]=])
    jfg_video_replace([=[                uint32_t requiredFrames = (usingMSAA && generateInterpolatedFrames) ? displayFrames : (displayFrames - 1);]=] [=[                uint32_t requiredFrames = jfgUnlimited ? jfg::kPresentationRingSize :
                    ((usingMSAA && generateInterpolatedFrames) ? displayFrames : (displayFrames - 1));]=])
    jfg_video_replace([=[                bool skippedFrames = false;]=] [=[                // Unlimited has no predetermined frame count. Always mark the stream
                // complete on leaving its source-frame time window, waking the consumer.
                bool skippedFrames = jfgUnlimited;]=])
    jfg_video_replace([=[                for (uint32_t frame = 0; (frame < displayFrames) && !skipWorkloadNow; frame++) {
                    // Evaluate]=] [=[                for (uint32_t frame = 0; (frame < displayFrames) && !skipWorkloadNow; frame++) {
                    if (jfgUnlimited && frame > 0 &&
                        (!threadsRunning || workloadTimer.elapsedMicroseconds() >= originalTimeMicro)) break;
                    // Evaluate]=])
    jfg_video_replace([=[                    if ((frame > 0) && (originalTimeMicro > 0)) {]=] [=[                    if (!jfgUnlimited && (frame > 0) && (originalTimeMicro > 0)) {]=])
    jfg_video_replace([=[                        prevFrameWeight = std::clamp((workloadConfig.targetRate + displayTicks - logicalTicks) / float(workloadConfig.targetRate), 0.0f, 1.0f);
                        displayTicks += workload.viOriginalRate;
                        curFrameWeight = std::clamp((workloadConfig.targetRate + displayTicks - logicalTicks) / float(workloadConfig.targetRate), 0.0f, 1.0f);]=] [=[                        if (!jfgUnlimited) {
                            prevFrameWeight = std::clamp((workloadConfig.targetRate + displayTicks - logicalTicks) / float(workloadConfig.targetRate), 0.0f, 1.0f);
                            displayTicks += workload.viOriginalRate;
                            curFrameWeight = std::clamp((workloadConfig.targetRate + displayTicks - logicalTicks) / float(workloadConfig.targetRate), 0.0f, 1.0f);
                        }]=])
    jfg_video_replace([=[                            overrideTarget = interpolatedTargets[targetIndex].get();
                            overrideModifier = (targetIndex + 1);

                            if (useDifferentCounters && (prevFrameCounters.available > 0) && (targetIndex < prevFrameCounters.available)) {]=] [=[                            const uint32_t storageIndex = jfgUnlimited ? (targetIndex % jfg::kPresentationRingSize) : (targetIndex * 2U + jfgTargetBank);
                            overrideTarget = interpolatedTargets[storageIndex].get();
                            overrideModifier = (storageIndex + 1);

                            if (jfgUnlimited) {
                                std::unique_lock<std::mutex> lock(ext.sharedResources->interpolatedMutex);
                                // The unlimited producer owns only this scene's
                                // time window. A consumer can be waiting for the
                                // next workload, so a slot wait must expire even
                                // when no presentation notification can arrive.
                                const auto remainingMicro = std::max<int64_t>(0,
                                    originalTimeMicro - workloadTimer.elapsedMicroseconds());
                                ext.sharedResources->interpolatedCondition.wait_for(lock,
                                    std::chrono::microseconds(remainingMicro), [&]() {
                                    const bool previousDone = !useDifferentCounters || prevFrameCounters.presented >= prevFrameCounters.available;
                                    const bool slotFree = targetIndex < jfg::kPresentationRingSize ||
                                        curFrameCounters.presented > (targetIndex - jfg::kPresentationRingSize);
                                    return !threadsRunning || (previousDone && slotFree);
                                });
                                if (!threadsRunning || curFrameCounters.presented >= curFrameCounters.count ||
                                    workloadTimer.elapsedMicroseconds() >= originalTimeMicro) break;
                            }
                            else if (useDifferentCounters && (prevFrameCounters.available > 0) && (targetIndex < prevFrameCounters.available)) {]=])
    jfg_video_replace([=[                    const bool uploadExtras = (frame == 0) && workloadConfig.raytracingEnabled;]=] [=[                    if (jfgUnlimited) {
                        prevFrameWeight = jfgPreviousAlpha;
                        curFrameWeight = std::clamp(float(workloadTimer.elapsedMicroseconds()) / float(originalTimeMicro), 0.0f, 1.0f);
                        deltaTimeMs = (curFrameWeight - prevFrameWeight) / float(workload.viOriginalRate);
                        jfgPreviousAlpha = curFrameWeight;
                    }
                    const bool uploadExtras = (frame == 0) && workloadConfig.raytracingEnabled;]=])
    jfg_video_replace([=[                        if (skipWorkloadNow) {
                            displayTicks += workload.viOriginalRate * (displayFrames - (frame + 1));]=] [=[                        if (skipWorkloadNow && !jfgUnlimited) {
                            displayTicks += workload.viOriginalRate * (displayFrames - (frame + 1));]=])
    jfg_video_replace([=[                if ((requiredFrames > 0) && (interpolatedTargets.size() < requiredFrames)) {
                    uint32_t previousSize = uint32_t(interpolatedTargets.size());
                    interpolatedTargets.resize(requiredFrames);
                    for (uint32_t i = previousSize; i < requiredFrames; i++) {
                        interpolatedTargets[i] = std::make_unique<RenderTarget>(interpolationTargetKey.address, Framebuffer::Type::Color, RenderMultisampling(), usesHDR);
                    }
                }]=] [=[                // Finite sequences have separate alternating banks. A new
                // sequence must not wait for, or overwrite, the previous one.
                const uint32_t jfgTargetBank = ext.sharedResources->interpolatedFramesIndex;
                const uint32_t storageFrames = jfgUnlimited ? requiredFrames : requiredFrames * 2U;
                {
                    // The consumer reads this vector under the same mutex.
                    // Growing it during a cadence change must not race a lookup.
                    std::scoped_lock<std::mutex> targetsLock(ext.sharedResources->interpolatedMutex);
                    if (interpolatedTargets.size() < storageFrames)
                        interpolatedTargets.resize(storageFrames);
                    for (uint32_t i = 0; i < requiredFrames; ++i) {
                        const uint32_t slot = jfgUnlimited ? i : i * 2U + jfgTargetBank;
                        if (!interpolatedTargets[slot])
                            interpolatedTargets[slot] = std::make_unique<RenderTarget>(interpolationTargetKey.address, Framebuffer::Type::Color, RenderMultisampling(), usesHDR);
                    }
                }]=])
    jfg_video_replace([=[                            else if (useDifferentCounters && (prevFrameCounters.available > 0) && (targetIndex < prevFrameCounters.available)) {
                                // Wait until the target has finished presenting if the alternate frame counter (used by the present queue) is making use of this target.
                                std::unique_lock<std::mutex> interpolatedLock(ext.sharedResources->interpolatedMutex);
                                ext.sharedResources->interpolatedCondition.wait(interpolatedLock, [&]() {
                                    frameReduction = frameReduction || (prevFrameCounters.presented <= targetIndex);
                                    return prevFrameCounters.presented > targetIndex;
                                });
                            }]=] [=[                            // Capped frames use the other bank, so they do not
                            // need the old cross-sequence target-reuse wait.]=])
    set(contents "${contents}" PARENT_SCOPE)
endfunction()

function(jfg_video_patch_present)
    jfg_video_patch_cursor(PresentQueue Present presents presentThreadRunning)
    jfg_video_replace([=[frameCountersNextPresented = frameCounters.presented + 1;]=]
        [=[frameCountersNextPresented = frameCounters.presented + jfgExpired + 1U;]=])
    jfg_video_replace([=[        for (int32_t i = 0; i < framesToPresent; i++) {]=] [=[        for (int32_t i = 0; i < framesToPresent; i++) {
            unsigned jfgExpired = 0U;
            // Keep the first output and the exact endpoint. At a load or a
            // catch-up burst the guest can select a newer visible field while
            // some intermediate poses of this older request are still queued.
            if (i > 0 && i + 1 < framesToPresent && jfgSequenceInterval && !present.paused &&
                !present.debuggerFramebuffer.view && !jfgRepeatCompleted &&
                !jfg::presentation_unlimited_requested() &&
                !jfg::presentation_capture_pending().load(std::memory_order_acquire)) {
                int32_t lastAvailable;
                {
                    const std::scoped_lock lock(ext.sharedResources->interpolatedMutex);
                    lastAvailable = int32_t(frameCounters.available) - int32_t(usingMSAA);
                }
                const auto remaining = std::max(0, std::min(framesToPresent - 1, lastAvailable) - i);
                const auto missed = jfg::device_field_queue().expired_intermediates(
                    present.presentId, jfg::frame_clock_us(), targetRate, unsigned(remaining));
                if (missed) {
                    jfg::trace_interpolation("device-field-expired", jfgSequenceTick, viOriginalRate,
                        targetRate, unsigned(i), unsigned(framesToPresent), 0.0f, present.presentId, missed);
                    jfgExpired = missed;
                    i += int32_t(missed);
                }
            }
            const auto nextTick = !present.paused && !jfgRepeatCompleted && framesToPresent > 1 &&
                !jfg::presentation_capture_pending().load(std::memory_order_acquire)
                ? jfg::presentation_next_scene_due(jfgSequenceTick, unsigned(i), targetRate, jfgSequenceInterval) : 0U;
            if (nextTick) {
                // A queued newer scene owns this part of the timeline. Holding
                // the old estimate blocks its shadow passes and feeds a slow
                // interval back into the following interpolation window.
                {
                    std::scoped_lock<std::mutex> lock(ext.sharedResources->interpolatedMutex);
                    frameCounters.presented = frameCounters.count;
                }
                ext.sharedResources->interpolatedCondition.notify_all();
                jfg::trace_interpolation("sequence-superseded", jfgSequenceTick,
                    viOriginalRate, targetRate, unsigned(i), unsigned(framesToPresent),
                    0.0f, nextTick, present.presentId);
                break;
            }]=])

    # A backlog can contain two VIs naming a single interpolation sequence.
    # waitForWorkloadId publishes that sequence before this decision. An
    # empty superseded request can release its queue slot without marking the
    # bank consumed. A request carrying CPU framebuffer edits still draws.
    jfg_video_replace([=[                skipPresent = skipPresent || ext.swapChain->isEmpty();]=]
        [=[                const bool emptySwapChain = ext.swapChain->isEmpty();]=])
    jfg_video_replace([=[                if (skipPresent) {
                    skipInterpolation();]=] [=[                auto action = jfg::QueuedPresentation::display;
                if (skipPresent || emptySwapChain) {
                    const auto& counters = ext.sharedResources->interpolatedFrames[ext.sharedResources->interpolatedFramesIndex];
                    bool sameRequest = false;
                    if (skipPresent && !emptySwapChain) {
                        const std::scoped_lock lock(cursorMutex);
                        const auto& next = presents[threadCursor];
                        sameRequest = next.workloadId == present.workloadId && !(next.screenVI != present.screenVI);
                    }
                    action = jfg::queued_presentation(emptySwapChain, present.paused, counters.count,
                        !present.fbOperations.empty(), sameRequest);
                }
                if (action != jfg::QueuedPresentation::display) {
                    jfg::trace_interpolation(action == jfg::QueuedPresentation::skip_request ?
                        "vi-request-superseded" : "cpu-present-skipped", present.presentId,
                        present.screenVI.fbAddress(), present.fbOperations.size(), 0U, 0U, 0.0f,
                        present.workloadId, 0U);
                    if (action == jfg::QueuedPresentation::skip_sequence) skipInterpolation();]=])

    jfg_video_replace([=[#include "rt64_present_queue.h"]=] [=[#include "rt64_present_queue.h"
#include "rt64_cpu_overlay.hpp"
#include "rt64_rain_overlay.hpp"]=])
    jfg_video_replace([=[        RenderTarget *colorTarget = nullptr;]=] [=[        RenderTarget *colorTarget = nullptr;
        std::shared_ptr<const jfg::CpuOverlayFrame> jfgCpuOverlay;
        jfg::rain::PresentedRainInterval jfgRainInterval;
        jfg::reticle::PresentedInterval jfgReticleInterval;
        uint32_t jfgSceneAddress = 0;
        struct AppliedEdit { uint64_t request = 0, scene = 0; };
        static thread_local AppliedEdit jfgAppliedEdit;
        const auto jfgPriorEdit = jfgAppliedEdit;
        jfgAppliedEdit = {};]=])

    jfg_video_replace([=[                commandList->begin();
                commandList->barriers(RenderBarrierStage::GRAPHICS, RenderTextureBarrier(swapChainTexture, RenderTextureLayout::COLOR_WRITE));]=] [=[                commandList->begin();
                bool jfgPresentOverlayApplied = false;
                auto& jfgRain = jfg::rain_overlay_renderer();
                jfgRain.begin_image();
                const auto jfgApplyChanges = [&](const FramebufferChange& changes, uint32_t address, bool queuedEndpoint = false) {
                    // The next VI has already rasterized the submitted sight at this endpoint.
                    // Re-interpolating its mask selects the older history on that framebuffer.
                    if (!queuedEndpoint && (frameCounters.count>1U || jfgOutput.reticle.strokes) && !jfgRepeatCompleted && !present.paused && !present.debuggerFramebuffer.view &&
                        jfgRain.draw(ext.presentGraphicsWorker, ext.createdGraphicsAPI == UserConfiguration::GraphicsAPI::D3D12,
                            *colorTarget, &changes, address, jfgOutputSample.tick, jfgOutputSample.alpha, jfgRainInterval, jfgReticleInterval, jfgOutput.reticle)) return;
                    colorTarget->copyFromChanges(ext.presentGraphicsWorker, changes, 320U, 240U, 0U, ext.shaderLibrary);
                };
                const bool jfgScreenEdits = presentationMode == EnhancementConfiguration::Presentation::Mode::SkipBuffering &&
                    !jfg::diagnostic_present_overlay_baseline() && colorTarget && !colorTarget->isEmpty() &&
                    present.screenVI.fbSiz() == G_IM_SIZ_16b &&
                    present.screenVI.fbSize().x == 320U && present.screenVI.fbSize().y == 240U;
                const auto applyScreenChanges = [&](const Present& request) {
                    bool applied = false;
                    const std::scoped_lock changesLock(screenFbChangePoolMutex);
                    for (const auto& operation : request.fbOperations) {
                        if (operation.type != FramebufferOperation::Type::WriteChanges ||
                            operation.writeChanges.address != request.screenVI.fbAddress()) continue;
                        const auto* changes = screenFbChangePool.get(operation.writeChanges.id);
                        if (!changes || !changes->used || changes->type != FramebufferChange::Type::Color ||
                            changes->width < 320U || changes->height < 240U) continue;
                        jfgApplyChanges(*changes, operation.writeChanges.address, request.presentId != present.presentId);
                        applied = true;
                        jfg::trace_interpolation("cpu-present-overlay", jfgOutputSample.tick,
                            request.screenVI.fbAddress(), operation.writeChanges.address, unsigned(i),
                            frameCounters.count, jfgOutputSample.alpha, request.presentId, operation.writeChanges.id);
                    }
                    return applied;
                };
                if (jfgScreenEdits && !present.fbOperations.empty())
                    jfgPresentOverlayApplied = applyScreenChanges(present);
                // With unsynchronized swaps a VI can repaint a completed pose
                // immediately. Charging this sparse CPU edit another animation
                // period freezes movement for two slots at either 60 or 120 Hz.
                jfgEditRefresh = jfgPresentOverlayApplied && jfgRepeatCompleted && jfgRepeatHasTarget &&
                    !present.paused && !present.debuggerFramebuffer.view && !jfg::presentation_vsync() &&
                    frameCounters.count != jfg::kUnlimitedPresentation && present.fbOperations.size() == 1U &&
                    !jfg::presentation_capture_pending().load(std::memory_order_acquire);
                // A fresh VI mask supersedes an older cached mask; do not
                // leave two reticles when the cursor moves between updates.
                if (!jfgPresentOverlayApplied && jfgCpuOverlay && colorTarget && !colorTarget->isEmpty()) {
                    const auto* changes = jfgCpuOverlay->pool.get(jfgCpuOverlay->id);
                    if (changes) {
                        jfgApplyChanges(*changes, jfgCpuOverlay->address);
                        jfg::trace_interpolation("cpu-overlay-presented", jfgOutputSample.tick,
                            present.screenVI.fbAddress(), jfgCpuOverlay->address, unsigned(i),
                            frameCounters.count, jfgOutputSample.alpha, jfgCpuOverlay->tick, 0U);
                    }
                }
                if (jfgScreenEdits && !jfgRepeatCompleted && !present.paused && !present.debuggerFramebuffer.view &&
                    jfgOutput.reticle.strokes && (!jfgOutput.reticle.strokes->starting_brush.empty() ||
                        (!jfgPresentOverlayApplied && !jfgCpuOverlay))) {
                    jfgRain.draw(ext.presentGraphicsWorker, ext.createdGraphicsAPI == UserConfiguration::GraphicsAPI::D3D12,
                        *colorTarget, nullptr, jfgOutput.reticle.strokes->address, jfgOutputSample.tick,
                        jfgOutputSample.alpha, jfgRainInterval, jfgReticleInterval, jfgOutput.reticle);
                }
                // A later sparse change only covers its dirty pixels. First apply all
                // current changes above, including a retained submit-time edit.
                if (jfgScreenEdits && !present.paused && !jfgRepeatCompleted && framesToPresent > 1 &&
                    i + 1 == framesToPresent && jfgOutputSample.count != jfg::kUnlimitedPresentation &&
                    jfgOutputSample.frame + 1U == jfgOutputSample.count &&
                    !jfg::presentation_capture_pending().load(std::memory_order_acquire)) {
                    const auto* next = jfg::endpoint_cpu_edit(*this, present, jfgSceneAddress, jfgOutputSample.tick);
                    if (next && applyScreenChanges(*next)) jfgAppliedRequest = next->presentId;
                }
                commandList->barriers(RenderBarrierStage::GRAPHICS, RenderTextureBarrier(swapChainTexture, RenderTextureLayout::COLOR_WRITE));]=])

    jfg_video_replace([=[        bool lockedWorkloadMutex = false;
        InterpolatedFrameCounters &frameCounters = ext.sharedResources->interpolatedFrames[ext.sharedResources->interpolatedFramesIndex];]=] [=[        bool lockedWorkloadMutex = false;
        const uint32_t jfgTargetBank = ext.sharedResources->interpolatedFramesIndex;
        InterpolatedFrameCounters &frameCounters = ext.sharedResources->interpolatedFrames[jfgTargetBank];
        const auto jfgSequenceTick = jfg::presentation_sequence_tick(&frameCounters);]=])
    jfg_video_replace([=[        int32_t framesToPresent = 1;]=] [=[        int32_t framesToPresent = 1;
        bool jfgRepeatCompleted = false;
        bool jfgRepeatHasTarget = false;
        uint32_t jfgRepeatTarget = 0;]=])
    jfg_video_replace([=[                if (presentFb->interpolationEnabled) {
                    framesToPresent = frameCounters.count;
                }]=] [=[                if (presentFb->interpolationEnabled) {
                    std::scoped_lock<std::mutex> lock(ext.sharedResources->interpolatedMutex);
                    const bool jfgCaptureRequested = jfg::presentation_capture_pending().load(std::memory_order_acquire);
                    jfgRepeatCompleted = frameCounters.count > 1U &&
                        frameCounters.presented >= frameCounters.count;
                    if (jfgRepeatCompleted) {
                        jfg::trace_interpolation("completed", present.presentId, viOriginalRate,
                            targetRate, 0U, frameCounters.count, 1.0f,
                            present.fbOperations.size(), present.paused ? 1U : 0U);
                        if (jfg::interpolation_trace_enabled()) for (const auto& operation : present.fbOperations) {
                            if (operation.type == FramebufferOperation::Type::WriteChanges)
                                jfg::trace_interpolation("completed-write", present.presentId,
                                    presentFb->addressStart, operation.writeChanges.address,
                                    static_cast<unsigned>(operation.type), frameCounters.count,
                                    0.0f, operation.writeChanges.id, 0U);
                        }
                    }
                    const bool jfgEditDisplayed = jfgPriorEdit.request == present.presentId &&
                        jfgPriorEdit.scene == jfgSequenceTick && jfgPriorEdit.request != 0;
                    if (jfgRepeatCompleted && !present.paused && (present.fbOperations.empty() || jfgEditDisplayed) && !jfgCaptureRequested &&
                        frameCounters.count != jfg::kUnlimitedPresentation) {
                        // CPU framebuffer writes are real new content, not a
                        // redundant VI; preserve their existing presentation path.
                        // This VI names a scene whose entire finite sequence
                        // was already consumed. A second full output window
                        // freezes motion and makes the next scene arrive late.
                        // Release the producer immediately; its next scene owns
                        // the next interpolation window, not this duplicate VI.
                        notifyPresentId(present);
                        return;
                    }
                    if (jfgRepeatCompleted) {
                        // A later VI can refer to an already consumed scene.
                        // Replaying its old sequence rewinds motion at capped rates;
                        // the unlimited ring additionally overwrites old slots.
                        // Repeat the latest image, never restart old motion.
                        // CPU-write VIs update both the base and retained endpoint.
                        // They do not own another scene-time window:
                        // holding the endpoint for that whole window delays the
                        // next scene even though the output counter stays high.
                        // Paused presentation retains its existing refresh loop.
                        if (present.paused && frameCounters.count != jfg::kUnlimitedPresentation && !jfgCaptureRequested)
                            framesToPresent = frameCounters.count;
                        jfgRepeatHasTarget = frameCounters.available > 0;
                        jfgRepeatTarget = jfgRepeatHasTarget ?
                            (frameCounters.count == jfg::kUnlimitedPresentation ?
                                ((frameCounters.available - 1) % jfg::kPresentationRingSize) :
                                ((frameCounters.available - 1) * 2U + jfgTargetBank)) : 0;
                        jfg::trace_interpolation("repeat", present.presentId, viOriginalRate,
                            targetRate, jfgRepeatTarget, frameCounters.count, 1.0f, 0U, 0U);
                    }
                    else framesToPresent = frameCounters.count;
                }]=])
    jfg_video_replace([=[                RenderTargetKey colorTargetKey(presentFb->addressStart, presentFb->width, presentFb->siz, Framebuffer::Type::Color);]=] [=[                if (jfgRepeatCompleted) {
                    lockedWorkloadMutex = true;
                    ext.sharedResources->workloadMutex.lock();
                }
                jfgSceneAddress = presentFb->addressStart;
                RenderTargetKey colorTargetKey(presentFb->addressStart, presentFb->width, presentFb->siz, Framebuffer::Type::Color);]=])
    jfg_video_replace([=[                if (!present.paused && (viHistory.top().vi != present.screenVI)) {
                    viHistory.pushVI(present.screenVI, viFb->width);]=] [=[                if (jfgRepeatHasTarget) {
                    {
                        std::scoped_lock<std::mutex> targetsLock(ext.sharedResources->interpolatedMutex);
                        colorTarget = ext.sharedResources->interpolatedColorTargets[jfgRepeatTarget].get();
                    }
                    // The ordinary operation pass updated the base framebuffer.
                    // A completed scene displays its retained endpoint instead.
                    // Apply the same changed-pixel mask to that endpoint, keeping
                    // all untouched interpolated pixels and the original phase.
                    if (colorTarget && !colorTarget->isEmpty() && !present.fbOperations.empty() &&
                        (presentationMode != EnhancementConfiguration::Presentation::Mode::SkipBuffering ||
                            jfg::diagnostic_present_overlay_baseline() ||
                            present.screenVI.fbSiz() != G_IM_SIZ_16b ||
                            present.screenVI.fbSize().x != 320U || present.screenVI.fbSize().y != 240U)) {
                        const std::scoped_lock changesLock(screenFbChangePoolMutex);
                        RenderWorkerExecution workerExecution(ext.presentGraphicsWorker);
                        for (const auto& operation : present.fbOperations) {
                            if (operation.type != FramebufferOperation::Type::WriteChanges ||
                                operation.writeChanges.address != presentFb->addressStart) continue;
                            const auto* changes = screenFbChangePool.get(operation.writeChanges.id);
                            if (!changes || changes->type != FramebufferChange::Type::Color) continue;
                            colorTarget->copyFromChanges(ext.presentGraphicsWorker, *changes,
                                presentFb->width, presentFb->height, 0U, ext.shaderLibrary);
                            jfg::trace_interpolation("completed-write-applied", present.presentId,
                                presentFb->addressStart, operation.writeChanges.address,
                                jfgRepeatTarget, frameCounters.count, 1.0f, operation.writeChanges.id, 0U);
                        }
                    }
                }
                if (!present.paused && (viHistory.top().vi != present.screenVI)) {
                    viHistory.pushVI(present.screenVI, viFb->width);]=])
    jfg_video_replace([=[        // Since the swap chain might not need a resize right away, detect present wait.]=] [=[        bool appliedVsync = jfg::presentation_vsync();
        ext.swapChain->setVsyncEnabled(appliedVsync);
        // Since the swap chain might not need a resize right away, detect present wait.]=])
    jfg_video_replace([=[                const bool needsResize = ext.swapChain->needsResize() || !swapChainValid;]=] [=[                const bool requestedVsync = jfg::presentation_vsync();
                if (requestedVsync != appliedVsync) {
                    ext.swapChain->setVsyncEnabled(requestedVsync);
                    appliedVsync = requestedVsync;
                }
                const bool needsResize = ext.swapChain->needsResize() || !swapChainValid;]=])
    jfg_video_replace([=[                if ((presentTimestamp != Timestamp()) && (targetRate > 0) && (targetRate > viOriginalRate)) {]=] [=[                if (!jfgEditRefresh && !jfg::presentation_unlimited() && (presentTimestamp != Timestamp()) && (targetRate > 0) && (targetRate > viOriginalRate)) {]=])
    jfg_video_replace([=[                if (presentWaitEnabled) {]=] [=[                if (presentWaitEnabled && jfg::presentation_vsync()) {]=])
    jfg_video_replace([=[                    colorTarget = ext.sharedResources->interpolatedColorTargets[targetIndex].get();]=] [=[                    const bool jfgUnlimited = frameCounters.count == jfg::kUnlimitedPresentation;
                    const uint32_t storageIndex = jfgUnlimited ? (targetIndex % jfg::kPresentationRingSize) : (targetIndex * 2U + jfgTargetBank);
                    colorTarget = ext.sharedResources->interpolatedColorTargets[storageIndex].get();]=])
    jfg_video_replace([=[            uint32_t swapChainIndex = 0;]=] [=[            // available/presented normally count only extra targets, whereas
            // count includes the base frame. Mark the whole sequence consumed
            // after its final output so the next VI cannot start it again.
            if (framesToPresent > 1 && i + 1 == framesToPresent)
                frameCountersNextPresented = frameCounters.count;
            uint32_t swapChainIndex = 0;]=])
    jfg_video_replace([=[            if ((framesToPresent > 1) && (usingMSAA || (i > 0))) {]=] [=[            if (!jfgRepeatCompleted && (framesToPresent > 1) && (usingMSAA || (i > 0))) {]=])
    jfg_video_replace([=[            uint32_t swapChainIndex = 0;]=] [=[            const unsigned jfgSampleIndex = jfgRepeatHasTarget ? jfgRepeatTarget :
                ((!usingMSAA && i == 0) ? UINT32_MAX :
                    (frameCounters.count == jfg::kUnlimitedPresentation ?
                        (unsigned(i) - unsigned(!usingMSAA)) % jfg::kPresentationRingSize :
                        (unsigned(i) - unsigned(!usingMSAA)) * 2U + jfgTargetBank));
            const auto jfgOutput = jfg::rendered_presentation_output(&frameCounters, jfgSampleIndex);
            const auto& jfgOutputSample = jfgOutput.sample;
            uint64_t jfgAppliedRequest = 0;
            bool jfgEditRefresh = false;
            jfg::current_capture_output() = jfgOutputSample;
            uint32_t swapChainIndex = 0;]=])
    jfg_video_replace([=[                if (swapChainValid) jfg::frame_diagnostic_state().presented();]=] [=[                if (swapChainValid) {
                    if (jfgAppliedRequest) {
                        jfgAppliedEdit = {jfgAppliedRequest, jfgOutputSample.tick};
                        jfg::trace_interpolation("endpoint-edit-displayed", jfgOutputSample.tick, viOriginalRate,
                            targetRate, jfgOutputSample.frame, jfgOutputSample.count, jfgOutputSample.alpha,
                            present.presentId, jfgAppliedRequest);
                    }
                    jfg::frame_diagnostic_state().presented(targetRate, ext.swapChain->isVsyncEnabled());
                    if (jfgSequenceInterval.count_frequency && !jfgRepeatCompleted && !jfgEditRefresh &&
                        !present.paused && !present.debuggerFramebuffer.view &&
                        !jfg::presentation_unlimited_requested() && targetRate > 0) {
                        uint32_t readyPoses;
                        {
                            const std::scoped_lock lock(ext.sharedResources->interpolatedMutex);
                            const auto available = int32_t(frameCounters.available) - int32_t(usingMSAA);
                            readyPoses = uint32_t(std::max(0, std::min(framesToPresent - 1, available) - i));
                        }
                        jfg::device_field_queue().displayed(present.presentId, jfg::frame_clock_us(),
                            targetRate, readyPoses, jfgSequenceInterval);
                    }
                    jfg::observe_display_statistics(ext.swapChain, jfg::frame_diagnostic_state().vi.load(std::memory_order_relaxed), jfgOutputSample);
                    jfg::trace_interpolation("display", jfgOutputSample.tick, jfgOutputSample.source,
                        targetRate, jfgOutputSample.frame, jfgOutputSample.count,
                        jfgOutputSample.alpha, present.presentId, jfgSampleIndex);
                }]=])

    jfg_video_replace([=[            jfg::current_capture_output() = jfgOutputSample;]=] [=[            jfg::current_capture_output() = jfgOutputSample;
            if (i == 0 && presentationMode == EnhancementConfiguration::Presentation::Mode::SkipBuffering &&
                !jfg::diagnostic_cpu_write_baseline())
                jfgCpuOverlay = jfg::cpu_overlay_for(present.screenVI.fbAddress(), jfgOutputSample.tick, jfgOutput.reticle.strokes.get());]=])
    set(contents "${contents}" PARENT_SCOPE)
endfunction()
