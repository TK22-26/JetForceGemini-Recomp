# Update-rate colour blending for primitive and environment colours.
# A call that keeps its identity between two consecutive scene updates gets its
# previous update's colours from the F3DDKR adapter (cameraFade.z = 1); RasterPS
# blends them with the presented frame's weight, as positions are blended.
# Other calls keep their current colours. Pinned inputs stay intact: this edits
# the private RT64 source view (after the fog, camera-fade and title-vignette
# edits) and the generated workload queue (after rt64_interpolation.cmake).
function(jfg_color_blend_patch path needle replacement)
    file(READ "${path}" contents)
    string(REPLACE "\r\n" "\n" contents "${contents}")
    string(FIND "${contents}" "${needle}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Missing colour-blend patch site: ${path}")
    endif()
    string(REPLACE "${needle}" "${replacement}" contents "${contents}")
    file(WRITE "${path}" "${contents}")
endfunction()

jfg_color_blend_patch("${jfg_capacity_source}/src/shared/rt64_rdp_params.h"
[==[        float4 cameraFade; // x: added player opacity / actor key; zero disables it.]==]
[==[        float4 cameraFade; // x: added player opacity / actor key; zero disables it.
                           // z: 1 when jfgPrevPrimColor/jfgPrevEnvColor hold the previous update's colours.
        float4 jfgPrevPrimColor;
        float4 jfgPrevEnvColor;]==])

jfg_color_blend_patch("${jfg_capacity_source}/src/shared/rt64_frame_params.h"
[==[        float ditherNoiseStrength;]==]
[==[        float ditherNoiseStrength;
        float jfgColorWeight; // Current update's weight in this presented frame (1 = current).]==])

jfg_color_blend_patch("${jfg_capacity_source}/src/shaders/RasterPS.hlsl"
[==[    ccInputs.primColor = instanceRDPParams[instanceIndex].primColor;]==]
[==[    ccInputs.primColor = instanceRDPParams[instanceIndex].primColor;
    if (instanceRDPParams[instanceIndex].cameraFade.z > 0.5f) {
        ccInputs.primColor = lerp(instanceRDPParams[instanceIndex].jfgPrevPrimColor, ccInputs.primColor, saturate(FrParams.jfgColorWeight));
    }]==])

jfg_color_blend_patch("${jfg_capacity_source}/src/shaders/RasterPS.hlsl"
[==[    ccInputs.envColor = instanceRDPParams[instanceIndex].envColor;]==]
[==[    ccInputs.envColor = instanceRDPParams[instanceIndex].envColor;
    if (instanceRDPParams[instanceIndex].cameraFade.z > 0.5f) {
        ccInputs.envColor = lerp(instanceRDPParams[instanceIndex].jfgPrevEnvColor, ccInputs.envColor, saturate(FrParams.jfgColorWeight));
    }]==])

jfg_color_blend_patch("${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/rt64_workload_queue.cpp"
[==[            framebufferRenderer->resetFramebuffers(ext.workloadGraphicsWorker, ubershadersVisible, workload.extended.ditherNoiseStrength, targetManager.multisampling);]==]
[==[            framebufferRenderer->resetFramebuffers(ext.workloadGraphicsWorker, ubershadersVisible, workload.extended.ditherNoiseStrength, targetManager.multisampling);
            framebufferRenderer->frameParams.jfgColorWeight = curFrameWeight;]==])

# Per-vertex shade colour velocity (CPU-lit vertex colours, such as a moving
# light over the boss and the floor). Same pattern as position velocity: the
# F3DDKR adapter stores current minus previous update colour for vertices whose
# mesh shape and transform match, and RSPProcessCS subtracts it scaled by the
# remaining frame weight. Other vertices keep a zero velocity.
jfg_color_blend_patch("${jfg_capacity_source}/src/hle/rt64_workload.h"
[==[        std::vector<float> tcVelFloats;]==]
[==[        std::vector<float> tcVelFloats;
        std::vector<float> jfgColVelFloats; // Shade colour change per vertex (current - previous update), RGBA.]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/hle/rt64_workload.h"
[==[        Range tcVelFloats;]==]
[==[        Range tcVelFloats;
        Range jfgColVelFloats;]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/hle/rt64_workload.h"
[==[        BufferPair texcoordVelocityBuffer;]==]
[==[        BufferPair texcoordVelocityBuffer;
        BufferPair jfgColorVelocityBuffer;]==])
if(JFG_RT64_BUFFER_RESERVATION)
    set(jfg_color_workload "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/rt64_workload.cpp")
else()
    set(jfg_color_workload "${jfg_capacity_source}/src/hle/rt64_workload.cpp")
endif()
jfg_color_blend_patch("${jfg_color_workload}"
[==[        drawData.tcVelFloats.clear();]==]
[==[        drawData.tcVelFloats.clear();
        drawData.jfgColVelFloats.clear();]==])
jfg_color_blend_patch("${jfg_color_workload}"
[==[        r.tcVelFloats = { 0, 0 };]==]
[==[        r.tcVelFloats = { 0, 0 };
        r.jfgColVelFloats = { 0, 0 };]==])
jfg_color_blend_patch("${jfg_color_workload}"
[==[        r.tcVelFloats.second = drawData.tcVelFloats.size();]==]
[==[        r.tcVelFloats.second = drawData.tcVelFloats.size();
        // Vertices the adapter did not reach (offscreen work) keep zero velocity.
        drawData.jfgColVelFloats.resize(drawData.posFloats.size() / 3 * 4, 0.0f);
        r.jfgColVelFloats.second = drawData.jfgColVelFloats.size();]==])
jfg_color_blend_patch("${jfg_color_workload}"
[==[        nextDrawDataRange(r.tcVelFloats);]==]
[==[        nextDrawDataRange(r.tcVelFloats);
        nextDrawDataRange(r.jfgColVelFloats);]==])
jfg_color_blend_patch("${jfg_color_workload}"
[==[            { drawData.tcVelFloats.data(), drawRanges.tcVelFloats, sizeof(float), RenderBufferFlag::FORMATTED, { RenderFormat::R32_FLOAT }, &drawBuffers.texcoordVelocityBuffer },]==]
[==[            { drawData.tcVelFloats.data(), drawRanges.tcVelFloats, sizeof(float), RenderBufferFlag::FORMATTED, { RenderFormat::R32_FLOAT }, &drawBuffers.texcoordVelocityBuffer },
            { drawData.jfgColVelFloats.data(), drawRanges.jfgColVelFloats, sizeof(float), RenderBufferFlag::FORMATTED, { RenderFormat::R32_FLOAT }, &drawBuffers.jfgColorVelocityBuffer },]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/render/rt64_descriptor_sets.h"
[==[        uint32_t dstCol;]==]
[==[        uint32_t dstCol;
        uint32_t srcColVel;]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/render/rt64_descriptor_sets.h"
[==[            dstCol = builder.addReadWriteStructuredBuffer(21);]==]
[==[            dstCol = builder.addReadWriteStructuredBuffer(21);
            srcColVel = builder.addFormattedBuffer(22);]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/render/rt64_rsp_processor.cpp"
[==[        processSet->setBuffer(processSet->srcCol, p.drawBuffers->normalColorBuffer.get(), p.drawBuffers->normalColorBuffer.getView(0));]==]
[==[        processSet->setBuffer(processSet->srcCol, p.drawBuffers->normalColorBuffer.get(), p.drawBuffers->normalColorBuffer.getView(0));
        processSet->setBuffer(processSet->srcColVel, p.drawBuffers->jfgColorVelocityBuffer.get(), p.drawBuffers->jfgColorVelocityBuffer.getView(0));]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/shaders/RSPProcessCS.hlsl"
[==[Buffer<uint> srcCol : register(t5);]==]
[==[Buffer<uint> srcCol : register(t5);
Buffer<float> srcColVel : register(t22);]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/shaders/RSPProcessCS.hlsl"
[==[        vertexColor.a = srcCol[normColIndex + 3] / 255.0f;]==]
[==[        vertexColor.a = (srcCol[normColIndex + 3] - srcColVel[normColIndex + 3] * (1.0f - gConstants.curFrameWeight)) / 255.0f;]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/shaders/RSPProcessCS.hlsl"
[==[srcCol[normColIndex + 0] / 255.0f]==]
[==[(srcCol[normColIndex + 0] - srcColVel[normColIndex + 0] * (1.0f - gConstants.curFrameWeight)) / 255.0f]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/shaders/RSPProcessCS.hlsl"
[==[srcCol[normColIndex + 1] / 255.0f]==]
[==[(srcCol[normColIndex + 1] - srcColVel[normColIndex + 1] * (1.0f - gConstants.curFrameWeight)) / 255.0f]==])
jfg_color_blend_patch("${jfg_capacity_source}/src/shaders/RSPProcessCS.hlsl"
[==[srcCol[normColIndex + 2] / 255.0f]==]
[==[(srcCol[normColIndex + 2] - srcColVel[normColIndex + 2] * (1.0f - gConstants.curFrameWeight)) / 255.0f]==])
