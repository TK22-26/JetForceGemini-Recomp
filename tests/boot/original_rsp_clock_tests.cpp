#include "../../src/boot/rcp/original_rsp_clock.hpp"
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <source_location>

namespace {
void check(bool condition, std::source_location at = std::source_location::current()) {
    if (!condition) {
        std::cerr << "Check failed at " << at.file_name() << ':' << at.line() << '\n';
        std::abort();
    }
}
using SpImage = std::array<std::uint8_t, 8192>;
using Ram = std::array<std::byte, 8192>;
void word(SpImage& image, unsigned address, std::uint32_t value) {
    std::memcpy(image.data() + address, &value, sizeof(value));
}
std::uint32_t li(unsigned rt, unsigned value) { return 0x34000000U | rt << 16 | value; }
std::uint32_t mtc0(unsigned rt, unsigned rd) { return 0x40800000U | rt << 16 | rd << 11; }
std::uint32_t mfc0(unsigned rt, unsigned rd) { return 0x40000000U | rt << 16 | rd << 11; }
void program(SpImage& image, std::initializer_list<std::uint32_t> instructions) {
    unsigned pc = 4096;
    for (auto iw : instructions) { word(image, pc, iw); pc += 4; }
}
JfgRspMeasurement execute(jfg::boot::OriginalRspClock& device, const SpImage& image,
                          Ram& ram, const JfgDpcState* display = nullptr) {
    device.start(image, ram, 0, 0x40, display, 150);
    JfgRspMeasurement measured{};
    auto progress = device.advance(UINT32_MAX, measured);
    check(progress.ok && progress.complete && progress.cycles == measured.break_cycles);
    return measured;
}
} // namespace

