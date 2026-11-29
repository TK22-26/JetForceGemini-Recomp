# Observe real swap-chain result codes without changing renderer behavior.
# The pinned sources remain immutable; extend the generated D3D12 unit and
# substitute a hash-checked Vulkan translation unit in the build tree.
function(jfg_result_replace before after)
    string(FIND "${contents}" "${before}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Pinned renderer diagnostic patch site is missing")
    endif()
    string(REPLACE "${before}" "${after}" contents "${contents}")
    set(contents "${contents}" PARENT_SCOPE)
endfunction()
if(WIN32)
    file(READ "${jfg_rt64_plume_d3d12_generated}" contents)
    jfg_result_replace(
        "        HRESULT res = d3d->Present(syncInterval, flags);"
        "        HRESULT res = d3d->Present(syncInterval, flags);\n        jfg::renderer_result(jfg::GraphicsApi::d3d12, jfg::RendererOperation::present, static_cast<uint32_t>(res));")
    jfg_result_replace(
        "        HRESULT res = d3d->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, swapChainFlags);"
        "        HRESULT res = d3d->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, swapChainFlags);\n        jfg::renderer_result(jfg::GraphicsApi::d3d12, jfg::RendererOperation::resize, static_cast<uint32_t>(res));")
    file(WRITE "${jfg_rt64_plume_d3d12_generated}" "#include \"jfg/renderer/renderer_diagnostics.hpp\"\n${contents}")
endif()
file(READ "${jfg_rt64_root}/src/contrib/plume/plume_vulkan.cpp" contents)
string(REPLACE "\r\n" "\n" contents "${contents}")
string(SHA256 digest "${contents}")
if(NOT digest STREQUAL "70ecc88658c7231497836d15ea9f98d80861a6e991cc6128d40c7ac980193038")
    message(FATAL_ERROR "Pinned Plume Vulkan source changed")
endif()
jfg_result_replace(
    "            res = vkQueuePresentKHR(commandQueue->queue->vk, &presentInfo);"
    "            res = vkQueuePresentKHR(commandQueue->queue->vk, &presentInfo);\n            jfg::renderer_result(jfg::GraphicsApi::vulkan, jfg::RendererOperation::present, static_cast<uint32_t>(res));")
jfg_result_replace(
    "        VkResult res = vkAcquireNextImageKHR(commandQueue->device->vk, vk, UINT64_MAX, interfaceSemaphore->vk, VK_NULL_HANDLE, textureIndex);"
    "        VkResult res = vkAcquireNextImageKHR(commandQueue->device->vk, vk, UINT64_MAX, interfaceSemaphore->vk, VK_NULL_HANDLE, textureIndex);\n        jfg::renderer_result(jfg::GraphicsApi::vulkan, jfg::RendererOperation::acquire, static_cast<uint32_t>(res));")
jfg_result_replace(
    "        VkResult res = vkCreateSwapchainKHR(commandQueue->device->vk, &createInfo, nullptr, &vk);"
    "        VkResult res = vkCreateSwapchainKHR(commandQueue->device->vk, &createInfo, nullptr, &vk);\n        jfg::renderer_result(jfg::GraphicsApi::vulkan, jfg::RendererOperation::resize, static_cast<uint32_t>(res));")
# The pinned Vulkan copy handles uploads and image-to-image copies. Readback
# needs a transfer-source swap image and a buffer destination.
jfg_result_replace([=[        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;]=] [=[        const bool readbackSupported = (surfaceCapabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
        jfg::vulkan_swapchain_readback_available.store(readbackSupported, std::memory_order_relaxed);
        if (readbackSupported) createInfo.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;]=])
jfg_result_replace([=[            vkCmdCopyBufferToImage(vk, srcBuffer->vk, dstTexture->vk, toImageLayout(dstTexture->textureLayout), 1, &imageCopy);
        }
        else {]=] [=[            vkCmdCopyBufferToImage(vk, srcBuffer->vk, dstTexture->vk, toImageLayout(dstTexture->textureLayout), 1, &imageCopy);
        }
        else if ((dstLocation.type == RenderTextureCopyType::PLACED_FOOTPRINT) && (srcLocation.type == RenderTextureCopyType::SUBRESOURCE)) {
            assert(dstBuffer && srcTexture);
            const auto &footprint = dstLocation.placedFootprint;
            const uint32_t block = RenderFormatBlockWidth(footprint.format);
            const uint32_t rowBlocks = (footprint.rowWidth + block - 1) / block;
            const uint32_t rows = (footprint.height + block - 1) / block;
            const uint64_t dstBlock = (uint64_t(dstZ) * rows + dstY / block) * rowBlocks + dstX / block;
            VkBufferImageCopy copy{};
            copy.bufferOffset = footprint.offset + dstBlock * RenderFormatSize(footprint.format);
            copy.bufferRowLength = rowBlocks * block;
            copy.bufferImageHeight = rows * block;
            copy.imageSubresource.aspectMask = toAspectFlags(srcTexture->desc.format, srcTexture->desc.flags);
            copy.imageSubresource.mipLevel = srcLocation.subresource.mipLevel;
            copy.imageSubresource.baseArrayLayer = srcLocation.subresource.arrayIndex;
            copy.imageSubresource.layerCount = 1;
            if (srcBox) {
                copy.imageOffset = { srcBox->left, srcBox->top, srcBox->front };
                copy.imageExtent = { uint32_t(srcBox->right - srcBox->left), uint32_t(srcBox->bottom - srcBox->top), uint32_t(srcBox->back - srcBox->front) };
            }
            else {
                const auto mip = srcLocation.subresource.mipLevel;
                copy.imageExtent = { std::max(1U, uint32_t(srcTexture->desc.width) >> mip),
                    std::max(1U, uint32_t(srcTexture->desc.height) >> mip), std::max(1U, uint32_t(srcTexture->desc.depth) >> mip) };
            }
            vkCmdCopyImageToBuffer(vk, srcTexture->vk, toImageLayout(srcTexture->textureLayout), dstBuffer->vk, 1, &copy);
        }
        else {]=])
jfg_result_replace([=[        return data;
    }

    void VulkanBuffer::unmap]=] [=[        if (readRange && readRange->end > readRange->begin) {
            const VkResult result = vmaInvalidateAllocation(device->allocator, allocation,
                readRange->begin, readRange->end - readRange->begin);
            if (result != VK_SUCCESS) {
                vmaUnmapMemory(device->allocator, allocation);
                return nullptr;
            }
        }
        return data;
    }

    void VulkanBuffer::unmap]=])
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated/rt64/plume_vulkan.cpp")
file(WRITE "${generated}" "#include \"jfg/renderer/renderer_diagnostics.hpp\"\n${contents}")
get_target_property(units plume SOURCES)
set(patched)
set(found FALSE)
foreach(unit IN LISTS units)
    get_filename_component(name "${unit}" NAME)
    if(name STREQUAL "plume_vulkan.cpp")
        list(APPEND patched "${generated}")
        set(found TRUE)
    else()
        list(APPEND patched "${unit}")
    endif()
endforeach()
if(NOT found)
    message(FATAL_ERROR "Pinned Plume Vulkan target source is missing")
endif()
set_property(TARGET plume PROPERTY SOURCES "${patched}")
target_include_directories(plume PRIVATE "${PROJECT_SOURCE_DIR}/include" "${jfg_rt64_root}/src/contrib/plume")
