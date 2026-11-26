#ifndef JFG_RT64_DXIL_CACHE_HPP
#define JFG_RT64_DXIL_CACHE_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

struct ID3D12ShaderCacheSession;
namespace plume { struct RenderDevice; }

namespace jfg::renderer {
class DxilPixelCache {
public:
    using Key = std::array<std::uint64_t, 4>;

    DxilPixelCache() = default;
    ~DxilPixelCache();
    DxilPixelCache(const DxilPixelCache&) = delete;
    DxilPixelCache& operator=(const DxilPixelCache&) = delete;
    std::vector<std::uint8_t> find(plume::RenderDevice* device, const Key& key);
    void store(const Key& key, const void* bytecode, std::size_t size) const;

private:
    std::once_flag open_;
    ID3D12ShaderCacheSession* session_ = nullptr;
};
}

#endif
