#pragma once
#include "original_rsp.h"
#include "rdram_bus_clock.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <thread>
#include <vector>

namespace jfg::boot {
// The original RSP runs concurrently with the emulated CPU. Each published
// frontier guarantees that the CPU can advance to that cycle without missing
// an earlier device event. Host execution speed cannot create an IRQ.
class OriginalRspClock {
  static constexpr std::uint64_t finished_bit = std::uint64_t{1} << 32;
  struct Inputs {
    std::array<std::uint8_t, 8192> sp{};
    std::shared_ptr<const std::vector<std::byte>> ram;
    std::uint32_t pc{}, status{}, idle_cycles{};
    std::optional<JfgDpcState> display;
    std::shared_ptr<RdramBusClock> bus;
    std::shared_ptr<const JfgRasterMemory> raster;
    std::unique_ptr<JfgRspHistory, decltype(&jfg_rsp_history_destroy)> history{nullptr, jfg_rsp_history_destroy};
  };
  struct Job {
    std::shared_ptr<const Inputs> inputs;
    std::uint32_t yield_cycle = UINT32_MAX;
    std::atomic<bool> cancelled{};
    // The CPU can request a graphics yield at a previously exposed cycle.
    // Keep local work near the CPU so speculative checkpoints cannot evict
    // its recent state while a polling loop runs without touching the bus.
    bool limit_speculation{};
    std::atomic<std::uint32_t> run_until{2 * JFG_RSP_LIVE_CHECKPOINT_INTERVAL};

    std::atomic<std::uint64_t> frontier{};
    std::atomic<std::uint32_t> sync{};
    JfgRspMeasurement result{};
    std::shared_ptr<const JfgRasterMemory> raster;
    bool ok{};
    std::uint64_t host_us{};
    std::uint64_t bus_wait_ns{}, bus_waits{};
    bool profile{};
    // Traced-only task dump: the live progress sequence for the parity harness.
    std::vector<std::pair<std::uint32_t, std::uint32_t>>* trace{};
  };
public:
  struct Progress {
    std::uint32_t cycles{}, sync{};
    bool complete{}, ok{};
    std::uint64_t host_us{}, bus_wait_ns{}, bus_waits{};
  };
  OriginalRspClock() : thread_([this]{ run(); }) {}
  ~OriginalRspClock() {
    {
      std::lock_guard lock(mutex_);
      stop_ = true;
      cancel_current();
    }
    wake_.notify_one();
    thread_.join();
  }
  OriginalRspClock(const OriginalRspClock&) = delete;
  OriginalRspClock& operator=(const OriginalRspClock&) = delete;

