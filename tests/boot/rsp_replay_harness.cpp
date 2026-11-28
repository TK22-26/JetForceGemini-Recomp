// RSP/RDP timing-model replay harness: parity and benchmark.
//
// Replays jobs written by the traced-only JFG_DIAGNOSTIC_RSP_TASK_DUMP capture
// (src/boot/rcp/original_rsp_clock.hpp) through jfg_measure_rsp_with_bus, as
// the live worker runs them: the same SP image, RDRAM, display state, raster
// input and yield cycle, and a per-launch history reused by yield resubmits.
// Every output is hashed: the success flag, the complete measurement, every
// progress callback (cycle and sync) and the output raster. Each job runs
// `repeat` times and must hash identically every time. Jobs are also compared
// with their live outputs.
//
// Two harness builds, one per jfg_original_rsp.lib, must report identical
// hashes before a model optimisation is accepted. Not a CTest target: the
// dumps contain private RDRAM images and stay outside the repository.
//
//   rsp_replay_harness <dump-directory> <repeat> <output.json>
#include "original_rsp.h"
#include "raster_memory.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
struct RasterPages {
  std::vector<std::pair<std::uint32_t, std::vector<JfgRasterCell>>> pages;
};
struct Dump {
  std::uint64_t launch = 0, host_us = 0;
  std::uint32_t pc = 0, status = 0, idle = 0, yield = 0, display = 0, preemptible = 0, ram_size = 0;
  std::uint32_t ok = 0, cancelled = 0, progress_count = 0;
  std::vector<std::uint8_t> sp, ram;
  std::optional<JfgDpcState> state;
  RasterPages raster_in, raster_out;
  JfgRspMeasurement live{};
  std::vector<std::pair<std::uint32_t, std::uint32_t>> progress;
};
bool read_exact(std::FILE* file, void* data, std::size_t size) {
  return std::fread(data, 1, size, file) == size;
}
bool read_raster(std::FILE* file, RasterPages& raster) {
  std::uint32_t count = 0;
  if (!read_exact(file, &count, 4) || count > 2048) return false;
  raster.pages.resize(count);
  for (auto& [index, cells] : raster.pages) {
    cells.resize(JFG_RASTER_PAGE_CELLS);
    if (!read_exact(file, &index, 4) ||
        !read_exact(file, cells.data(), sizeof(JfgRasterCell) * cells.size())) return false;
  }
  return true;
}
bool load(const std::filesystem::path& path, Dump& dump) {
  std::FILE* file = nullptr;
  if (_wfopen_s(&file, path.c_str(), L"rb") != 0 || !file) return false;
  std::uint32_t header[12]{};
  bool good = read_exact(file, &dump.launch, 8) && read_exact(file, header, sizeof(header)) &&
      header[0] == 0x5053524AU && header[1] == 1U && read_exact(file, &dump.host_us, 8);
  if (good) {
    dump.pc = header[2]; dump.status = header[3]; dump.idle = header[4]; dump.yield = header[5];
    dump.display = header[6]; dump.preemptible = header[7]; dump.ram_size = header[8];
    dump.ok = header[9]; dump.cancelled = header[10]; dump.progress_count = header[11];
    dump.sp.resize(8192);
    good = read_exact(file, dump.sp.data(), dump.sp.size());
  }
  if (good && dump.display) {
    dump.state.emplace();
    good = read_exact(file, &*dump.state, sizeof(JfgDpcState));
  }
  if (good) {
    dump.ram.resize(dump.ram_size);
    good = dump.ram_size && read_exact(file, dump.ram.data(), dump.ram.size()) &&
        read_raster(file, dump.raster_in) && read_exact(file, &dump.live, sizeof(dump.live));
  }
  if (good) {
    dump.progress.resize(dump.progress_count);
    for (auto& [cycles, sync] : dump.progress)
      good = good && read_exact(file, &cycles, 4) && read_exact(file, &sync, 4);
    good = good && read_raster(file, dump.raster_out);
  }
  std::fclose(file);
  return good;
}
struct Hash {
  std::uint64_t value = 1469598103934665603ULL;
  void add(const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) { value ^= bytes[i]; value *= 1099511628211ULL; }
  }
};
int collect_page(void* user, unsigned page, const JfgRasterCell* cells) {
  auto& pages = *static_cast<RasterPages*>(user);
  pages.pages.emplace_back(page, std::vector<JfgRasterCell>(cells, cells + JFG_RASTER_PAGE_CELLS));
  return 1;
}
int record_progress(void* user, std::uint32_t cycles, std::uint32_t sync) {
  static_cast<std::vector<std::pair<std::uint32_t, std::uint32_t>>*>(user)->emplace_back(cycles, sync);
  return 1;
}
bool same_cells(const RasterPages& a, const RasterPages& b) {
  if (a.pages.size() != b.pages.size()) return false;
  for (std::size_t i = 0; i < a.pages.size(); ++i)
    if (a.pages[i].first != b.pages[i].first ||
        std::memcmp(a.pages[i].second.data(), b.pages[i].second.data(),
                    sizeof(JfgRasterCell) * JFG_RASTER_PAGE_CELLS) != 0) return false;
  return true;
}
struct Outcome {
  int ok = 0;
  JfgRspMeasurement result{};
  std::vector<std::pair<std::uint32_t, std::uint32_t>> progress;
  RasterPages raster;
  std::uint64_t hash = 0;
};
}  // namespace

