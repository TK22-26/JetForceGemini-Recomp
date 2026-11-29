#include "rt64_dxil_cache.hpp"
#include "plume_d3d12.h"
#include "xxHash/xxh3.h"
#include <cstring>
#include <wrl/client.h>

namespace jfg::renderer {
#if defined(__ID3D12Device9_INTERFACE_DEFINED__)
namespace {
constexpr std::size_t max_shader_bytes = 1024 * 1024;
constexpr GUID cache_id{0x4008730b, 0xaf73, 0x40e3, {0xa3, 0x83, 0x9b, 0x3a, 0x17, 0x82, 0xde, 0xbe}};

bool valid_container(const std::uint8_t* data, std::size_t size) {
    if (size < 32 || std::memcmp(data, "DXBC", 4) != 0) return false;
    std::uint32_t declared;
    std::memcpy(&declared, data + 24, sizeof(declared));
    return declared == size;
}
}

DxilPixelCache::~DxilPixelCache() {
    if (session_) session_->Release();
}

std::vector<std::uint8_t> DxilPixelCache::find(plume::RenderDevice* device, const Key& key) {
    std::call_once(open_, [this, device] {
        Microsoft::WRL::ComPtr<ID3D12Device9> native;
        if (FAILED(static_cast<plume::D3D12Device*>(device)->d3d->QueryInterface(IID_PPV_ARGS(&native)))) return;
        D3D12_SHADER_CACHE_SESSION_DESC desc{};
        desc.Identifier = cache_id;
        desc.Version = JFG_DXIL_CACHE_VERSION;
        desc.Mode = D3D12_SHADER_CACHE_MODE_DISK;
        desc.MaximumInMemoryCacheSizeBytes = 4 * 1024 * 1024;
        desc.MaximumValueFileSizeBytes = 64 * 1024 * 1024;
        native->CreateShaderCacheSession(&desc, IID_PPV_ARGS(&session_));
    });
    if (!session_) return {};
    UINT size = 0;
    const auto result = session_->FindValue(key.data(), sizeof(key), nullptr, &size);
    if ((FAILED(result) && result != DXGI_ERROR_MORE_DATA) ||
        size < 32 + sizeof(std::uint64_t) || size > max_shader_bytes + sizeof(std::uint64_t)) return {};
    std::vector<std::uint8_t> data(size);
    if (FAILED(session_->FindValue(key.data(), sizeof(key), data.data(), &size)) || size != data.size()) return {};
    const auto shader_size = size - sizeof(std::uint64_t);
    std::uint64_t digest;
    std::memcpy(&digest, data.data() + shader_size, sizeof(digest));
    if (!valid_container(data.data(), shader_size) || XXH3_64bits(data.data(), shader_size) != digest) return {};
    data.resize(shader_size);
    return data;
}

void DxilPixelCache::store(const Key& key, const void* bytecode, std::size_t size) const {
    const auto* bytes = static_cast<const std::uint8_t*>(bytecode);
    if (!session_ || size > max_shader_bytes || !valid_container(bytes, size)) return;
    std::vector<std::uint8_t> data(size + sizeof(std::uint64_t));
    const auto digest = XXH3_64bits(bytes, size);
    std::memcpy(data.data(), bytes, size);
    std::memcpy(data.data() + size, &digest, sizeof(digest));
    session_->StoreValue(key.data(), sizeof(key), data.data(), static_cast<UINT>(data.size()));
}
#else
DxilPixelCache::~DxilPixelCache() = default;
std::vector<std::uint8_t> DxilPixelCache::find(plume::RenderDevice*, const Key&) { return {}; }
void DxilPixelCache::store(const Key&, const void*, std::size_t) const {}
#endif
}
