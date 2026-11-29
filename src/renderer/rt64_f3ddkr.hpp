#pragma once

#include "jfg/renderer/rt64_shell.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace RT64 {
struct Application;
struct Projection;
}

namespace jfg {
struct PresentationSceneIdentity;

// Only viewport projections consume RT64's indexed faces. Rectangles and raw
// triangles use a separate vertex stream, even when their triangle count is nonzero.
std::span<const std::uint32_t> consume_indexed_draw_faces(const RT64::Projection& projection,
    std::uint32_t triangles, std::span<const std::uint32_t> indices, std::size_t& cursor);

struct Rt64F3ddkrStats {
    std::size_t matrix_commands = 0U;
    std::size_t vertex_batches = 0U;
    std::size_t vertices_loaded = 0U;
    std::size_t vertices_finite = 0U;
    std::size_t vertices_in_clip = 0U;
    std::size_t triangle_batches = 0U;
    std::size_t triangles_submitted = 0U;
    std::size_t triangles_drawn = 0U;
    std::size_t dma_display_lists = 0U;
    std::uint32_t color_image_address = 0U;
    std::uint32_t rejected_command_word0 = 0U;
    std::uint32_t rejected_command_word1 = 0U;
    std::uint32_t rejected_command_address = 0U;
    std::uint32_t rejection_reason = 0U;
    std::uint32_t rejection_detail = 0U;
    std::uint32_t rejection_source_address = 0U;
    std::uint32_t rejection_triangle = 0U;
    std::uint64_t loaded_vertices_low = 0U;
    std::uint16_t loaded_vertices_high = 0U;
    std::uint64_t full_sync_microseconds = 0U;
    std::uint64_t history_prepare_microseconds = 0U;
    std::uint64_t rdp_sync_microseconds = 0U;
    std::array<std::uint64_t,5> history_stage_microseconds{};

    std::size_t display_list_branches = 0U;
    std::uint32_t last_display_list_address = 0U;
    std::uint32_t last_display_list_target = 0U;
    std::size_t nested_data_words = 0U;
};

// Rejection reason codes recorded in Rt64F3ddkrStats::rejection_reason.
inline constexpr std::uint32_t kF3ddkrRejectTriangleSource = 1U;
inline constexpr std::uint32_t kF3ddkrRejectTriangleVertexUnloaded = 2U;
inline constexpr std::uint32_t kF3ddkrRejectTriangleVertexIndex = 3U;
inline constexpr std::uint32_t kF3ddkrRejectTriangleTexcoord = 4U;
inline constexpr std::uint32_t kF3ddkrRejectBranchBudget = 5U;
inline constexpr std::uint32_t kF3ddkrRejectReturnStackDepth = 6U;
inline constexpr std::uint32_t kF3ddkrRejectReturnStackUnderflow = 7U;
inline constexpr std::uint32_t kF3ddkrRejectTextureShiftWrap = 9U;
inline constexpr std::uint32_t kF3ddkrRejectMoveMemRange = 10U;

class Rt64F3ddkr final {
public:
    explicit Rt64F3ddkr(RT64::Application& application, bool interpolate = false, std::optional<RendererGameLayout> game_layout = {});
    ~Rt64F3ddkr();
    void reset_interpolation(bool interpolate);
    Rt64F3ddkr(const Rt64F3ddkr&) = delete;
    Rt64F3ddkr& operator=(const Rt64F3ddkr&) = delete;

    void begin(std::span<const std::uint8_t> simulation_rdram, std::uint64_t vi_tick = 0U,
        std::shared_ptr<const PresentationSceneIdentity> identities = {},
        NativeCutscenePrompt prompt = {}, DayNightFog daynight_fog = {}) noexcept;
    void install() noexcept;
    void process_display_list(std::uint32_t address);
    [[nodiscard]] bool complete() const noexcept;
    [[nodiscard]] std::size_t command_count() const noexcept;
    [[nodiscard]] Rt64F3ddkrStats stats() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace jfg