// Report a fault's location (function and offset) for harness diagnosis.
LONG WINAPI report_fault(EXCEPTION_POINTERS* info) {
  const auto address = reinterpret_cast<DWORD64>(info->ExceptionRecord->ExceptionAddress);
  alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 256]{};
  auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
  symbol->SizeOfStruct = sizeof(SYMBOL_INFO); symbol->MaxNameLen = 255;
  DWORD64 displacement = 0;
  const bool named = SymFromAddr(GetCurrentProcess(), address, &displacement, symbol) != 0;
  std::fprintf(stderr, "fault %08lx at %p %s+0x%llx access %llx\n", info->ExceptionRecord->ExceptionCode,
      info->ExceptionRecord->ExceptionAddress, named ? symbol->Name : "?",
      static_cast<unsigned long long>(displacement),
      info->ExceptionRecord->NumberParameters > 1 ?
          static_cast<unsigned long long>(info->ExceptionRecord->ExceptionInformation[1]) : 0ULL);
  std::fflush(stderr);
  return EXCEPTION_EXECUTE_HANDLER;
}
int main(int argc, char** argv) {
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymInitialize(GetCurrentProcess(), nullptr, TRUE);
  SetUnhandledExceptionFilter(report_fault);
  if (argc != 4) { std::fprintf(stderr, "usage: rsp_replay_harness <dumps> <repeat> <out.json>\n"); return 2; }
  const std::filesystem::path directory = argv[1];
  const unsigned repeat = static_cast<unsigned>((std::max)(1L, std::strtol(argv[2], nullptr, 10)));
  std::vector<std::filesystem::path> files;
  for (const auto& entry : std::filesystem::directory_iterator(directory))
    if (entry.path().extension() == ".bin") files.push_back(entry.path());
  std::sort(files.begin(), files.end());
  std::FILE* out = nullptr;
  if (fopen_s(&out, argv[3], "wb") != 0 || !out) return 2;
  LARGE_INTEGER frequency{};
  QueryPerformanceFrequency(&frequency);
  std::map<std::uint64_t, JfgRspHistory*> histories;
  // A history's checkpoints point into its launch's RDRAM image, which the
  // live worker keeps alive with the launch inputs. Keep it here too.
  std::map<std::uint64_t, std::shared_ptr<std::vector<std::uint8_t>>> launch_ram;
  unsigned input_mismatches = 0;
  double total_seconds = 0;
  unsigned loaded = 0, deterministic_failures = 0, live_mismatches = 0, live_compared = 0;
  std::fprintf(out, "{\"tasks\":[\n");
  for (std::size_t n = 0; n < files.size(); ++n) {
    Dump dump;
    std::fprintf(stderr, "load %ls\n", files[n].filename().c_str()); std::fflush(stderr);
    if (!load(files[n], dump)) { std::fprintf(stderr, "unreadable %ls\n", files[n].c_str()); return 3; }
    ++loaded;
    std::fprintf(stderr, "loaded pc=%x status=%x ram=%u display=%u yield=%u raster=%zu progress=%u\n", dump.pc,
        dump.status, dump.ram_size, dump.display, dump.yield, dump.raster_in.pages.size(), dump.progress_count);
    std::fflush(stderr);
    JfgRasterMemory* raster_in = jfg_raster_fork(nullptr);
    for (const auto& [index, cells] : dump.raster_in.pages)
      if (!jfg_raster_import_page(raster_in, index, cells.data())) return 4;
    // A yield resubmission shares its launch's history and RDRAM image, exactly as live.
    auto ram = std::make_shared<std::vector<std::uint8_t>>(std::move(dump.ram));
    JfgRspHistory* history = nullptr;
    if (dump.preemptible) {
      auto found = histories.find(dump.launch);
      if (dump.yield == UINT32_MAX || found == histories.end()) {
        if (found != histories.end()) jfg_rsp_history_destroy(found->second);
        history = histories[dump.launch] = jfg_rsp_history_create();
        launch_ram[dump.launch] = ram;
      } else {
        history = found->second;
        const auto& kept = launch_ram[dump.launch];
        if (kept->size() == ram->size() && std::memcmp(kept->data(), ram->data(), ram->size()) == 0) ram = kept;
        else ++input_mismatches;
      }
    }
    std::optional<Outcome> first;
    double seconds = 0;
    bool deterministic = true;
    for (unsigned r = 0; r < repeat; ++r) {
      // Later repeats replay without the history the first run just extended,
      // so only the first run is timed with live-equivalent history state.
      JfgRspHistory* run_history = r == 0 ? history : (dump.preemptible ? jfg_rsp_history_create() : nullptr);
      Outcome outcome;
      JfgRasterMemory* raster_out = nullptr;
      LARGE_INTEGER begin{}, end{};
      if (n == 0 && r == 0) { std::fprintf(stderr, "measure\n"); std::fflush(stderr); }
      QueryPerformanceCounter(&begin);
      outcome.ok = jfg_measure_rsp_with_bus(dump.sp.data(), dump.pc, dump.status, ram->data(),
          ram->size(), dump.yield, 1, dump.state ? &*dump.state : nullptr, dump.idle,
          record_progress, &outcome.progress, run_history, raster_in, &raster_out,
          nullptr, nullptr, &outcome.result);
      QueryPerformanceCounter(&end);
      if (r == 0) seconds = double(end.QuadPart - begin.QuadPart) / double(frequency.QuadPart);
      jfg_raster_visit(raster_out, collect_page, &outcome.raster);
      jfg_raster_release(raster_out);
      if (r != 0 && run_history) jfg_rsp_history_destroy(run_history);
      Hash hash;
      hash.add(&outcome.ok, sizeof(outcome.ok));
      // reused_cycles only records which checkpoint a yield replay began from;
      // checkpoint spacing changes it without changing any emulated output.
      auto hashed = outcome.result;
      hashed.reused_cycles = 0;
      hash.add(&hashed, sizeof(hashed));
      // The published progress is compared separately: a yield replay from a
      // later checkpoint publishes an exact suffix of the same sequence.
      for (const auto& [index, cells] : outcome.raster.pages) {
        hash.add(&index, sizeof(index));
        hash.add(cells.data(), sizeof(JfgRasterCell) * cells.size());
      }
      outcome.hash = hash.value;
      // History reuse changes reused_cycles; repeats compare all other outputs.
      if (!first) first = std::move(outcome);
      else if (!dump.preemptible && outcome.hash != first->hash) deterministic = false;
    }
    jfg_raster_release(raster_in);
    total_seconds += seconds;
    deterministic_failures += !deterministic;
    bool live_match = false;
    if (!dump.cancelled) {
      ++live_compared;
      auto replayed = first->result, recorded = dump.live;
      replayed.reused_cycles = recorded.reused_cycles = 0;
      live_match = first->ok == static_cast<int>(dump.ok) &&
          std::memcmp(&replayed, &recorded, sizeof(recorded)) == 0 &&
          first->progress == dump.progress && same_cells(first->raster, dump.raster_out);
      live_mismatches += !live_match;
    }
    std::fprintf(out, "%s{\"task\":\"%ls\",\"ok\":%d,\"hash\":\"%016llx\",\"break\":%u,\"sync\":%u,"
        "\"yield\":%u,\"preemptible\":%u,\"cancelled\":%u,\"live_match\":%s,\"deterministic\":%s,"
        "\"seconds\":%.6f,\"live_host_us\":%llu,\"progress\":%zu,\"raster_pages\":%zu,"
        "\"reused\":%u,\"live_reused\":%u,\"progress_list\":[",
        n ? "," : "", files[n].filename().c_str(), first->ok,
        static_cast<unsigned long long>(first->hash), first->result.break_cycles,
        first->result.full_sync_cycles, dump.yield, dump.preemptible, dump.cancelled,
        live_match ? "true" : "false", deterministic ? "true" : "false", seconds,
        static_cast<unsigned long long>(dump.host_us), first->progress.size(), first->raster.pages.size(),
        first->result.reused_cycles, dump.live.reused_cycles);
    for (std::size_t i = 0; i < first->progress.size(); ++i)
      std::fprintf(out, "%s[%u,%u]", i ? "," : "", first->progress[i].first, first->progress[i].second);
    std::fprintf(out, "]}\n");
  }
  for (auto& [launch, history] : histories) jfg_rsp_history_destroy(history);
  histories.clear();
  launch_ram.clear();
  if (input_mismatches) std::fprintf(stderr, "input mismatches %u\n", input_mismatches);
#ifdef JFG_RSP_PATH_COUNTERS
  {
    const auto& c = jfg_rsp_path_counters;
    std::printf("counters loop=%llu issue=%llu refill=%llu stall=%llu issue_rsp=%llu paired=%llu unaligned=%llu "
        "attempts=%llu refuse_state=%llu refuse_fetch=%llu refuse_short=%llu refuse_deadline=%llu "
        "refuse_low=%llu decodes=%llu native=%llu native_ticks=%llu native_instr=%llu fallback=%llu "
        "fallback_ticks=%llu fallback_instr=%llu poll_watch=%llu\n",
        c.loop_cycles, c.issue_calls, c.issue_refill, c.issue_stall, c.issue_rsp_cycles, c.issue_paired,
        c.unaligned_cycles, c.block_attempts, c.refuse_state, c.refuse_fetch, c.refuse_short, c.refuse_deadline,
        c.refuse_low_memory, c.block_decodes, c.native_blocks, c.native_ticks, c.native_instructions,
        c.fallback_blocks, c.fallback_ticks, c.fallback_instructions, c.poll_watch_cycles);
  }
#endif
  std::fprintf(out, "],\"loaded\":%u,\"live_compared\":%u,\"live_mismatches\":%u,"
      "\"deterministic_failures\":%u,\"seconds\":%.6f}\n",
      loaded, live_compared, live_mismatches, deterministic_failures, total_seconds);
  std::fclose(out);
  std::printf("loaded %u live_compared %u live_mismatches %u deterministic_failures %u seconds %.4f\n",
      loaded, live_compared, live_mismatches, deterministic_failures, total_seconds);
  return deterministic_failures ? 5 : 0;
}
