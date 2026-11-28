# Optional timestamps in RT64's synchronous framebuffer worker. Preserve the
# pinned checkout and original waits; prepare a hash-guarded build-tree copy.
set(jfg_gpu_source "${jfg_rt64_root}/src/hle/rt64_state.cpp")
file(READ "${jfg_gpu_source}" jfg_gpu_contents)
string(REPLACE "\r\n" "\n" jfg_gpu_contents "${jfg_gpu_contents}")
string(SHA256 jfg_gpu_hash "${jfg_gpu_contents}")
if(NOT jfg_gpu_hash STREQUAL "69be93fb554ab2eb521badfaa4d43148e626e73cc4bc106bee1be1f598b0f736" AND
   NOT jfg_gpu_hash STREQUAL "6364296df0c52c45114944e525aa8865fba7099b40e4f3e7d45cd00015f0be94" AND
   NOT jfg_gpu_hash STREQUAL "e7a7483602d08ed533f35351c36db387fd0f7a05700dc76aeefe616e4e726cfc" AND
   NOT jfg_gpu_hash STREQUAL "576d130e49d2b44c62188f500e711fbc54fdd23486925b39a634d4bd6054631f" AND
   NOT jfg_gpu_hash STREQUAL "98464b469c2bdf7bb13e17bb204d41476250a23d82bba332a020e7962279ebc8" AND
   NOT jfg_gpu_hash STREQUAL "700c8d1247af96b2a37575935d68763b55ae97fa82bd858299aceda939bf92bf" AND
   NOT jfg_gpu_hash STREQUAL "73961881bd6786d4a9496008e1b3114a66b92af0cbc4cc0903cc518753d5682b")
    message(FATAL_ERROR "Pinned RT64 state differs from GPU timing instrumentation input")
endif()
foreach(jfg_gpu_stage IN ITEMS begin end complete)
    if(jfg_gpu_stage STREQUAL "complete")
        set(jfg_gpu_old "ext.framebufferGraphicsWorker->wait();")
        set(jfg_gpu_new "ext.framebufferGraphicsWorker->wait();\n                jfg::observe_rt64_gpu_timing(jfg::Rt64GpuTimingStage::complete, this, nullptr);")
    else()
        set(jfg_gpu_old "ext.framebufferGraphicsWorker->commandList->${jfg_gpu_stage}();")
        if(jfg_gpu_stage STREQUAL "begin")
            set(jfg_gpu_new "${jfg_gpu_old}\n                jfg::observe_rt64_gpu_timing(jfg::Rt64GpuTimingStage::begin, this, ext.framebufferGraphicsWorker->commandList.get());")
        else()
            set(jfg_gpu_new "jfg::observe_rt64_gpu_timing(jfg::Rt64GpuTimingStage::end, this, ext.framebufferGraphicsWorker->commandList.get());\n                ${jfg_gpu_old}")
        endif()
    endif()
    string(FIND "${jfg_gpu_contents}" "${jfg_gpu_old}" jfg_gpu_at)
    if(jfg_gpu_at EQUAL -1)
        message(FATAL_ERROR "Pinned RT64 GPU timing instrumentation site is missing")
    endif()
    string(REPLACE "${jfg_gpu_old}" "${jfg_gpu_new}" jfg_gpu_contents "${jfg_gpu_contents}")
endforeach()
# A known CPU-owned I8 shadow has already completed its native GPU readback.
# Do not submit a redundant high-resolution copy that textures cannot consume.
# Retain the original full-sync cleanup and reuse only the unpublished write slot.
set(jfg_shadow_old [=[        // Advance the workload queue at the end of a full synchronization.
        advanceWorkload(workload, false);
        ext.workloadQueue->advanceToNextWorkload();]=])