int main() {
    // Split two generations of a raster snapshot. Mutating another page in
    // the same group must preserve the old cells, even after its parent dies.
    {
        constexpr auto page = JFG_RASTER_PAGE_CELLS;
        auto root = jfg_raster_fork(nullptr);
        JfgRasterTarget parent{root, nullptr, 8388608, 0};
        auto value = [](JfgRasterTarget& target, unsigned address) -> std::uint16_t& {
            auto cells = jfg_raster_write_page(&target, address);
            check(cells && !target.failed);
            return cells[address % JFG_RASTER_PAGE_CELLS].value;
        };
        value(parent, page - 1) = 11;
        value(parent, page) = 12;
        value(parent, 32 * page) = 13;
        JfgRasterTarget child{jfg_raster_fork(root), nullptr, parent.size, 0};
        value(child, page) = 22;
        JfgRasterTarget sibling{jfg_raster_fork(root), nullptr, parent.size, 0};
        JfgRasterTarget grandchild{jfg_raster_fork(child.memory), nullptr, parent.size, 0};
        value(parent, page - 1) = 31;
        value(child, 32 * page) = 33;
        jfg_raster_release(root);
        jfg_raster_release(child.memory);
        check(value(sibling, page - 1) == 11 && value(sibling, page) == 12);
        check(value(grandchild, page) == 22 && value(grandchild, 32 * page) == 13);
        jfg_raster_release(sibling.memory);
        jfg_raster_release(grandchild.memory);
    }
    // A triangle only one quarter-line high still visits the two boundary
    // pixels. A center-of-pixel approximation discarded this entire row.
    JfgDisplayWork coverage{};
    coverage.scissor[2] = 320 * 4;
    coverage.scissor[3] = 240 * 4;
    coverage.packet[0] = (std::uint64_t{0x08800005} << 32) | (5U << 16) | 4U;
    coverage.packet[1] = std::uint64_t{8U << 16} << 32;
    coverage.packet[2] = std::uint64_t{7U << 16} << 32;
    coverage.packet[3] = coverage.packet[1];
    jfg_display_issue(&coverage, 4, 0);
    check(coverage.spans == 1 && coverage.pixels == 2);
    coverage.field_enable = 1;
    coverage.field_odd = 0;
    jfg_display_issue(&coverage, 4, 0);
    check(coverage.spans == 1 && coverage.pixels == 2);
    // Four 32-bit pixels on each of two scanlines use four fill transfers.
    JfgDisplayWork fill{};
    fill.scissor[2] = 320 * 4;
    fill.scissor[3] = 240 * 4;
    fill.packet[0] = std::uint64_t{0x3f18013f} << 32;
    jfg_display_issue(&fill, 1, 0);
    fill.packet[0] = std::uint64_t{0x2f300000} << 32;
    jfg_display_issue(&fill, 1, 0);
    fill.packet[0] = std::uint64_t{0x3600c004} << 32;
    const auto issued = jfg_display_issue(&fill, 1, 0);
    check(fill.spans == 2 && fill.pixels == 8 && fill.ready - issued == 5);
    JfgDisplayWork load{};
    load.texture_bits = 16;
    load.packet[0] = (std::uint64_t{0x33} << 56) | (31U << 12);
    auto begin_load = jfg_display_issue(&load, 1, 0);
    check(load.tex_bytes == 64 && load.ready - begin_load == 43);
    load.texture_bits = 32;
    load.packet[0] = (std::uint64_t{0x33} << 56) | (63U << 12);
    begin_load = jfg_display_issue(&load, 1, 0);
    check(load.tex_bytes == 320 && load.ready - begin_load == 125);
    // A partial RGBA16 fill crosses a copy-on-write page. Each half of
    // the fill word has its own hidden bits and original CPU input.
    {
        constexpr unsigned base = JFG_RASTER_PAGE_CELLS - 4;
        Ram image{};
        for (unsigned x = 0; x < 8; ++x) {
            const auto source = static_cast<std::uint16_t>(0x80U + x);
            std::memcpy(image.data() + ((base + x) ^ 1U) * 2U, &source, sizeof(source));
        }
        auto memory = jfg_raster_fork(nullptr);
        check(memory != nullptr);
        JfgRasterTarget target{memory, reinterpret_cast<const std::uint8_t*>(image.data()), image.size(), 0};
        JfgDisplayWork work{};
        work.color = base * 2;
        work.width = 16;
        work.color_bits = 16;
        work.scissor[2] = 16 * 4;
        work.scissor[3] = 4;
        work.mode = std::uint64_t{3} << 52;
        work.fill_color = 0x1234abcd;
        work.packet[0] = (std::uint64_t{0x36} << 56) | (std::uint64_t{6 * 4} << 44) | (4U << 12);
        jfg_display_issue_memory(&work, 1, 0, &target, 0);
        for (unsigned x = 0; x < 8; ++x) {
            const unsigned address = base + x;
            const auto page = jfg_raster_write_page(&target, address);
            check(page && !target.failed);
            const auto& cell = page[address % JFG_RASTER_PAGE_CELLS];
            if (x == 0 || x == 7) {
                check(cell.valid == 0);
            } else {
                check(cell.valid == 2 && cell.source == 0x80U + x);
                check(cell.value == ((x & 1U) ? 0xabcd : 0x1234));
                check(cell.hidden == ((x & 1U) ? 3U : 0U));
            }
        }
        jfg_raster_release(memory);
    }
    // Independent branches of the display state see the original depth clear.
    // Drawing closer in one branch changes which subsequent writes reach RAM.
    {
        Ram image{};
        auto release = &jfg_raster_release;
        using Memory = std::unique_ptr<JfgRasterMemory, decltype(release)>;
        Memory cleared(jfg_raster_fork(nullptr), release);
        JfgRasterTarget target{cleared.get(), reinterpret_cast<const std::uint8_t*>(image.data()), image.size(), 0};
        JfgDisplayWork work{};
        work.scissor[2] = 16 * 4;
        work.scissor[3] = 4 * 4;
        auto issue = [&](unsigned op, std::uint64_t payload) {
            work.packet[0] = (std::uint64_t{op} << 56) | payload;
            jfg_display_issue_memory(&work, 1, 0, &target, 0);
            check(!target.failed);
        };
        constexpr auto rectangle = std::uint64_t{(15 * 4 << 12) | (3 * 4)} << 32;
        constexpr auto rgba16 = std::uint64_t{(2 << 19) | 15} << 32;
        issue(0x3f, rgba16 | 0x200);
        issue(0x3e, 0x200);
        issue(0x2f, std::uint64_t{3} << 52);
        issue(0x37, 0xfffcfffc);
        issue(0x36, rectangle);
        issue(0x3f, rgba16 | 0x400);
        issue(0x2f, (std::uint64_t{1} << 52) | 0x7c);
        auto draw = [&](unsigned z) {
            const auto before = work.depth_write_beats;
            issue(0x2e, (z << 16) | 1);
            issue(0x36, std::uint64_t{(16 * 4 << 12) | (4 * 4)} << 32);
            return work.depth_write_beats - before;
        };
        Memory fork(jfg_raster_fork(cleared.get()), release);
        target.memory = fork.get();
        check(draw(0x1000) == 16);
        check(draw(0x7000) == 0);
        target.memory = cleared.get();
        check(draw(0x7000) == 16);
        check(image == Ram{});
    }
    jfg::boot::OriginalRspClock device;
    Ram ram{};
    // Count from the same straight-line prologue to BREAK. Independent SU
    // and VU instructions can issue together. A dependent VU read waits
    // three clocks, and a scalar load result waits two.
    auto clocks = [&](std::initializer_list<std::uint32_t> body, unsigned repeats = 1) {
        SpImage image{};
        unsigned pc = 4096 + 4 * 4;
        for (unsigned i = 0; i < repeats; ++i) {
            for (auto instruction : body) {
                word(image, pc, instruction);
                pc += 4;
            }
        }
        word(image, pc + 12, 13); // BREAK after a common three-NOP suffix
        return execute(device, image, ram).break_cycles;
    };
    constexpr auto addiu = 0x25080001U;
    constexpr auto vor = 0x4a0208eaU; // v3 = v1 | v2
    constexpr auto vor_dep = 0x4a02186aU; // v1 = v3 | v2
    check(clocks({addiu, vor}, 16) == clocks({addiu}, 16));
    check(clocks({vor, vor_dep}, 8) == clocks({vor}, 16) + 15 * 3);
    check(clocks({0x8c010000, 0x00201021}) == clocks({0x8c010000, 0x00401021}) + 2);
    check(clocks({0x8c010000, 0, 0xac020004}) == clocks({0x8c010000, 0, 0}) + 1);
    // Both paths fetch exactly the same instructions. BEQ $0,$0,+1
    // refills the pipe even when its target is also the fallthrough PC.
    check(clocks({0x10000001, 0, addiu}, 8) == clocks({0x14000001, 0, addiu}, 8) + 8);
    // A cached group can end in a branch paired with a vector instruction.
    // The preceding scalar write makes BNE taken and BEQ untaken. Both
    // targets are the fallthrough address and both execute their delay slot.
    constexpr auto set_r8 = 0x24080001U;
    check(clocks({addiu, addiu, addiu, set_r8, vor, 0x15000001U, 0, addiu}, 8) ==
          clocks({addiu, addiu, addiu, set_r8, vor, 0x11000001U, 0, addiu}, 8) + 8);
    // Exercise both an in-page DMA and the cross-page fallback. The guest
    // changes half of the first word after the read, exposing a reversed
    // word order even if the two DMA directions make the same mistake.
    for (unsigned destination : {0x500U, 0xff8U}) {
        SpImage transfer{};
        Ram memory{};
        memory.fill(std::byte{0xa5});
        for (unsigned i = 0; i < 32; ++i)
            memory[0x180 + i] = static_cast<std::byte>(i * 7U);
        word(transfer, 0xff8, destination - 4);
        word(transfer, 0xffc, 40);
        program(transfer, {
            li(1, 0x200), mtc0(1, 0), li(1, 0x183), mtc0(1, 1), li(1, 31), mtc0(1, 2),
            mfc0(2, 6), 0, 0x1440fffd, 0, // wait for SP_DMA_BUSY to clear
            0x8c020200, 0, 0x38421234, 0xac020200, // LW, XORI, SW
            li(1, 0x200), mtc0(1, 0), li(1, destination + 1), mtc0(1, 1),
            li(1, 31), mtc0(1, 3), mfc0(2, 6), 0, 0x1440fffd, 0,
            li(1, 0x1000), mtc0(1, 4), 13});
        const auto output = execute(device, transfer, memory);
        check(output.read_words == 8 && output.written_words == 8 && output.yield_size == 40);
        std::array<std::uint8_t, 40> expected;
        expected.fill(0xa5);
        std::memcpy(expected.data() + 4, memory.data() + 0x180, 32);
        expected[4] ^= 0x34;
        expected[5] ^= 0x12;
        check(std::memcmp(output.yield_data, expected.data(), expected.size()) == 0);
    }
    SpImage graphics{};
    // Two synthetic FullSyncs in DMEM. The second segment deliberately
    // depends on the existing XBUS source and command pointer.
    word(graphics, 0x200, 0xe9000000);
    word(graphics, 0x208, 0xe9000000);
    program(graphics, {li(1,2), mtc0(1,11), li(1,0x200), mtc0(1,8), li(1,0x208), mtc0(1,9),
                       li(1,0x4000), mtc0(1,4), 0x0000000d});
    const auto first = execute(device, graphics, ram);
    // Submit identical FullSync words through the SP's DPC registers.
    // Only the RDRAM command source competes with CPU traffic on the memory bus.
    {
        constexpr unsigned count = 32;
        auto run_stream = [&](bool xbus, unsigned cost) {
            SpImage image{};
            Ram memory{};
            const std::uint32_t sync = 0xe9000000;
            for (unsigned i = 0; i < count; ++i) {
                word(image, 0x200 + 8*i, sync);
                std::memcpy(memory.data() + 0x200 + 8*i, &sync, sizeof(sync));
            }
            program(image, {li(1, xbus ? 2 : 1), mtc0(1,11), li(1,0x200), mtc0(1,8),
                            li(1,0x200 + 8*count), mtc0(1,9), 13});
            auto sample = [](void* user, std::uint32_t, JfgRdramPressure* output) -> int {
                *output = {};
                output->command_bank[0] = *static_cast<const unsigned*>(user);
                return 1;
            };
            JfgRspMeasurement measured{};
            check(jfg_measure_rsp_with_bus(image.data(), 0, 0x40,
                reinterpret_cast<const std::uint8_t*>(memory.data()), memory.size(), UINT32_MAX, 1,
                nullptr, 0, nullptr, nullptr, nullptr, nullptr, nullptr, sample, &cost, &measured));
            check(measured.packets == count && measured.full_sync_commands == count);
            return measured.full_sync_cycles;
        };
        check(run_stream(true, 2000) == run_stream(true, 0));
        check(run_stream(false, 2000) == run_stream(false, 0) + 2*count);
    }
    // Both rectangles are submitted together. The second waits behind a long
    // fill and sees the CPU transfers present when the DP can begin drawing it.
    {
        SpImage image{};
        unsigned address = 0x200;
        auto command = [&](std::uint32_t hi, std::uint32_t lo = 0) {
            word(image, address, hi);
            word(image, address + 4, lo);
            address += 8;
        };
        command(0x3f18013f);                            // RGBA32, 320 pixels
        command(0x2d000000, (320U * 4 << 12) | 240U * 4);
        command(0x2f300000);                            // fill cycle
        command(0x36000000 | (319U * 4 << 12) | 159U * 4);
        command(0x3600c004);                            // four writes
        command(0x29000000);                            // FullSync
        program(image, {li(1,2), mtc0(1,11), li(1,0x200), mtc0(1,8),
                        li(1,address), mtc0(1,9), mfc0(1,4), 0, 0x30210080,
                        0x1020fffc, 0, 13});
        auto run_fills = [&](int late_cost) {
            auto sample = [](void* user, std::uint32_t tick, JfgRdramPressure* p) -> int {
                *p = {};
                p->separate_clients = 1;
                if (tick >= JFG_RDRAM_FIRST_WINDOW) p->fill_write = *static_cast<int*>(user);
                return 1;
            };
            JfgRspMeasurement out{};
            check(jfg_measure_rsp_with_bus(image.data(), 0, 0x40,
                reinterpret_cast<const std::uint8_t*>(ram.data()), ram.size(), 50000, 1,
                nullptr, 0, nullptr, nullptr, nullptr, nullptr, nullptr, sample, &late_cost, &out));
            check(out.packets == 6 && out.full_sync_commands == 1 && out.break_cycles > 50000);
            check(out.full_sync_cycles > JFG_RDRAM_FIRST_WINDOW && out.full_sync_cycles < 50000);
            return out.full_sync_cycles;
        };
        check(run_fills(2000) == run_fills(0) + 2 * 4);
    }
    const auto retained = device.retain_launch_memory();
    check(retained->size() == ram.size());
    check(first.signals == 4 && first.set_signals == 4 && first.clear_signals == 0 && first.packets == 1 && first.full_sync_cycles > 0 &&
          (first.display_after_break.regs[3] & 1) && first.display_after_break.regs[2] == 0x208);

    SpImage audio{};
    program(audio, {li(1,0x4000), mtc0(1,4), 0x0000000d});
    const auto intervening = execute(device, audio, ram, &first.display_after_break);
    // Audio now owns the device. Resume against the original graphics image
    // after the renderer has released its copy. Patch only the saved area.
    const std::array<std::byte, 2> patch{std::byte{0x35}, std::byte{0x48}};
    device.start(audio, std::as_bytes(std::span(*retained)), 0, 0x40, nullptr,
                 0, false, 120, patch);
    JfgRspMeasurement patched_result{};
    check(device.advance(UINT32_MAX, patched_result).ok);
    const auto patched = device.retain_launch_memory();
    check((*retained)[120] == std::byte{0} && (*patched)[120] == patch[0] && (*patched)[121] == patch[1]);
    auto shared = std::make_shared<const std::vector<std::byte>>(ram.begin(), ram.end());
    device.start(audio, *shared, 0, 0x40, nullptr, 0, false, 0, {}, {}, {}, shared);
    check(device.advance(UINT32_MAX, patched_result).ok && device.retain_launch_memory() == shared);
    device.start(audio, *shared, 0, 0x40, nullptr, 0, false, 120, patch, {}, {}, shared);
    check(device.advance(UINT32_MAX, patched_result).ok);
    check(device.retain_launch_memory() != shared && (*shared)[120] == std::byte{0});
    check(intervening.packets == 0 && intervening.full_sync_cycles == 0 &&
          intervening.display_after_break.regs[2] == 0x208);
    program(graphics, {li(1,0x210), mtc0(1,9), li(1,0x4000), mtc0(1,4), 0x0000000d});
    const auto resumed = execute(device, graphics, ram, &intervening.display_after_break);
    check(resumed.packets == 1 && resumed.full_sync_cycles > 0 && resumed.signals == 4);

    // Recompute a prediction when the guest requests a yield during a
    // running task. Only the current prediction may publish its result.
    SpImage loop{};
    program(loop, {mfc0(1,4), 0, 0x30210080U, 0x1020fffcU, 0, li(1,0x5000), mtc0(1,4), 0x0000000d});
    word(loop, 0xff8, 0x400);
    word(loop, 0xffc, 8);
    device.start(loop, ram, 0, 0x40, nullptr, 0);
    JfgRspMeasurement result{};
    const auto prior = device.advance(4095, result);
    check(!prior.complete && prior.cycles >= 4096);
    device.request_yield(8192);
    const auto yielded = device.advance(UINT32_MAX, result);
    check(yielded.ok && yielded.complete && result.break_cycles >= 8192 &&
          result.break_cycles < 8256 && result.signals == 7 && result.yield_size == 8);
    // A late request must reproduce a complete replay, including the exact
    // break, original signals, every counter and the bytes DMA'd on yield.
    device.start(loop, ram, 0, 0x40, nullptr, 0);
    check(!device.advance(131071, result).complete);
    device.request_yield(131099);
    check(device.advance(UINT32_MAX, result).ok && result.reused_cycles == 131072);
    JfgRspMeasurement cold{};
    check(jfg_measure_original_rsp(loop.data(), 0, 0x40,
        reinterpret_cast<const std::uint8_t*>(ram.data()), ram.size(), 131099, 1,
        nullptr, 0, nullptr, nullptr, &cold) != 0);
    result.reused_cycles = 0;
    check(std::memcmp(&cold, &result, sizeof(cold)) == 0);
    // A large live framebuffer used to fill the history near launch. Exercise
    // a late preemption after speculative execution has run past the request.
    {
        constexpr unsigned late_yield = 1942085;
        std::vector<std::uint8_t> memory(512 * 1024);
        std::unique_ptr<JfgRasterMemory, decltype(&jfg_raster_release)> raster(
            jfg_raster_fork(nullptr), &jfg_raster_release);
        check(raster != nullptr);
        JfgRasterTarget target{raster.get(), memory.data(), memory.size(), 0};
        for (unsigned page = 0; page < 96; ++page) {
            check(jfg_raster_write_page(&target, page * JFG_RASTER_PAGE_CELLS) != nullptr);
        }
        std::unique_ptr<JfgRspHistory, decltype(&jfg_rsp_history_destroy)> history(
            jfg_rsp_history_create(), &jfg_rsp_history_destroy);
        check(history != nullptr);
        auto cancel_speculation = [](void*, std::uint32_t cycles, std::uint32_t) -> int {
            return cycles < 2100000;
        };
        auto measure = [&](unsigned tick, JfgRspProgress progress, JfgRspHistory* saved,
                           JfgRspMeasurement& output) {
            return jfg_measure_rsp_with_raster(loop.data(), 0, 0x40, memory.data(), memory.size(),
                tick, 1, nullptr, 0, progress, nullptr, saved, raster.get(), nullptr, &output);
        };
        check(!measure(UINT32_MAX, cancel_speculation, history.get(), result));
        check(measure(late_yield, nullptr, history.get(), result));
        check(result.reused_cycles >= 1500000 && result.reused_cycles <= late_yield);
        check(measure(late_yield, nullptr, nullptr, cold));
        result.reused_cycles = 0;
        check(std::memcmp(&cold, &result, sizeof(cold)) == 0);
    }
    {
        JfgDisplayWork draw = fill;
        const auto before = draw.ready;
        jfg_display_issue_bus(&draw, 1, before, nullptr, 0, {0, 2000});
        check(draw.ready - before == 5 + 4 * 2); // command issue, fill and four writes
        JfgRdramPressure banks{};banks.banked=1;banks.bank[0]=100;banks.bank[1]=400;
        check(jfg_rdram_bank_cost(&banks, 0xffff8, 3) == 900);
        JfgDisplayWork commands{};
        JfgRdramPressure competing{};
        competing.command_read = 100;
        competing.command_bank[1] = 700;
        jfg_display_fetch_word(&commands, 0xffff8, &competing);
        jfg_display_fetch_word(&commands, 0x100000, &competing);
        jfg_display_issue_bus(&commands, 2, 20, nullptr, 0, competing);
        check(commands.ready == 22 && commands.command_fetch_milliclocks == 900);
        jfg_display_fetch_word(&commands, 0x200000, &competing);
        jfg_display_issue_bus(&commands, 1, 0, nullptr, 0, competing);
        check(commands.ready == 24 && commands.command_fetch_milliclocks == 0);
        jfg_display_issue_bus(&commands, 1, 0, nullptr, 1, competing);
        check(commands.ready == 25); // XBUS fetched its command from DMEM.
        jfg::boot::RdramTraffic idle{};idle.detailed=true;
        jfg::boot::RdramBusClock physical(idle, 0);
        auto traffic=idle;traffic.banks[1]={12000, 8000};
        physical.observe(JFG_RDRAM_WINDOW,traffic);
        std::atomic<bool> active{};JfgRdramPressure local{};
        check(physical.at(JFG_RDRAM_WINDOW,active,local) && local.bank[0]==0 &&
              local.bank[1]==55*12000/JFG_RDRAM_WINDOW && local.raster_write>0 && local.dma_override);
        // Independent traffic from another bank has different costs for a
        // framebuffer write and a texture read, as seen by the physical DPC.
        auto pressure_for = [&](bool write) {
            auto requests = idle;
            if (write) requests.banks[1].write = 1000ULL * JFG_RDRAM_WINDOW;
            else requests.banks[1].read = 1000ULL * JFG_RDRAM_WINDOW;
            jfg::boot::RdramBusClock clock(idle, 0);
            clock.observe(JFG_RDRAM_WINDOW, requests, 0);
            JfgRdramPressure pressure{};
            check(clock.at(JFG_RDRAM_WINDOW, active, pressure));
            return pressure;
        };
        const auto reading = pressure_for(false), writing = pressure_for(true);
        check(reading.fill_write > writing.fill_write && reading.texture_read < writing.texture_read);
        jfg::boot::RdramBusClock field(idle, 0);
        JfgRdramPressure blank{}, visible{}, loaded{};
        check(field.at(0, active, blank));
        field.observe(JFG_RDRAM_WINDOW, idle, 1024);
        check(field.at(JFG_RDRAM_WINDOW, active, visible));
        check(blank.texture_override && visible.texture_read > blank.texture_read);
        field.observe(2 * JFG_RDRAM_WINDOW, traffic, 0);
        check(field.at(2 * JFG_RDRAM_WINDOW, active, loaded));
        check(loaded.texture_read < visible.texture_read && loaded.bank[1] == local.bank[1]);
        JfgDisplayWork tex{};
        tex.packet[0] = (std::uint64_t{0xfd100000} << 32);
        jfg_display_issue(&tex, 1, 0);
        tex.packet[0] = (std::uint64_t{0xf3000000} << 32) | (31U << 12);
        auto reference = tex;
        JfgRdramPressure isolated{};
        isolated.texture_override = 1;
        isolated.texture_read = 2000;
        jfg_display_issue_bus(&tex, 1, 0, nullptr, 0, isolated);
        jfg_display_issue(&reference, 1, 0);
        check(tex.ready - reference.ready == 16 && tex.tex_bytes == 64);
        tex.packet[0] = reference.packet[0] = (std::uint64_t{0xe7000000} << 32);
        jfg_display_issue_bus(&tex, 1, 0, nullptr, 0, isolated);
        jfg_display_issue(&reference, 1, 0);
        check(tex.ready - reference.ready == 16); // A sync issues without a texture transfer.
        auto bus = std::make_shared<jfg::boot::RdramBusClock>(jfg::boot::RdramTraffic{}, 0);
        std::atomic<bool> cancelled{};
        JfgRdramPressure p{};
        check(bus->at(0, cancelled, p) && p.read == -300);
        check(!bus->needs_sample(JFG_RDRAM_FIRST_WINDOW - 1));
        check(bus->needs_sample(JFG_RDRAM_FIRST_WINDOW));
        check(!bus->at(JFG_RSP_CYCLE_LIMIT + 3 * JFG_RDRAM_WINDOW, cancelled, p));
        bus->observe(JFG_RDRAM_WINDOW, {400, 80, 20, 10});
        check(bus->at(JFG_RDRAM_WINDOW, cancelled, p) && p.read > 0);
        const auto saved = p.read;
        bus->observe(3 * JFG_RDRAM_WINDOW, {400, 80, 20, 10});
        check(bus->at(3 * JFG_RDRAM_WINDOW, cancelled, p) && p.read == -300);
        check(bus->at(JFG_RDRAM_WINDOW, cancelled, p) && p.read == saved);
        bus->observe(4 * JFG_RDRAM_WINDOW, {400, 80, 20, 10});
        // Stop a running worker at its last published frontier, request a
        // yield, then start another task. None can wait for future CPU traffic.
        const auto observed_end = jfg_rdram_window_start(5);
        device.start(loop, ram, 0, 0x40, nullptr, 0, true, 0, {}, {}, bus);
        const auto progress = device.advance(0, result);
        check(progress.ok && !progress.complete && progress.cycles == JFG_RSP_PROGRESS_INTERVAL);
        check(!device.advance(observed_end - 1, result).complete);
        device.request_yield(4 * JFG_RDRAM_WINDOW + 3);
        check(device.advance(observed_end - 1, result).complete && result.yield_size == 8 &&
              result.reused_cycles == 4 * JFG_RDRAM_WINDOW);
        device.start(loop, ram, 0, 0x40, nullptr, 0, true, 0, {}, {}, bus);
        check(!device.advance(observed_end - 1, result).complete);
        device.request_yield(3 * JFG_RDRAM_WINDOW + 500U);
        check(device.advance(observed_end - 1, result).complete &&
              result.reused_cycles == (3 * JFG_RDRAM_WINDOW / JFG_RSP_LIVE_CHECKPOINT_INTERVAL) * JFG_RSP_LIVE_CHECKPOINT_INTERVAL);
        // Compare the retained prefix and replay suffix with a complete cold execution.
        JfgRspMeasurement cold_yield{};
        check(jfg_measure_original_rsp(loop.data(), 0, 0x40,
            reinterpret_cast<const std::uint8_t*>(ram.data()), ram.size(), 3 * JFG_RDRAM_WINDOW + 500U,
            1, nullptr, 0, nullptr, nullptr, &cold_yield));
        result.reused_cycles = 0;
        check(std::memcmp(&result, &cold_yield, sizeof(result)) == 0);
        check(execute(device, audio, ram).break_cycles == intervening.break_cycles);
    }
    std::cout << "Original RSP scheduler tests passed\n";
}
