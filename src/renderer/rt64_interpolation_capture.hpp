#pragma once
#if defined(_WIN32) && defined(_MSC_VER)
#include "plume_d3d12.h"
#include "jfg/runtime/async_diagnostic_file.hpp"
#endif
// Optional, bounded screenshots of actual swapchain frames for interpolation
// qualification. GPU readback changes timing; never use captures as a benchmark.
#include "jfg/renderer/interpolation_bridge.hpp"
#include "common/rt64_plume.h"
#include <string>
#include <filesystem>
#include <system_error>
#include <array>
#include "jfg/renderer/frame_diagnostics_state.hpp"
namespace jfg {
inline std::string interpolation_capture_environment(const char* name) {
#if defined(_MSC_VER)
    char* text = nullptr;
    std::size_t size = 0;
    (void)_dupenv_s(&text, &size, name);
    const std::string result = text == nullptr ? "" : text;
    std::free(text);
    return result;
#else
    const char* text = std::getenv(name);
    return text == nullptr ? "" : text;
#endif
}
// Sample completed swapchain images only when explicitly requested. This
// diagnostic shares the existing synchronous screenshot readback. Use the
// lightweight frame logger for host performance measurements.
// Observe DXGI's last displayed present as well as the application's submit.
// The records keep both IDs because composition can discard submitted frames.
inline void observe_display_statistics(RenderSwapChain* swapchain, std::uint64_t vi,
        const PresentationOutputSample& sample) {
#if defined(_WIN32) && defined(_MSC_VER)
    static const auto path = interpolation_capture_environment("JFG_RT64_DISPLAY_TRACE");
    if (path.empty()) return;
    struct Trace {
        AsyncDiagnosticFile out;
        explicit Trace(const std::string& path) {
            out.open(path,std::ios::binary|std::ios::trunc);
            LARGE_INTEGER hz{};
            if (QueryPerformanceFrequency(&hz)) out << "# qpc_hz=" << hz.QuadPart << '\n';
            out << "qpc,vi,scene,phase,submitted,status,displayed,present_refresh,sync_refresh,sync_qpc\n";
        }
    };
    static thread_local Trace trace(path);
    if (!trace.out) return;
    const auto* native = dynamic_cast<const plume::D3D12SwapChain*>(swapchain);
    if (!native || !native->d3d) return;
    DXGI_FRAME_STATISTICS displayed{};
    UINT submitted = 0;
    const auto count_status = native->d3d->GetLastPresentCount(&submitted);
    const auto status = native->d3d->GetFrameStatistics(&displayed);
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    trace.out << now.QuadPart << ',' << vi << ',' << sample.tick << ',' << sample.frame << ','
        << (SUCCEEDED(count_status) ? submitted : 0U) << ',' << static_cast<uint32_t>(status) << ','
        << displayed.PresentCount << ',' << displayed.PresentRefreshCount << ','
        << displayed.SyncRefreshCount << ',' << displayed.SyncQPCTime.QuadPart << '\n';
#else
    (void)swapchain; (void)vi; (void)sample;
#endif
}

struct MotionTrace {
    static constexpr unsigned columns = 64, rows = 32;
    std::ofstream stream;
    std::array<std::uint8_t, columns * rows> last{};
    std::uint64_t startVI = 0, endVI = 0;
    bool initialized = false;
    MotionTrace() {
        const auto path = interpolation_capture_environment("JFG_RT64_MOTION_TRACE");
        if (path.empty()) return;
        startVI = std::strtoull(interpolation_capture_environment("JFG_RT64_MOTION_FROM_VI").c_str(), nullptr, 10);
        endVI = std::strtoull(interpolation_capture_environment("JFG_RT64_MOTION_TO_VI").c_str(), nullptr, 10);
        if (!endVI || endVI < startVI) return;
        stream.open(path);
        stream << "qpc_us,latest_vi,scene_vi,present_id,phase,sequence,alpha,mean_rgb,bright_fraction,white_fraction,mean_change\n";
    }
    bool active(std::uint64_t vi) const { return stream.is_open() && vi >= startVI && vi <= endVI; }
    void record(const std::uint8_t* bytes, unsigned width, unsigned height, unsigned pitch,
                std::uint64_t vi, std::uint64_t scene, std::uint64_t present, unsigned phase,
                unsigned count, float alpha) {
        unsigned sum=0, bright=0, white=0, difference=0;
        for (unsigned y=0; y<rows; ++y) for (unsigned x=0; x<columns; ++x) {
            // Inner three quarters of the image exclude the side bars. Avoid
            // the HUD and the edges when detecting full-screen flashes.
            const unsigned cx = (2*columns + 6*x + 3)*width/(10*columns);
            const unsigned cy = (2*rows + 6*y + 3)*height/(10*rows);
            const auto* sample=bytes+std::size_t(cy)*pitch+std::size_t(cx)*4;
            const unsigned luma=(unsigned(sample[0])+sample[1]+sample[2])/3;
            const auto i=y*columns+x;
            sum+=luma; bright+=luma>110; white+=luma>220;
            difference+=unsigned(std::abs(int(luma)-int(last[i]))); last[i]=std::uint8_t(luma);
        }
        constexpr double samples=columns*rows;
        stream << frame_clock_us() << ',' << vi << ',' << scene << ',' << present << ',' << phase
               << ',' << count << ',' << alpha << ',' << sum/samples << ',' << bright/samples
               << ',' << white/samples << ',' << (initialized ? difference/samples : 0.0) << '\n';
        initialized=true;
    }
};
inline MotionTrace& motion_trace() { static MotionTrace state; return state; }
struct InterpolationCapture {
    std::unique_ptr<RenderBuffer> buffer;
    std::string filename;
    unsigned width = 0, height = 0, pitch = 0;
    std::uint64_t vi = 0, scene = 0, present = 0;
    unsigned phase = 0, sequence = 0;
    float alpha = 0.0f;
    bool measure = false;
};
inline std::unique_ptr<InterpolationCapture> begin_interpolation_capture(
        RenderDevice* device, RenderCommandList* commands, RenderTexture* texture,
        unsigned width, unsigned height, std::uint64_t present, unsigned frame, std::uint64_t scene = 0) {
    static const auto directory = interpolation_capture_environment("JFG_RT64_FRAME_SEQUENCE");
    static const auto first = std::strtoull(
        interpolation_capture_environment("JFG_RT64_CAPTURE_FROM").c_str(), nullptr, 10);
    static const auto firstScene = std::strtoull(
        interpolation_capture_environment("JFG_RT64_CAPTURE_SCENE_FROM").c_str(), nullptr, 10);
    static unsigned captured = 0;
    // Optional event trigger: a harness creates this file when the effect to
    // inspect appears; every frame of the following six distinct source
    // scenes is then captured (scene boundaries separate held from
    // interpolated motion).
    static const auto trigger = interpolation_capture_environment("JFG_RT64_CAPTURE_TRIGGER");
    static bool triggered = false;
    static std::uint64_t lastScene = 0;
    static unsigned triggerPolls = 0, scenesAfterTrigger = 0;
    if (!trigger.empty() && !triggered && scene != 0 && (++triggerPolls % 16U) == 0U) {
        std::error_code missing;
        triggered = std::filesystem::exists(trigger, missing);
        lastScene = scene;
    }
    if (triggered && scene != lastScene) { lastScene = scene; ++scenesAfterTrigger; }
    const bool inRange = triggered ? (scenesAfterTrigger >= 1U && scenesAfterTrigger <= 6U) :
        firstScene != 0 ? (scene >= firstScene && scene-firstScene < 6) :
        (trigger.empty() && present >= first && present-first < 4);
    static const bool traceEnabled = !interpolation_capture_environment("JFG_RT64_MOTION_TRACE").empty();
    const auto vi = traceEnabled ? frame_diagnostic_state().vi.load(std::memory_order_relaxed) : 0U;
    const bool measure = traceEnabled && motion_trace().active(vi);
    const bool screenshot = !directory.empty() && inRange && captured < 64 && frame < 16;
    if ((!screenshot && !measure) || width == 0 || height == 0 || width > 8192 || height > 8192)
        return nullptr;
    if (screenshot) ++captured;
    auto result = std::make_unique<InterpolationCapture>();
    result->width = width;
    result->height = height;
    result->pitch = ((width * 4U + 255U) / 256U) * 256U;
    result->measure = measure;
    if (measure) {
        const auto output = current_capture_output();
        result->vi=vi; result->scene=scene; result->present=present; result->phase=frame;
        result->sequence=output.count; result->alpha=output.alpha;
    }
    if (screenshot) result->filename = directory + "/" + std::to_string(present) + "-" + std::to_string(frame) + ".ppm";
    result->buffer = device->createBuffer(RenderBufferDesc::ReadbackBuffer(
        std::size_t(result->pitch) * height));
    if (!result->buffer) return nullptr;
    commands->barriers(RenderBarrierStage::COPY,
        RenderBufferBarrier(result->buffer.get(), RenderBufferAccess::WRITE));
    commands->barriers(RenderBarrierStage::COPY,
        RenderTextureBarrier(texture, RenderTextureLayout::COPY_SOURCE));
    commands->copyTextureRegion(RenderTextureCopyLocation::PlacedFootprint(
        result->buffer.get(), RenderFormat::B8G8R8A8_UNORM, width, height, 1U,
        result->pitch / 4U), RenderTextureCopyLocation::Subresource(texture));
    commands->barriers(RenderBarrierStage::ALL,
        RenderTextureBarrier(texture, RenderTextureLayout::COLOR_WRITE));
    return result;
}
inline void finish_interpolation_capture(const std::unique_ptr<InterpolationCapture>& capture) {
    if (!capture) return;
    const RenderRange range(0U, std::size_t(capture->pitch) * capture->height);
    const auto* bytes = static_cast<const unsigned char*>(capture->buffer->map(0U, &range));
    if (!bytes) return;
    if (capture->measure) motion_trace().record(bytes,capture->width,capture->height,capture->pitch,
        capture->vi,capture->scene,capture->present,capture->phase,capture->sequence,capture->alpha);
    if (capture->filename.empty()) { capture->buffer->unmap(); return; }
    std::ofstream output(capture->filename, std::ios::binary);
    output << "P6\n" << capture->width << ' ' << capture->height << "\n255\n";
    for (unsigned y = 0; y < capture->height; ++y)
        for (unsigned x = 0; x < capture->width; ++x) {
            const auto* pixel = bytes + std::size_t(y)*capture->pitch + x*4U;
            const char rgb[] = {static_cast<char>(pixel[2]),
                static_cast<char>(pixel[1]), static_cast<char>(pixel[0])};
            output.write(rgb, 3);
        }
    capture->buffer->unmap();
}
} // namespace jfg