set(jfg_shadow_new [=[        const bool cpuOnlyShadow = !ext.userConfig->developerMode &&
            !debuggerInspector.paused && jfg::cpu_only_shadow_workload(workload,
                renderToRDRAM, ext.emulatorConfig->framebuffer.copyWithGPU);
        if (!cpuOnlyShadow) {
            const auto readyVI = jfg::present_scene_at_launch() && !ext.presentQueue->viewRDRAM && !debuggerInspector.paused &&
                ext.enhancementConfig->presentation.mode == EnhancementConfiguration::Presentation::Mode::SkipBuffering ?
                jfg::completed_scene_vi(workload, framebufferManager, viHistory, lastScreenVI) : std::nullopt;
            advanceWorkload(workload, false);
            ext.workloadQueue->advanceToNextWorkload();
            if (readyVI) {
                // This request owns only the completed workload. Actual VI
                // events still discover CPU writes, update history and drive
                // the guest's scanout. Never consume their change hashes here.
                auto& ready = ext.presentQueue->presents[ext.presentQueue->writeCursor];
                ready.fbOperations.clear();
                ready.screenVI = *readyVI;
                const uint32_t bytes = 320U * 240U * 2U;
                ready.storage.assign(&RDRAM[readyVI->fbAddress()], &RDRAM[readyVI->fbAddress() + bytes]);
                advancePresent(ready, false);
                jfg::trace_interpolation("scene-ready-present", jfg::cpu_overlay_capture_tick().load(std::memory_order_acquire),
                    readyVI->fbAddress(), 0U, 0U, 0U, 0.0f, ready.presentId, ready.workloadId);
                ext.presentQueue->advanceToNextPresent();
            }
        }
        else if (jfg::interpolation_trace_enabled()) {
            const auto snapshot = jfg::presentation_snapshot(&workload);
            jfg::trace_interpolation("cpu-shadow-complete", snapshot ? snapshot->tick : 0U,
                workloadId, workload.fbPairs[0].colorImage.address, 0U, 0U, 0.0f, 0U, 1U);
        }]=])
string(FIND "${jfg_gpu_contents}" "${jfg_shadow_old}" jfg_shadow_at)
if(jfg_shadow_at EQUAL -1)
    message(FATAL_ERROR "Pinned RT64 CPU shadow completion site is missing")
endif()
string(REPLACE "${jfg_shadow_old}" "${jfg_shadow_new}" jfg_gpu_contents "${jfg_gpu_contents}")
string(REPLACE "if (presentEarly && (workload.fbPairCount > 0))"
    "if (!cpuOnlyShadow && presentEarly && (workload.fbPairCount > 0))"
    jfg_gpu_contents "${jfg_gpu_contents}")
string(REPLACE "        // Reset the next workload."
    "        if (cpuOnlyShadow) jfg::publish_presentation_snapshot(&workload, nullptr);\n        // Reset the next workload."
    jfg_gpu_contents "${jfg_gpu_contents}")
# Start independent TMEM uploads during the previous native framebuffer
# readback. Both original fences, both RAM copies, and the workload order stay
# intact. A second pair sampling a just-written framebuffer follows RT64.
set(jfg_preload_setup [=[            bool firstSynchronizationPerformed = false;]=])
string(REPLACE "${jfg_preload_setup}" "${jfg_preload_setup}\n            bool preparedNextTiles = false;" jfg_gpu_contents "${jfg_gpu_contents}")
set(jfg_preload_old [=[                ext.framebufferGraphicsWorker->execute();
                ext.framebufferGraphicsWorker->wait();]=])
set(jfg_preload_new [=[                ext.framebufferGraphicsWorker->execute();
                if (jfg::native_texture_overlap_enabled() && framebufferPairCursor == 0U && maxFramebufferPair == 1U &&
                    !ext.userConfig->developerMode && !debuggerInspector.paused &&
                    dumpingTexturesDirectory.empty() && !ext.emulatorConfig->framebuffer.copyWithGPU &&
                    jfg::independent_pair_textures(workload, framebufferManager)) {
                    fullSyncFramebufferPairTiles(workload, workload.fbPairs[1], loadOpCursor, rdpTileCursor);
                    preparedNextTiles = true;
                }
                if (jfg::interpolation_trace_enabled()) {
                    const auto frame = jfg::presentation_snapshot(&workload);
                    if (frame && frame->scene && maxFramebufferPair == 1U)
                        jfg::trace_interpolation("native-pair-textures", frame->tick,
                            workload.fbPairCount, workload.fbPairs[0].colorImage.address,
                            workload.fbPairs[0].depthImage.address, uint32_t(preparedNextTiles), 0.0f,
                            workload.drawData.loadOperations.size(), workload.drawData.callTiles.size());
                }
                ext.framebufferGraphicsWorker->wait();]=])