  void start(std::span<const std::uint8_t, 8192> sp, std::span<const std::byte> ram,
             std::uint32_t pc, std::uint32_t status, const JfgDpcState* display,
             std::uint32_t idle_cycles, bool preemptible = true,
             std::size_t resume_offset = 0, std::span<const std::byte> resume_data = {},
             std::shared_ptr<const JfgRasterMemory> raster = {},
             std::shared_ptr<RdramBusClock> bus = {},
             std::shared_ptr<const std::vector<std::byte>> immutable_ram = {}, bool profile = false) {
    if (resume_offset > ram.size() || resume_data.size() > ram.size() - resume_offset)
      throw std::out_of_range("RSP yield area exceeds launch memory");
    auto input = std::make_shared<Inputs>();
    std::memcpy(input->sp.data(), sp.data(), sp.size());
    if (immutable_ram && (immutable_ram->data() != ram.data() || immutable_ram->size() != ram.size()))
      throw std::invalid_argument("RSP launch memory does not match its owner");
    // Graphics preparation has already frozen this exact image. The worker
    // and renderer may consume it concurrently. A resumed task gets its own
    // copy when the CPU has changed bytes in the yield area.
    if (immutable_ram && (resume_data.empty() ||
        std::memcmp(ram.data() + resume_offset, resume_data.data(), resume_data.size()) == 0)) {
      input->ram = std::move(immutable_ram);
    } else {
      auto backing = acquire_launch_memory();
      backing->assign(ram.begin(), ram.end());
      if (!resume_data.empty())
        std::memcpy(backing->data() + resume_offset, resume_data.data(), resume_data.size());
      input->ram = std::move(backing);
    }
    input->bus = std::move(bus);
    input->pc = pc;
    input->status = status;
    input->idle_cycles = idle_cycles;
    if (display) input->display = *display;
    input->raster = std::move(raster);
    if (preemptible) input->history.reset(jfg_rsp_history_create());
    submit(std::move(input), UINT32_MAX, profile);
  }
  // A display interrupt can release the renderer's copy while an SP task is
  // suspended. Retain its immutable device input across intervening audio.
  std::shared_ptr<const std::vector<std::byte>> retain_launch_memory() const {
    return current_->inputs->ram;
  }
  // Called only after advance publishes the completed, accepted SP break.
  std::shared_ptr<const JfgRasterMemory> completed_raster() const { return current_->raster; }
  RdramBusClock* bus() const noexcept { return current_->inputs->bus.get(); }
  std::thread::native_handle_type worker_handle() { return thread_.native_handle(); }
  void request_yield(std::uint32_t cycle) { submit(current_->inputs, cycle, current_->profile); }
  Progress advance(std::uint32_t cycle, JfgRspMeasurement& result) {
    auto& job = *current_;
    if (job.limit_speculation) {
      constexpr std::uint64_t interval = JFG_RSP_LIVE_CHECKPOINT_INTERVAL;
      const auto ceiling = static_cast<std::uint32_t>((std::min)(
          std::uint64_t{UINT32_MAX}, (cycle / interval + 2U) * interval));
      if (ceiling > job.run_until.load(std::memory_order_relaxed)) {
        job.run_until.store(ceiling, std::memory_order_release);
        job.run_until.notify_one();
      }
    }
    auto frontier = job.frontier.load(std::memory_order_acquire);
#if defined(_M_X64)
    // Short producer/consumer transitions commonly finish before an OS
    // thread wakeup. Fall back to the blocking wait after a bounded spin.
    for (unsigned i = 0; i < 48 && !(frontier & finished_bit) && frontier <= cycle; ++i) {
      _mm_pause();
      frontier = job.frontier.load(std::memory_order_acquire);
    }
#endif
    while (!(frontier & finished_bit) && frontier <= cycle) {
      job.frontier.wait(frontier, std::memory_order_relaxed);
      frontier = job.frontier.load(std::memory_order_acquire);
    }
    // Publish the same guest frontier irrespective of how far ahead this
    // host's worker ran. A pending FullSync inside the interval owns its
    // exact cycle even if raster retirement follows the SP break.
    constexpr std::uint64_t quantum = JFG_RSP_PROGRESS_INTERVAL;
    const auto limit = (std::min)(std::uint64_t{UINT32_MAX}, (std::uint64_t{cycle} / quantum + 1) * quantum);
    const bool done = (frontier & finished_bit) != 0 && static_cast<std::uint32_t>(frontier) <= limit;
    const auto next = done ? static_cast<std::uint32_t>(frontier) : static_cast<std::uint32_t>(limit);
    const auto sync = job.sync.load(std::memory_order_relaxed);
    if (done) result = job.result;
    return {next, (done || sync <= next) ? sync : 0,
        done, !done || job.ok, done ? job.host_us : 0,
        done ? job.bus_wait_ns : 0, done ? job.bus_waits : 0};
  }
private:
  // A suspended graphics image and the active worker can each retain a
  // snapshot. Reuse storage only when the producer holds its sole reference.
  // A caller may retain arbitrarily many older images without blocking Play.
  std::shared_ptr<std::vector<std::byte>> acquire_launch_memory() {
    for (auto& slot : launch_buffers_) {
      if (!slot) slot = std::make_shared<std::vector<std::byte>>();
      if (slot.use_count() == 1) return slot;
    }
    return std::make_shared<std::vector<std::byte>>();
  }
  static int publish(void* context, std::uint32_t cycles, std::uint32_t sync) {
    auto& job = *static_cast<Job*>(context);
    if (job.cancelled.load(std::memory_order_relaxed)) return 0;
    // The CPU can use a completed part of a bus window while the SP executes
    // the rest. A bus observation never publishes an unexecuted device cycle.
    if (sync) job.sync.store(sync, std::memory_order_relaxed);
    if (job.trace) job.trace->emplace_back(cycles, sync);
    job.frontier.store(cycles, std::memory_order_release);
    job.frontier.notify_one();
    if (job.limit_speculation) {
      auto ceiling = job.run_until.load(std::memory_order_acquire);
      while (cycles >= ceiling) {
        job.run_until.wait(ceiling, std::memory_order_relaxed);
        ceiling = job.run_until.load(std::memory_order_acquire);
      }
    }
    return !job.cancelled.load(std::memory_order_relaxed);
  }
  void cancel_current() {
    if (!current_) return;
    if (auto* bus = current_->inputs->bus.get()) bus->cancel(current_->cancelled);
    else current_->cancelled.store(true, std::memory_order_relaxed);
    if (current_->limit_speculation) {
      current_->run_until.store(UINT32_MAX, std::memory_order_release);
      current_->run_until.notify_one();
    }
  }
  static int sample_bus(void* context, std::uint32_t tick, JfgRdramPressure* result) {
    auto& job = *static_cast<Job*>(context);
    auto& bus = *job.inputs->bus;
    if (!job.profile || bus.published(tick)) return bus.at(tick, job.cancelled, *result);
    const auto start = std::chrono::steady_clock::now();
    const bool ok = bus.at(tick, job.cancelled, *result);
    job.bus_wait_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now() - start).count();
    ++job.bus_waits;
    return ok;
  }
  void submit(std::shared_ptr<const Inputs> input, std::uint32_t yield_cycle, bool profile) {
    auto job = std::make_shared<Job>();
    job->inputs = std::move(input);
    job->yield_cycle = yield_cycle;
    job->profile = profile;
    job->limit_speculation = job->inputs->bus && job->inputs->history && yield_cycle == UINT32_MAX;
    {
      std::lock_guard lock(mutex_);
      cancel_current();
      current_ = pending_ = std::move(job);
    }
    wake_.notify_one();
  }
  // Traced-only replay capture: JFG_DIAGNOSTIC_RSP_TASK_DUMP=<directory>.
  // Once <directory>/start exists, the next JFG_DIAGNOSTIC_RSP_TASK_DUMP_COUNT
  // jobs (default 64) are written with their exact inputs and live outputs,
  // so the RSP/RDP timing model can be replayed and compared bit for bit.
  struct TaskDump {
    std::string directory;
    unsigned remaining = 64, index = 0;
    bool armed = false;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> progress;
    TaskDump() {
      char* value = nullptr; std::size_t length = 0;
      if (_dupenv_s(&value, &length, "JFG_DIAGNOSTIC_RSP_TASK_DUMP") == 0 && value) directory = value;
      std::free(value); value = nullptr;
      if (_dupenv_s(&value, &length, "JFG_DIAGNOSTIC_RSP_TASK_DUMP_COUNT") == 0 && value)
        remaining = static_cast<unsigned>(std::strtoul(value, nullptr, 10));
      std::free(value);
    }
  };
  static int dump_raster_page(void* user, unsigned page, const JfgRasterCell* cells) {
    auto* file = static_cast<std::FILE*>(user);
    const std::uint32_t index = page;
    return std::fwrite(&index, 4, 1, file) == 1 &&
        std::fwrite(cells, sizeof(JfgRasterCell), JFG_RASTER_PAGE_CELLS, file) == JFG_RASTER_PAGE_CELLS;
  }
  static void dump_raster(std::FILE* file, const JfgRasterMemory* memory) {
    std::uint32_t pages = 0;
    jfg_raster_visit(memory, [](void* user, unsigned, const JfgRasterCell*) {
      ++*static_cast<std::uint32_t*>(user); return 1; }, &pages);
    std::fwrite(&pages, 4, 1, file);
    jfg_raster_visit(memory, dump_raster_page, file);
  }
  void write_dump(const Job& job, bool cancelled) {
    const auto& in = *job.inputs;
    char name[64];
    std::snprintf(name, sizeof(name), "/task-%04u.bin", dump_.index++);
    std::FILE* file = nullptr;
    if (fopen_s(&file, (dump_.directory + name).c_str(), "wb") != 0 || !file) return;
    const std::uint64_t launch = reinterpret_cast<std::uintptr_t>(&in);
    const std::uint32_t header[12] = {0x5053524AU, 1U, in.pc, in.status, in.idle_cycles, job.yield_cycle,
        in.display ? 1U : 0U, in.history ? 1U : 0U, static_cast<std::uint32_t>(in.ram->size()),
        job.ok ? 1U : 0U, cancelled ? 1U : 0U, static_cast<std::uint32_t>(dump_.progress.size())};
    std::fwrite(&launch, 8, 1, file);
    std::fwrite(header, 4, 12, file);
    std::fwrite(&job.host_us, 8, 1, file);
    std::fwrite(in.sp.data(), 1, in.sp.size(), file);
    if (in.display) std::fwrite(&*in.display, sizeof(JfgDpcState), 1, file);
    std::fwrite(in.ram->data(), 1, in.ram->size(), file);
    dump_raster(file, in.raster.get());
    std::fwrite(&job.result, sizeof(JfgRspMeasurement), 1, file);
    for (const auto& [cycles, sync] : dump_.progress) {
      std::fwrite(&cycles, 4, 1, file); std::fwrite(&sync, 4, 1, file);
    }
    dump_raster(file, job.raster.get());
    std::fclose(file);
  }
  void run() {
    for (;;) {
      std::shared_ptr<Job> job;
      {
        std::unique_lock lock(mutex_);
        wake_.wait(lock, [this]{ return stop_ || pending_; });
        if (stop_) return;
        job = std::move(pending_);
      }
      const auto& in = *job->inputs;
      bool dumping = false;
      if (!dump_.directory.empty() && dump_.remaining) {
        std::error_code missing;
        if (!dump_.armed) dump_.armed = std::filesystem::exists(dump_.directory + "/start", missing);
        dumping = dump_.armed;
        if (dumping) { dump_.progress.clear(); job->trace = &dump_.progress; }
      }
      const auto begin = std::chrono::steady_clock::now();
      JfgRasterMemory *raster = nullptr;
      job->ok = jfg_measure_rsp_with_bus(in.sp.data(), in.pc, in.status,
          reinterpret_cast<const std::uint8_t*>(in.ram->data()),
          in.ram->size(), job->yield_cycle, 1, in.display ? &*in.display : nullptr,
          in.idle_cycles, publish, job.get(), in.history.get(), in.raster.get(), &raster,
          in.bus ? sample_bus : nullptr, job.get(), &job->result) != 0;
      if (raster) job->raster.reset(raster, jfg_raster_release);
      job->host_us = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
          std::chrono::steady_clock::now() - begin).count());
      if (dumping) {
        job->trace = nullptr;
        write_dump(*job, job->cancelled.load(std::memory_order_relaxed));
        --dump_.remaining;
      }
      job->sync.store(job->result.full_sync_cycles, std::memory_order_relaxed);
      job->frontier.store(finished_bit | job->result.break_cycles, std::memory_order_release);
      job->frontier.notify_one();
    }
  }
  TaskDump dump_;
  std::array<std::shared_ptr<std::vector<std::byte>>, 3> launch_buffers_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::shared_ptr<Job> current_, pending_;
  bool stop_ = false;
  std::thread thread_;
};
} // namespace jfg::boot
