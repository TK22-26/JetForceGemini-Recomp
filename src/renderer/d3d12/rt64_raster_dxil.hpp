#pragma once

#include <wrl/client.h>
#include "jfg_raster_vertices.hpp"

namespace RT64 {
namespace {
void createSpecializedDxil(RenderDevice* device, const ShaderDescription& desc, bool multisampling,
        const ShaderCompiler& compiler, const std::string& pixelSource,
        std::unique_ptr<RenderShader>& vertexShader, std::unique_ptr<RenderShader>& pixelShader) {
    const bool primitiveDepth = desc.otherMode.cycleType() != G_CYC_COPY && desc.otherMode.zSource() == G_ZS_PRIM;
    const unsigned variant = unsigned(desc.flags.rect) | (unsigned(primitiveDepth) << 1) | (unsigned(desc.flags.smoothShade) << 2);
    const auto& vertex = jfg_raster_vertices[variant];
    vertexShader = device->createShader(vertex.data, vertex.size, "VSMain", RenderShaderFormat::DXIL);

    const void* libraryBytes = multisampling ? RasterPSLibraryMSBlobDXIL : RasterPSLibraryBlobDXIL;
    const auto librarySize = multisampling ? sizeof(RasterPSLibraryMSBlobDXIL) : sizeof(RasterPSLibraryBlobDXIL);
    static const auto regularHash = XXH3_128bits(RasterPSLibraryBlobDXIL, sizeof(RasterPSLibraryBlobDXIL));
    static const auto multisampleHash = XXH3_128bits(RasterPSLibraryMSBlobDXIL, sizeof(RasterPSLibraryMSBlobDXIL));
    const auto libraryHash = multisampling ? multisampleHash : regularHash;
    const auto sourceHash = XXH3_128bits(pixelSource.data(), pixelSource.size());
    const jfg::renderer::DxilPixelCache::Key key{sourceHash.low64, sourceHash.high64, libraryHash.low64, libraryHash.high64};
    auto cached = compiler.pixelCache.find(device, key);
    if (!cached.empty()) {
        pixelShader = device->createShader(cached.data(), cached.size(), "PSMain", RenderShaderFormat::DXIL);
        return;
    }

    using Microsoft::WRL::ComPtr;
    ComPtr<IDxcBlobEncoding> library;
    ComPtr<IDxcBlob> entry, program;
    const auto result = compiler.dxcUtils->CreateBlobFromPinned(libraryBytes, static_cast<UINT32>(librarySize), DXC_CP_ACP, &library);
    if (FAILED(result)) throw std::runtime_error("Unable to load the RT64 pixel shader library");
    compiler.compile(pixelSource, L"PSMain", L"lib_6_3", RenderShaderFormat::DXIL, &entry);
    if (!entry) throw std::runtime_error("Unable to compile the RT64 pixel shader");
    IDxcBlob* libraries[]{entry.Get(), library.Get()};
    const wchar_t* names[]{L"RasterPSEntry", L"RasterPSLibrary"};
    compiler.link(L"PSMain", L"ps_6_3", libraries, names, 2, &program);
    if (!program) throw std::runtime_error("Unable to link the RT64 pixel shader");
    pixelShader = device->createShader(program->GetBufferPointer(), program->GetBufferSize(), "PSMain", RenderShaderFormat::DXIL);
    compiler.pixelCache.store(key, program->GetBufferPointer(), program->GetBufferSize());
}
}
}