set(jfg_preload_call [=[                fullSyncFramebufferPairTiles(workload, fbPair, loadOpCursor, rdpTileCursor);
            }

            // Render any remaining batches]=])
set(jfg_preload_skip [=[                if (!preparedNextTiles || f != 1U)
                    fullSyncFramebufferPairTiles(workload, fbPair, loadOpCursor, rdpTileCursor);
            }

            // Render any remaining batches]=])
foreach(jfg_preload_site IN ITEMS jfg_preload_old jfg_preload_call)
    string(FIND "${jfg_gpu_contents}" "${${jfg_preload_site}}" jfg_preload_at)
    if(jfg_preload_at EQUAL -1)
        message(FATAL_ERROR "Pinned RT64 native texture synchronization site is missing")
    endif()
endforeach()
string(REPLACE "${jfg_preload_old}" "${jfg_preload_new}" jfg_gpu_contents "${jfg_gpu_contents}")
string(REPLACE "${jfg_preload_call}" "${jfg_preload_skip}" jfg_gpu_contents "${jfg_gpu_contents}")
set(jfg_batch_old [=[                    fbPair.syncRequired = (f > 0);]=])
set(jfg_batch_new [=[                    const bool batch = f == 1U && jfg::native_depth_batch_enabled() &&
                        !ext.userConfig->developerMode && !debuggerInspector.paused &&
                        dumpingTexturesDirectory.empty() && jfg::batch_native_depth_clear(workload, framebufferManager);
                    if (jfg::interpolation_trace_enabled() && f == 1U) {
                        const auto frame = jfg::presentation_snapshot(&workload);
                        if (frame && frame->scene) {
                            const auto& first = workload.fbPairs[0];
                            jfg::trace_interpolation("native-pair-batch", frame->tick, batch?1U:0U,
                                first.colorImage.address, fbPair.depthImage.address, fbPair.colorImage.address,
                                0.0f, (first.fastPaths.clearDepthOnly?1U:0U) | (fbPair.syncRequired?2U:0U) |
                                (fbPair.colorImage.formatChanged?4U:0U) | (fbPair.depthImage.formatChanged?8U:0U) |
                                (first.colorImage.formatChanged?16U:0U), first.startFbOperations.size() +
                                first.endFbOperations.size() + fbPair.startFbOperations.size() + fbPair.endFbOperations.size());
                        }
                    }
                    fbPair.syncRequired = (f > 0) && !batch;]=])
string(FIND "${jfg_gpu_contents}" "${jfg_batch_old}" jfg_batch_at)
if(jfg_batch_at EQUAL -1)
    message(FATAL_ERROR "Missing native depth-clear dependency site")
endif()
string(REPLACE "${jfg_batch_old}" "${jfg_batch_new}" jfg_gpu_contents "${jfg_gpu_contents}")
set(jfg_hash_site [=[                        if (depthWriteWidth > 0) {
                            depthFb->copyNativeToRAM(&RDRAM[depthFb->addressStart], depthWriteWidth, depthRowStart, std::min(depthRowEnd, depthFb->height));
                        }]=])
set(jfg_hash_probe [=[

                        if (jfg::interpolation_trace_enabled()) {
                            const auto snapshot = jfg::presentation_snapshot(&workload);
                            if (snapshot) {
                                const auto record = [&](const char* tag, const Framebuffer* fb) {
                                    if (fb->addressStart < fb->addressEnd && fb->addressEnd <= 0x800000U) {
                                        const size_t size = fb->addressEnd - fb->addressStart;
                                        jfg::trace_interpolation(tag, snapshot->tick, pairCursor, fb->addressStart,
                                            fb->width, fb->height, 0.0f, XXH3_64bits(&RDRAM[fb->addressStart],size),size);
                                    }
                                };
                                record("native-rdram-color", colorFb);
                                if (depthWriteWidth > 0) record("native-rdram-depth", depthFb);
                            }
                        }]=])
string(FIND "${jfg_gpu_contents}" "${jfg_hash_site}" pos)
if(pos EQUAL -1)
    message(FATAL_ERROR "Native pair qualification site is missing")
endif()
string(REPLACE "${jfg_hash_site}" "${jfg_hash_site}${jfg_hash_probe}" jfg_gpu_contents "${jfg_gpu_contents}")
# Optional CPU-side synchronization timings. Keep every original wait in place.
set(jfg_wait_index 0)
foreach(jfg_wait_stage IN ITEMS draw transform render fence texture queue)
    if(jfg_wait_stage STREQUAL "draw")
        set(jfg_wait_site "ext.drawDataUploader->wait();")
    elseif(jfg_wait_stage STREQUAL "transform")
        set(jfg_wait_site "ext.transformsUploader->wait();")
    elseif(jfg_wait_stage STREQUAL "render")
        set(jfg_wait_site "framebufferRenderer->waitForUploaders();")
    elseif(jfg_wait_stage STREQUAL "fence")
        set(jfg_wait_site "ext.framebufferGraphicsWorker->wait();")
    elseif(jfg_wait_stage STREQUAL "queue")
        set(jfg_wait_site "ext.workloadQueue->advanceToNextWorkload();")
    else()
        set(jfg_wait_site "ext.textureCache->waitForGPUUploads();")
    endif()
    string(FIND "${jfg_gpu_contents}" "${jfg_wait_site}" jfg_wait_at)
    if(jfg_wait_at EQUAL -1)
        message(FATAL_ERROR "Pinned RT64 synchronization timing site is missing")
    endif()
    set(jfg_wait_replacement "[&] { const bool trace=jfg::interpolation_trace_enabled();
        const bool detailed=jfg::submission_wait_profile_active;
        const auto begin=(trace || detailed) ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        ${jfg_wait_site}
        if(detailed) jfg::record_submission_wait(${jfg_wait_index}U,begin);
        if(trace) {
            const auto snapshot=jfg::presentation_snapshot(&workload);
            jfg::trace_interpolation(\"sync-${jfg_wait_stage}-wait\", snapshot ? snapshot->tick : 0U,
                workload.workloadId, 0U, 0U, 0U, 0.0f,
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-begin).count(),
                snapshot && !snapshot->scene ? 1U : 0U);
        }
    }();")
    string(REPLACE "${jfg_wait_site}" "${jfg_wait_replacement}" jfg_gpu_contents "${jfg_gpu_contents}")
    math(EXPR jfg_wait_index "${jfg_wait_index}+1")
endforeach()
# Copy immutable CPU edits on the command list that uploads their pixels.
# Publication follows the existing worker fence before a consumer sees them.
set(jfg_draw_upload [=[                framebufferManager.uploadRAM(ext.framebufferGraphicsWorker, differentFbs.data(), differentFbs.size(), workload.fbChangePool, RDRAM, true, drawFbOperations, drawFbDiscards, ext.shaderLibrary);]=])
set(jfg_vi_hash [=[                    if (currentHash != screenFb->RAMHash) {]=])
set(jfg_vi_upload [=[                                renderTargetManager, resolutionScale, 0, workloadCounter, nullptr);
                        }

                        // Only update the hash if it's not a discard.]=])
foreach(site IN ITEMS jfg_draw_upload jfg_vi_hash jfg_vi_upload)
    string(FIND "${jfg_gpu_contents}" "${${site}}" pos)
    if(pos EQUAL -1)
        message(FATAL_ERROR "Pinned RT64 framebuffer upload differs at ${site}")
    endif()
endforeach()
string(REPLACE "${jfg_draw_upload}" "${jfg_draw_upload}\n                jfg::record_draw_cpu_overlays(*this);" jfg_gpu_contents "${jfg_gpu_contents}")
string(REPLACE "${jfg_vi_hash}" "${jfg_vi_hash}\n                        jfg::CpuOverlayBatch jfgViEdits{};" jfg_gpu_contents "${jfg_gpu_contents}")
set(jfg_vi_joined [=[                                renderTargetManager, resolutionScale, 0, workloadCounter, nullptr);
                            jfg::record_vi_cpu_overlays(*this, present, jfgViEdits);
                        }
                        for (const auto& edit : jfgViEdits)
                            jfg::publish_cpu_overlay(*this, edit, "cpu-vi-overlay-retained");

                        // Only update the hash if it's not a discard.]=])
string(REPLACE "${jfg_vi_upload}" "${jfg_vi_joined}" jfg_gpu_contents "${jfg_gpu_contents}")
set(jfg_gpu_generated "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/hle/rt64_state.cpp")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/hle")
file(WRITE "${jfg_gpu_generated}" "#include \"rt64_interpolation_adapter.hpp\"\n#include \"rt64_cpu_overlay.hpp\"\n#include \"jfg/renderer/interpolation_bridge.hpp\"\n#include \"jfg/renderer/rt64_gpu_timing_hooks.hpp\"\n#include \"jfg/renderer/submission_profile.hpp\"\n${jfg_gpu_contents}")
get_target_property(jfg_gpu_sources rt64 SOURCES)
set(jfg_gpu_patched_sources)
set(jfg_gpu_replaced FALSE)
foreach(jfg_gpu_unit IN LISTS jfg_gpu_sources)
    if(jfg_gpu_unit MATCHES "(^|[/\\\\])rt64_state\\.cpp$")
        list(APPEND jfg_gpu_patched_sources "${jfg_gpu_generated}")
        set(jfg_gpu_replaced TRUE)
    else()
        list(APPEND jfg_gpu_patched_sources "${jfg_gpu_unit}")
    endif()
endforeach()
if(NOT jfg_gpu_replaced)
    message(FATAL_ERROR "Pinned RT64 target is missing its state source")
endif()
set_property(TARGET rt64 PROPERTY SOURCES "${jfg_gpu_patched_sources}")
target_include_directories(rt64 PRIVATE "${jfg_rt64_root}/src/hle" "${PROJECT_SOURCE_DIR}/include")

# Regular rendering already resolves timestamp queries after its own fence.
# Observe those values on the owning worker; never read a profiler cross-thread.
set(jfg_workload_source "${jfg_rt64_root}/src/hle/rt64_workload_queue.cpp")
file(SHA256 "${jfg_workload_source}" jfg_workload_hash)
if(NOT jfg_workload_hash STREQUAL "6e53030e8899c42347b51e67879fcb9679ad487ac067c192612c432d85bca4a4" AND
   NOT jfg_workload_hash STREQUAL "090cab491982923b41c75a55664586a61492343b89fe8963895c85bd6040d48f")
    message(FATAL_ERROR "Pinned RT64 workload differs from GPU timing instrumentation input")
endif()
file(READ "${jfg_workload_source}" jfg_workload_contents)
string(REPLACE "\r\n" "\n" jfg_workload_contents "${jfg_workload_contents}")
set(jfg_workload_old "const uint64_t *frameTimestamps = queryPool->getResults();")
string(FIND "${jfg_workload_contents}" "${jfg_workload_old}" jfg_workload_at)
if(jfg_workload_at EQUAL -1)
    message(FATAL_ERROR "Pinned RT64 workload timestamp site is missing")
endif()
string(REPLACE "${jfg_workload_old}" "${jfg_workload_old}\n            jfg::observe_rt64_gpu_timing(jfg::Rt64GpuTimingStage::workload_complete, this, const_cast<uint64_t*>(frameTimestamps));" jfg_workload_contents "${jfg_workload_contents}")
set(jfg_workload_generated "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/hle/rt64_workload_queue.cpp")
file(WRITE "${jfg_workload_generated}" "#include \"jfg/renderer/rt64_gpu_timing_hooks.hpp\"\n${jfg_workload_contents}")
get_target_property(jfg_workload_sources rt64 SOURCES)
set(jfg_workload_patched_sources)
set(jfg_workload_replaced FALSE)
foreach(jfg_workload_unit IN LISTS jfg_workload_sources)
    if(jfg_workload_unit MATCHES "(^|[/\\\\])rt64_workload_queue\\.cpp$")
        list(APPEND jfg_workload_patched_sources "${jfg_workload_generated}")
        set(jfg_workload_replaced TRUE)
    else()
        list(APPEND jfg_workload_patched_sources "${jfg_workload_unit}")
    endif()
endforeach()
if(NOT jfg_workload_replaced)
    message(FATAL_ERROR "Pinned RT64 target is missing its workload source")
endif()
set_property(TARGET rt64 PROPERTY SOURCES "${jfg_workload_patched_sources}")
