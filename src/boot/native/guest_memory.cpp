#include "jfg/boot/native_periodic_deadline.hpp"
#include "guest_memory.hpp"
#include "jfg/boot/x64_memory_move.hpp"
#include "funcs.h"
#include "generated_lookup_entry.h"
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <limits>
namespace jfg::boot::native::detail {
std::uint64_t
MmioTrace::audio_payload_hash(std::uint32_t address,
                              std::uint32_t length) const noexcept {
  address &= 0x00ffffffU;
  if (address > device_rdram.size() || length > device_rdram.size() - address)
    return 0U;
  std::uint64_t hash = 14695981039346656037ULL;
  for (auto byte : device_rdram.subspan(address, length)) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }
  return hash;
}

void MmioTrace::record(const std::size_t page_index,
                       const std::uintptr_t address,
                       const bool write) noexcept {
  ++accesses;
  const auto offset = static_cast<std::uint32_t>(
      address - reinterpret_cast<std::uintptr_t>(pages[page_index]));
  const bool supported =
      page_index == 9U
          ? guest_pif_boot && offset == 0x7fcU
          : (offset & 3U) == 0U && offset <= kMmioLastRegister[page_index];
  if (!supported)
    ++unsupported_accesses;
  if (journal != nullptr) {
    journal->append(
        write ? NativeEventKind::kMmioWrite : NativeEventKind::kMmioRead,
        kMmioGuestBases[page_index] + offset, supported ? 1U : 0U, 4U);
  }
}

#if defined(_WIN32)
MmioTrace *g_mmio_trace = nullptr;

bool apply_sp_register_write(MmioTrace &trace, std::size_t page_index,
                             std::uint32_t offset, std::uint32_t &command) {
  const bool status_register = page_index == 0U && offset == 0x10U;
  const auto old_status = trace.sp_status.read();
  const bool stopped = (old_status & 0x1dU) == 1U;
  const bool valid =
      status_register ? trace.sp_status.command(command)
      : page_index == 8U
          ? (stopped && offset == 0U && trace.sp_dma.write_pc(command))
          : (stopped && trace.sp_dma.write(offset, command, trace.sp_rdram));
  if (!valid)
    return false;
  if (status_register) {
    const auto status = trace.sp_status.read();
    if (trace.guest_execution) {
      if (!(status & 0x80U)) trace.sp_yield_request.reset();
      else if (!(old_status & 0x80U)) trace.sp_yield_request = trace.guest_count;
      trace.mi_pending =
          (trace.mi_pending & ~1U) | (trace.sp_status.interrupt() ? 1U : 0U);
      if (stopped && (status & 1U) == 0U) {
        if (trace.sp_launch || trace.sp_deadline)
          trace.device_error = "overlapping-sp-launch";
        else
          trace.sp_launch = trace.guest_count;
      }
    }
    command = status;
  }
  return true;
}

std::optional<std::uint32_t> read_sp_register(MmioTrace &trace,
                                              std::size_t page_index,
                                              std::uint32_t offset) {
  return page_index == 8U
             ? (offset == 0U ? std::optional<std::uint32_t>{trace.sp_dma.pc()}
                             : std::nullopt)
         : offset == 0x10U
             ? std::optional<std::uint32_t>{trace.sp_status.read()}
             : trace.sp_dma.read(offset);
}

// Device effects before a guest access to an MMIO register. Reads refresh the
// register value at `storage`, the bytes the access will read (the page itself
// for a single-stepped access, the shadow register page for an in-place one).
static bool mmio_prepare_access(std::size_t index, std::uintptr_t address,
                                std::uint32_t offset, bool write,
                                std::uintptr_t storage) {
  if (g_mmio_trace->guest_execution && !write && index >= 10U) {
    if (index != 10U || offset != 0U)
      g_mmio_trace->device_error = "unsupported-flash-read";
    if (!g_mmio_trace->flash_bus.advance(g_mmio_trace->guest_count))
      g_mmio_trace->device_error = "flash-clock-or-completion";
    const auto value = g_mmio_trace->flash_bus.status();
    std::memcpy(reinterpret_cast<void *>(storage), &value, 4U);
  }
  if (g_mmio_trace->guest_execution && !write && index == 5U) {
    const auto value = g_mmio_trace->pi_dma.read(offset);
    if (!value)
      g_mmio_trace->device_error = "unsupported-pi-register";
    const auto result = value.value_or(0U);
    std::memcpy(reinterpret_cast<void *>(storage), &result, 4U);
  }
  if (g_mmio_trace->guest_execution && !write && index == 4U) {
    const auto value =
        g_mmio_trace->ai_dma.read(offset, g_mmio_trace->guest_count);
    if (!value)
      g_mmio_trace->device_error = "unsupported-ai-register";
    const auto result = value.value_or(0U);
    std::memcpy(reinterpret_cast<void *>(storage), &result, 4U);
  }
  if (g_mmio_trace->guest_execution && !write && index == 7U) {
    const auto value = g_mmio_trace->si_dma.read(offset);
    if (!value)
      g_mmio_trace->device_error = "unsupported-si-register";
    const auto result = value.value_or(0U);
    std::memcpy(reinterpret_cast<void *>(storage), &result, 4U);
  }
  if (g_mmio_trace->guest_execution && !write && index == 2U && offset == 8U)
    std::memcpy(reinterpret_cast<void *>(storage), &g_mmio_trace->mi_pending,
                4U);
  if (g_mmio_trace->guest_execution && !write && index == 3U &&
      offset == 0x10U) {
    const auto current=g_mmio_trace->vi_clock.current(g_mmio_trace->guest_count);
    if (!current) g_mmio_trace->device_error="invalid-vi-clock-read";
    const auto line=current.value_or(0U);
    g_mmio_trace->mi_pending=(g_mmio_trace->mi_pending&~8U) |
        (g_mmio_trace->vi_clock.interrupt()?8U:0U);
    std::memcpy(reinterpret_cast<void *>(storage), &line, 4U);
  }
  if (index == 9U && (!g_mmio_trace->guest_pif_boot || offset != 0x7fcU)) {
    ++g_mmio_trace->unsupported_accesses;
    return false;
  }
  if (!write && index == 9U) {
    const auto control = g_mmio_trace->pif_boot.read();
    std::memcpy(reinterpret_cast<void *>(storage), &control, 4U);
  }
  if (!write && g_mmio_trace->guest_sp_status &&
      (index == 0U || index == 8U)) {
    const auto value = read_sp_register(*g_mmio_trace, index, offset);
    if (!value.has_value()) {
      ++g_mmio_trace->unsupported_accesses;
      return false;
    }
    std::memcpy(reinterpret_cast<void *>(storage), &*value, 4U);
  }
  if (!write && g_mmio_trace->guest_mi_mask && index == 2U &&
      offset == 0x0cU) {
    const auto mask = g_mmio_trace->mi_mask.read();
    std::memcpy(reinterpret_cast<void *>(storage), &mask, 4U);
  }
  if (!g_mmio_trace->guest_execution && !write && index == 4U &&
      offset == 0x04U) {
    std::memcpy(reinterpret_cast<void *>(storage),
                &g_mmio_trace->ai_emulated_remaining_length,
                sizeof(g_mmio_trace->ai_emulated_remaining_length));
  }
  g_mmio_trace->record(index, address, write);
  return true;
}

// Device effects after an access, for the access described by pending_*
// (pending_address is the register storage the instruction used).
static bool mmio_complete_pending() {
  if (g_mmio_trace->pending_page_index == 9U && g_mmio_trace->pending_write) {
    std::uint32_t command = 0U;
    std::memcpy(&command,
                reinterpret_cast<const void *>(g_mmio_trace->pending_address),
                4U);
    if (!g_mmio_trace->guest_pif_boot ||
        g_mmio_trace->pending_address - reinterpret_cast<std::uintptr_t>(
                                            g_mmio_trace->pending_page) !=
            0x7fcU ||
        !g_mmio_trace->pif_boot.write(command)) {
      ++g_mmio_trace->unsupported_accesses;
      return false;
    }
    const auto control = g_mmio_trace->pif_boot.read();
    std::memcpy(reinterpret_cast<void *>(g_mmio_trace->pending_address),
                &control, 4U);
    if (g_mmio_trace->guest_execution) {
      if (!g_mmio_trace->si_dma.boot_command(g_mmio_trace->guest_count)) {
        ++g_mmio_trace->unsupported_accesses;
        return false;
      }
      // Independently phased direct PIF-command-8 probe: SI assertion is
      // 2304 Count ticks after retirement, not immediate acknowledgement.
    }
  }
  if (g_mmio_trace->guest_sp_status && g_mmio_trace->pending_write &&
      (g_mmio_trace->pending_page_index == 0U ||
       g_mmio_trace->pending_page_index == 8U)) {
    std::uint32_t command = 0U;
    std::memcpy(&command,
                reinterpret_cast<const void *>(g_mmio_trace->pending_address),
                4U);
    const auto offset = static_cast<std::uint32_t>(
        g_mmio_trace->pending_address -
        reinterpret_cast<std::uintptr_t>(g_mmio_trace->pending_page));
    if (!apply_sp_register_write(*g_mmio_trace,
                                 g_mmio_trace->pending_page_index, offset,
                                 command)) {
      ++g_mmio_trace->unsupported_accesses;
      return false;
    }
    if (g_mmio_trace->pending_page_index == 0U && offset == 0x10U)
      std::memcpy(reinterpret_cast<void *>(g_mmio_trace->pending_address),
                  &command, 4U);
  }
  if (g_mmio_trace->guest_mi_mask && g_mmio_trace->pending_write &&
      g_mmio_trace->pending_page_index == 2U &&
      g_mmio_trace->pending_address ==
          reinterpret_cast<std::uintptr_t>(g_mmio_trace->pending_page) +
              0x0cU) {
    std::uint32_t command = 0U;
    std::memcpy(&command,
                reinterpret_cast<const void *>(g_mmio_trace->pending_address),
                4U);
    if (!g_mmio_trace->mi_mask.command(command)) {
      ++g_mmio_trace->unsupported_accesses;
      return false;
    }
    const auto mask = g_mmio_trace->mi_mask.read();
    std::memcpy(reinterpret_cast<void *>(g_mmio_trace->pending_address),
                &mask, 4U);
  }
  if (g_mmio_trace->guest_execution && g_mmio_trace->pending_write) {
    ++g_mmio_trace->execution_io_revision;
    const auto offset = static_cast<std::uint32_t>(
        g_mmio_trace->pending_address -
        reinterpret_cast<std::uintptr_t>(g_mmio_trace->pending_page));
    std::uint32_t value = 0U;
    std::memcpy(&value,
                reinterpret_cast<const void *>(g_mmio_trace->pending_address),
                4U);
    g_mmio_trace->device_write_page =
        static_cast<std::uint32_t>(g_mmio_trace->pending_page_index);
    g_mmio_trace->device_write_offset = offset;
    g_mmio_trace->device_write_value = value;
    if (g_mmio_trace->pending_page_index == 2U && offset == 0U &&
        (value & 0x800U))
      g_mmio_trace->mi_pending &= ~32U;
    if (g_mmio_trace->pending_page_index == 3U) {
      if (offset == 0x10U) {
        if (g_mmio_trace->mi_pending & 8U)
          ++g_mmio_trace->vi_acknowledgements;
        g_mmio_trace->mi_pending &= ~8U;
      }
      if (!g_mmio_trace->vi_clock.write(offset,value,g_mmio_trace->guest_count))
        g_mmio_trace->device_error = "invalid-vi-clock-transaction";
      if (g_mmio_trace->observe_visible_fields && offset != 0x10U && offset != 0x0cU) {
        g_mmio_trace->vi_visible_at =
            g_mmio_trace->vi_clock.first_visible_line_in_field().value_or(UINT64_MAX);
        g_mmio_trace->visible_field_sampled = false;
      }
      g_mmio_trace->vi_next=g_mmio_trace->vi_clock.deadline().value_or(UINT64_MAX);
      g_mmio_trace->mi_pending=(g_mmio_trace->mi_pending&~8U) |
          (g_mmio_trace->vi_clock.interrupt()?8U:0U);
    }
    if (g_mmio_trace->pending_page_index == 7U) {
      g_mmio_trace->device_si_offset = offset;
      g_mmio_trace->device_si_value = value;
      g_mmio_trace->device_si_prior_deadline =
          g_mmio_trace->si_dma.deadline();
      ++g_mmio_trace->device_si_sequence;
      if (!g_mmio_trace->si_dma.write(offset, value,
                                      g_mmio_trace->guest_count,
                                      g_mmio_trace->device_rdram))
        g_mmio_trace->device_error = "unsupported-si-transaction";
      g_mmio_trace->mi_pending = (g_mmio_trace->mi_pending & ~2U) |
                                 (g_mmio_trace->si_dma.interrupt() ? 2U : 0U);
    }
    if (g_mmio_trace->pending_page_index == 4U) {
      if (!g_mmio_trace->ai_dma.write(
              offset, value, g_mmio_trace->guest_count,
              g_mmio_trace->device_rdram.size()))
        g_mmio_trace->device_error = "unsupported-ai-transaction";
      g_mmio_trace->mi_pending = (g_mmio_trace->mi_pending & ~4U) |
                                 (g_mmio_trace->ai_dma.interrupt() ? 4U : 0U);
    }
    if (g_mmio_trace->pending_page_index == 5U) {

      g_mmio_trace->device_pi_offset = offset;
      g_mmio_trace->device_pi_value = value;
      if (!g_mmio_trace->pi_dma.write(
              offset, value, g_mmio_trace->guest_count,
              g_mmio_trace->device_rdram, g_mmio_trace->device_rom,
              [](void *device, bool to_ram, std::uint32_t cart,
                 std::uint32_t dram, std::uint32_t length,
                 std::span<std::uint8_t> ram) {
                auto& owner=*static_cast<MmioTrace*>(device);
                return owner.flash_bus.transfer(to_ram,cart,dram,length,ram,owner.guest_count);
              },
              g_mmio_trace,
              g_mmio_trace->native_rom_completion &&
                  g_mmio_trace->native_elapsed_time))
        g_mmio_trace->device_error = "unsupported-pi-transaction";
      g_mmio_trace->mi_pending =
          (g_mmio_trace->mi_pending & ~16U) |
          (g_mmio_trace->pi_dma.interrupt() ? 16U : 0U);
    }
    if (g_mmio_trace->pending_page_index >= 10U) {
      const bool valid =
          offset == 0U && (g_mmio_trace->pending_page_index == 10U
                               ? g_mmio_trace->flash_bus.write_status(value,g_mmio_trace->guest_count)
                               : g_mmio_trace->pending_page_index == 11U &&
                                     g_mmio_trace->flash_bus.command(
                                         value, g_mmio_trace->guest_count));
      if (!valid)
        g_mmio_trace->device_error = "unsupported-flash-command";
    }
  }
  if (g_mmio_trace->pending_write && g_mmio_trace->pending_page_index == 4U) {
    const auto page =
        reinterpret_cast<std::uintptr_t>(g_mmio_trace->pending_page);
    const auto offset =
        static_cast<std::uint32_t>(g_mmio_trace->pending_address - page);
    std::uint32_t value = 0U;
    std::memcpy(&value,
                reinterpret_cast<const void *>(g_mmio_trace->pending_address),
                sizeof(value));
    ++g_mmio_trace->ai_register_writes;
    switch (offset) {
    case 0x00U:
      g_mmio_trace->ai_dram_address = value;
      break;
    case 0x04U:
      g_mmio_trace->ai_length = value;
      ++g_mmio_trace->ai_buffer_submissions;
      if (value != 0U) {
        if (g_mmio_trace->ai_submission_write -
                g_mmio_trace->ai_submission_read >=
            MmioTrace::kAiSubmissionCapacity) {
          ++g_mmio_trace->ai_submission_overflows;
        } else {
          const std::size_t slot =
              static_cast<std::size_t>(g_mmio_trace->ai_submission_write %
                                       MmioTrace::kAiSubmissionCapacity);
          g_mmio_trace->ai_submissions[slot] = {g_mmio_trace->ai_dram_address,
                                                value,
                                                g_mmio_trace->ai_dac_rate};
          if (g_mmio_trace->trace_audio_payloads) {
            auto &submission = g_mmio_trace->ai_submissions[slot];
            submission.submitted_count = g_mmio_trace->guest_count;
            submission.payload_hash = g_mmio_trace->audio_payload_hash(
                submission.address, submission.length);
          }
          ++g_mmio_trace->ai_submission_write;
        }
      }
      break;
    case 0x08U:
      g_mmio_trace->ai_control = value;
      break;
    case 0x10U:
      g_mmio_trace->ai_dac_rate = value;
      break;
    case 0x14U:
      g_mmio_trace->ai_bit_rate = value;
      break;
    default:
      break;
    }
  }
  return true;
}

static_assert(offsetof(CONTEXT, R15) - offsetof(CONTEXT, Rax) == 15U * sizeof(DWORD64),
              "CONTEXT integer registers must be contiguous in encoding order");

// True when `address` lies in committed, readable memory (the code page after a
// faulting instruction's page). Guard and no-access pages are not read.
static bool mmio_code_page_readable(std::uintptr_t address) {
  MEMORY_BASIC_INFORMATION info{};
  if (VirtualQuery(reinterpret_cast<const void *>(address), &info, sizeof(info)) != sizeof(info))
    return false;
  if (info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0U)
    return false;
  constexpr DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                              PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
  return (info.Protect & kReadable) != 0U;
}

// In-place mode (default): MMIO pages stay PAGE_NOACCESS and the registers live
// in MmioTrace::registers. A decodable move is completed here with the same
// device logic, without a single step or a protection change, which cost tens
// of microseconds per access (PERF-DEVICE-CLOCK-20261124). Any other instruction
// is single-stepped against the page, exactly as in guard mode.
static LONG mmio_inplace_access(EXCEPTION_POINTERS *exception, std::size_t index,
                                std::uintptr_t page, std::uintptr_t address) {
  auto &trace = *g_mmio_trace;
  CONTEXT &context = *exception->ContextRecord;
  const bool write = exception->ExceptionRecord->ExceptionInformation[0] == 1U;
  const auto offset = static_cast<std::uint32_t>(address - page);
  if (trace.profile_faults) {
    QueryPerformanceCounter(&trace.fault_started);
    auto &cost = trace.fault_costs[index];
    if (write)
      ++cost.writes;
    else
      ++cost.reads;
  }
  const auto rip = static_cast<std::uintptr_t>(context.Rip);
  // A move that straddles a code page boundary is decoded whole when the next
  // page is readable code. Without its tail it would be single-stepped: in one
  // US build the MI-mask fallback load of jfg_mmio_mask_read32 sat two bytes
  // before a boundary and every access was stepped (code-audit-20261124).
  const auto boundary = (rip | 0xFFFU) + 1U;
  const std::size_t available = jfg::boot::x64_instruction_window(
      rip, boundary - rip < 15U && mmio_code_page_readable(boundary));
  jfg::boot::X64MemoryMove move;
  const bool decoded =
      jfg::boot::decode_x64_memory_move(reinterpret_cast<const std::uint8_t *>(rip), available, move) &&
      (move.kind != jfg::boot::X64MemoryMove::Kind::load) == write &&
      offset + move.width <= kMmioPageSize;
  if (!decoded) {
    DWORD previous = 0U;
    if (VirtualProtect(reinterpret_cast<void *>(page), kMmioPageSize, PAGE_READWRITE, &previous) == 0)
      return EXCEPTION_CONTINUE_SEARCH;
    std::memcpy(reinterpret_cast<void *>(page), trace.registers[index].data(), kMmioPageSize);
    if (!mmio_prepare_access(index, address, offset, write, address)) {
      (void)VirtualProtect(reinterpret_cast<void *>(page), kMmioPageSize, PAGE_NOACCESS, &previous);
      return EXCEPTION_CONTINUE_SEARCH;
    }
    if (trace.stepped_accesses++ < 16U) {
      const auto *code = reinterpret_cast<const std::uint8_t *>(rip);
      std::fprintf(stderr, "jfg-mmio-stepped page=%zu offset=%03x write=%d bytes=", index,
                   static_cast<unsigned>(offset), write ? 1 : 0);
      for (std::size_t i = 0U; i < available; ++i)
        std::fprintf(stderr, "%02x", static_cast<unsigned>(code[i]));
      std::fputc('\n', stderr);
      std::fflush(stderr);
    }
    trace.pending_page = trace.pages[index];
    trace.pending_page_index = index;
    trace.pending_address = address;
    trace.pending_write = write;
    trace.pending_thread = GetCurrentThreadId();
    context.EFlags |= DWORD{0x100U};
    return EXCEPTION_CONTINUE_EXECUTION;
  }
  auto *const shadow = trace.registers[index].data();
  const auto storage = reinterpret_cast<std::uintptr_t>(shadow) + offset;
  if (!mmio_prepare_access(index, address, offset, write, storage))
    return EXCEPTION_CONTINUE_SEARCH;
  auto *const registers = reinterpret_cast<std::uint64_t *>(&context.Rax);
  if (move.kind == jfg::boot::X64MemoryMove::Kind::load) {
    std::uint64_t value = 0U;
    std::memcpy(&value, shadow + offset, move.width);
    jfg::boot::apply_x64_load(registers, move, value);
  } else {
    const auto value = jfg::boot::x64_store_value(registers, move);
    std::memcpy(shadow + offset, &value, move.width);
  }
  trace.pending_page = shadow;
  trace.pending_page_index = index;
  trace.pending_address = storage;
  trace.pending_write = write;
  trace.pending_thread = GetCurrentThreadId();
  const bool completed = mmio_complete_pending();
  trace.pending_page = nullptr;
  trace.pending_page_index = SIZE_MAX;
  trace.pending_address = 0U;
  trace.pending_write = false;
  trace.pending_thread = 0U;
  if (!completed)
    return EXCEPTION_CONTINUE_SEARCH;
  context.Rip += move.length;
  ++trace.inplace_accesses;
  if (trace.profile_faults) {
    LARGE_INTEGER end{};
    QueryPerformanceCounter(&end);
    if (end.QuadPart >= trace.fault_started.QuadPart) {
      const auto elapsed = static_cast<std::uint64_t>(end.QuadPart - trace.fault_started.QuadPart);
      auto &cost = trace.fault_costs[index];
      cost.qpc += elapsed;
      cost.max_qpc = (std::max)(cost.max_qpc, elapsed);
    }
  }
  return EXCEPTION_CONTINUE_EXECUTION;
}

// Device-register access from a generated routine variant (direct_io_access.cpp):
// the in-place path without an exception. The device logic, its order and the
// journal are those of a trapped access. False leaves the original access to
// trap exactly as before (not a device register, in-place mode off, a stepped
// access pending, or a device that rejects the access).
constexpr DWORD kDirectIoDeviceFailure = 0xE04A4D49U;
extern "C" bool jfg_io_access(std::uint8_t *host_pointer, unsigned width, bool write,
                              std::uint64_t *value) {
  auto *const trace = g_mmio_trace;
  if (trace == nullptr || !trace->inplace_traps || !trace->direct_io ||
      trace->pending_page != nullptr)
    return false;
  const auto host = reinterpret_cast<std::uintptr_t>(host_pointer);
  for (std::size_t index = 0U; index < trace->pages.size(); ++index) {
    const auto page = reinterpret_cast<std::uintptr_t>(trace->pages[index]);
    if (host < page || host >= page + kMmioPageSize)
      continue;
    const auto offset = static_cast<std::uint32_t>(host - page);
    if (offset + width > kMmioPageSize)
      return false;
    auto *const shadow = trace->registers[index].data();
    const auto storage = reinterpret_cast<std::uintptr_t>(shadow) + offset;
    if (!mmio_prepare_access(index, host, offset, write, storage))
      return false;
    if (write) {
      std::memcpy(shadow + offset, value, width);
    } else {
      *value = 0U;
      std::memcpy(value, shadow + offset, width);
    }
    trace->pending_page = shadow;
    trace->pending_page_index = index;
    trace->pending_address = storage;
    trace->pending_write = write;
    trace->pending_thread = GetCurrentThreadId();
    const bool completed = mmio_complete_pending();
    trace->pending_page = nullptr;
    trace->pending_page_index = SIZE_MAX;
    trace->pending_address = 0U;
    trace->pending_write = false;
    trace->pending_thread = 0U;
    // A trapped access with the same failure ends the process; so does this.
    if (!completed)
      RaiseException(kDirectIoDeviceFailure, EXCEPTION_NONCONTINUABLE, 0U, nullptr);
    ++trace->direct_io_accesses;
    return true;
  }
  return false;
}

LONG CALLBACK mmio_exception_handler(EXCEPTION_POINTERS *exception) {
  if (g_mmio_trace == nullptr || exception == nullptr ||
      exception->ExceptionRecord == nullptr ||
      exception->ContextRecord == nullptr)
    return EXCEPTION_CONTINUE_SEARCH;
  const DWORD code = exception->ExceptionRecord->ExceptionCode;
  if (code == EXCEPTION_SINGLE_STEP && g_mmio_trace->pending_page != nullptr &&
      g_mmio_trace->pending_thread == GetCurrentThreadId()) {
    if (!mmio_complete_pending())
      return EXCEPTION_CONTINUE_SEARCH;
    DWORD previous = 0U;
    if (g_mmio_trace->inplace_traps) {
      // Stepped access in in-place mode: the page held the registers for the
      // instruction; return them to the shadow and make the page inaccessible.
      std::memcpy(g_mmio_trace->registers[g_mmio_trace->pending_page_index].data(),
                  g_mmio_trace->pending_page, kMmioPageSize);
      (void)VirtualProtect(g_mmio_trace->pending_page, kMmioPageSize,
                           PAGE_NOACCESS, &previous);
    } else {
      (void)VirtualProtect(g_mmio_trace->pending_page, kMmioPageSize,
                           PAGE_READWRITE | PAGE_GUARD, &previous);
    }
    if (g_mmio_trace->profile_faults) {
      LARGE_INTEGER end{};
      QueryPerformanceCounter(&end);
      if (end.QuadPart >= g_mmio_trace->fault_started.QuadPart) {
        const auto elapsed = static_cast<std::uint64_t>(
            end.QuadPart - g_mmio_trace->fault_started.QuadPart);
        auto &cost =
            g_mmio_trace->fault_costs[g_mmio_trace->pending_page_index];
        cost.qpc += elapsed;
        cost.max_qpc = (std::max)(cost.max_qpc, elapsed);
      }
    }
    g_mmio_trace->pending_page = nullptr;
    g_mmio_trace->pending_page_index = SIZE_MAX;
    g_mmio_trace->pending_address = 0U;
    g_mmio_trace->pending_write = false;
    g_mmio_trace->pending_thread = 0U;
    exception->ContextRecord->EFlags &= ~DWORD{0x100U};
    return EXCEPTION_CONTINUE_EXECUTION;
  }
  if (code == EXCEPTION_ACCESS_VIOLATION && g_mmio_trace->inplace_traps &&
      exception->ExceptionRecord->NumberParameters >= 2U &&
      exception->ExceptionRecord->ExceptionInformation[0] <= 1U) {
    const auto faulting = static_cast<std::uintptr_t>(
        exception->ExceptionRecord->ExceptionInformation[1]);
    for (std::size_t index = 0U; index < g_mmio_trace->pages.size(); ++index) {
      const auto page = reinterpret_cast<std::uintptr_t>(g_mmio_trace->pages[index]);
      if (faulting >= page && faulting < page + kMmioPageSize)
        return mmio_inplace_access(exception, index, page, faulting);
    }
    return EXCEPTION_CONTINUE_SEARCH;
  }
  if (code != STATUS_GUARD_PAGE_VIOLATION ||
      exception->ExceptionRecord->NumberParameters < 2U)
    return EXCEPTION_CONTINUE_SEARCH;
  const auto address = static_cast<std::uintptr_t>(
      exception->ExceptionRecord->ExceptionInformation[1]);
  for (std::size_t index = 0U; index < g_mmio_trace->pages.size(); ++index) {
    const auto page =
        reinterpret_cast<std::uintptr_t>(g_mmio_trace->pages[index]);
    if (address < page || address >= page + kMmioPageSize)
      continue;
    const bool write =
        exception->ExceptionRecord->ExceptionInformation[0] == 1U;
    const auto offset = static_cast<std::uint32_t>(address - page);
    if (g_mmio_trace->profile_faults) {
      QueryPerformanceCounter(&g_mmio_trace->fault_started);
      auto &cost = g_mmio_trace->fault_costs[index];
      if (write)
        ++cost.writes;
      else
        ++cost.reads;
    }
    if (!mmio_prepare_access(index, address, offset, write, address))
      return EXCEPTION_CONTINUE_SEARCH;
    g_mmio_trace->pending_page = g_mmio_trace->pages[index];
    g_mmio_trace->pending_page_index = index;
    g_mmio_trace->pending_address = address;
    g_mmio_trace->pending_write = write;
    g_mmio_trace->pending_thread = GetCurrentThreadId();
    exception->ContextRecord->EFlags |= DWORD{0x100U};
    return EXCEPTION_CONTINUE_EXECUTION;
  }
  return EXCEPTION_CONTINUE_SEARCH;
}
#endif

GuestBacking::~GuestBacking() {
#if defined(_WIN32)
  if (exception_handler_ != nullptr)
    (void)RemoveVectoredExceptionHandler(exception_handler_);
  if (g_mmio_trace == &mmio_trace_)
    g_mmio_trace = nullptr;
  if (alias_ != nullptr)
    UnmapViewOfFile(alias_);
  if (cart_cached_ != nullptr)
    UnmapViewOfFile(cart_cached_);
  if (cart_uncached_ != nullptr)
    UnmapViewOfFile(cart_uncached_);
  if (base_ != nullptr)
    UnmapViewOfFile(base_);
  for (void *page : mmio_)
    if (page != nullptr)
      (void)VirtualFree(page, 0U, MEM_RELEASE);
  for (void *region : overlays_)
    if (region != nullptr)
      (void)VirtualFree(region, 0U, MEM_RELEASE);
  release_gaps();
  if (mapping_ != nullptr)
    CloseHandle(mapping_);
  if (rom_mapping_ != nullptr)
    CloseHandle(rom_mapping_);
#endif
}

bool GuestBacking::create() {
#if defined(_WIN32)
  mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                0U, static_cast<DWORD>(kRdramSize), nullptr);
  rom_mapping_ =
      CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0U,
                         static_cast<DWORD>(kRomSize), nullptr);
  if (mapping_ == nullptr || rom_mapping_ == nullptr)
    return false;
  for (unsigned attempt = 0U; attempt < 16U; ++attempt) {
    // Find room for the whole reachable range, not only the mapped window.
    void *candidate = VirtualAlloc(nullptr, kGuestReservationBelow + kGuestReservationSpan,
                                   MEM_RESERVE, PAGE_NOACCESS);
    if (candidate == nullptr)
      return false;
    (void)VirtualFree(candidate, 0U, MEM_RELEASE);
    void *const base_address = reinterpret_cast<void *>(
        reinterpret_cast<std::uintptr_t>(candidate) + kGuestReservationBelow);
    base_ = static_cast<std::uint8_t *>(MapViewOfFileEx(
        mapping_, FILE_MAP_ALL_ACCESS, 0U, 0U, kRdramSize, base_address));
    if (base_ == nullptr)
      continue;
    void *alias_address = reinterpret_cast<void *>(
        reinterpret_cast<std::uintptr_t>(base_) + kKseg1AliasOffset);
    alias_ = static_cast<std::uint8_t *>(MapViewOfFileEx(
        mapping_, FILE_MAP_ALL_ACCESS, 0U, 0U, kRdramSize, alias_address));
    void *const cart_cached_address = reinterpret_cast<void *>(
        reinterpret_cast<std::uintptr_t>(base_) + kCartCachedAliasOffset);
    cart_cached_ = static_cast<std::uint8_t *>(
        MapViewOfFileEx(rom_mapping_, FILE_MAP_ALL_ACCESS, 0U, 0U, kRomSize,
                        cart_cached_address));
    void *const cart_uncached_address = reinterpret_cast<void *>(
        reinterpret_cast<std::uintptr_t>(base_) + kCartUncachedAliasOffset);
    cart_uncached_ = static_cast<std::uint8_t *>(MapViewOfFileEx(
        rom_mapping_, FILE_MAP_READ, 0U, 0U, kRomSize, cart_uncached_address));
    bool mmio_ok = alias_ != nullptr && cart_cached_ == cart_cached_address &&
                   cart_uncached_ == cart_uncached_address;
    for (std::size_t index = 0U; mmio_ok && index < mmio_.size(); ++index) {
      void *const page_address = reinterpret_cast<void *>(
          reinterpret_cast<std::uintptr_t>(base_) + kMmioHostOffsets[index]);
      mmio_[index] = VirtualAlloc(page_address, kMmioPageSize,
                                  MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
      mmio_ok = mmio_[index] == page_address;
    }
    if (mmio_ok) {
      overlays_.assign(jfg_generated_section_count(), nullptr);
      bool overlays_ok = true;
      for (std::uint32_t section = 0U;
           overlays_ok && section < overlays_.size(); ++section) {
        JfgGeneratedSectionMetadata metadata{};
        if (jfg_generated_section_metadata(section, &metadata) == 0) {
          overlays_ok = false;
          break;
        }
        if (metadata.is_overlay != 1U)
          continue;
        const std::uint64_t extent = std::uint64_t{metadata.text_size} +
                                     metadata.data_size + metadata.bss_size;
        const std::uint64_t allocation =
            (extent + kWindowsAllocationGranularity - 1U) &
            ~(std::uint64_t{kWindowsAllocationGranularity} - 1U);
        const std::uint64_t host_offset =
            std::uint64_t{0x80000000U} + metadata.linked_vram;
        if (extent == 0U || allocation > SIZE_MAX ||
            host_offset > kGuestAddressSpan ||
            allocation > kGuestAddressSpan - host_offset) {
          overlays_ok = false;
          break;
        }
        void *const overlay_address = reinterpret_cast<void *>(
            reinterpret_cast<std::uintptr_t>(base_) + host_offset);
        overlays_[section] =
            VirtualAlloc(overlay_address, static_cast<std::size_t>(allocation),
                         MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        overlays_ok = overlays_[section] == overlay_address;
      }
      // The span was released so the views could be placed; anything
      // the host allocated into a gap since then would be reachable by
      // a wild guest pointer instead of faulting. Re-reserve every
      // remaining free gap as no-access memory, and treat a gap that is
      // no longer free as a failed attempt.
      if (overlays_ok && reserve_gaps())
        return true;
    }
    release_gaps();
    for (void *&region : overlays_) {
      if (region != nullptr)
        (void)VirtualFree(region, 0U, MEM_RELEASE);
      region = nullptr;
    }
    overlays_.clear();
    for (void *&page : mmio_) {
      if (page != nullptr)
        (void)VirtualFree(page, 0U, MEM_RELEASE);
      page = nullptr;
    }
    if (alias_ != nullptr)
      UnmapViewOfFile(alias_);
    alias_ = nullptr;
    if (cart_cached_ != nullptr)
      UnmapViewOfFile(cart_cached_);
    cart_cached_ = nullptr;
    if (cart_uncached_ != nullptr)
      UnmapViewOfFile(cart_uncached_);
    cart_uncached_ = nullptr;
    UnmapViewOfFile(base_);
    base_ = nullptr;
  }
  return false;
#else
  bytes_.resize(kRdramSize);
  return true;
#endif
}

std::span<std::uint8_t> GuestBacking::bytes() noexcept {
#if defined(_WIN32)
  return {base_, base_ == nullptr ? 0U : kRdramSize};
#else
  return bytes_;
#endif
}

#if defined(_WIN32)
std::size_t GuestBacking::reserved_gap_count() const noexcept {
  return gaps_.size();
}

bool GuestBacking::reserve_gaps() {
  const std::uintptr_t begin =
      reinterpret_cast<std::uintptr_t>(base_) - kGuestReservationBelow;
  const std::uintptr_t end =
      reinterpret_cast<std::uintptr_t>(base_) + kGuestReservationSpan;
  std::uintptr_t cursor = begin;
  while (cursor < end) {
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(reinterpret_cast<void *>(cursor), &info, sizeof(info)) ==
        0U)
      return false;
    const std::uintptr_t region_begin =
        reinterpret_cast<std::uintptr_t>(info.BaseAddress);
    const std::uintptr_t region_end = region_begin + info.RegionSize;
    if (info.State == MEM_FREE) {
      // Reservations are placed at allocation granularity. A free tail
      // below the next 64 KiB boundary cannot be claimed by any other
      // allocation either, so it is safe to leave unreserved.
      const std::uintptr_t gap_begin =
          ((std::max)(region_begin, cursor) + kWindowsAllocationGranularity -
           1U) &
          ~(std::uintptr_t{kWindowsAllocationGranularity} - 1U);
      const std::uintptr_t gap_end = (std::min)(region_end, end);
      if (gap_begin < gap_end) {
        void *const reserved =
            VirtualAlloc(reinterpret_cast<void *>(gap_begin),
                         gap_end - gap_begin, MEM_RESERVE, PAGE_NOACCESS);
        if (reserved != reinterpret_cast<void *>(gap_begin)) {
          if (reserved != nullptr)
            (void)VirtualFree(reserved, 0U, MEM_RELEASE);
          return false;
        }
        gaps_.push_back(reserved);
      }
    }
    if (region_end <= cursor)
      return false;
    cursor = region_end;
  }
  return true;
}

void GuestBacking::release_gaps() noexcept {
  for (void *gap : gaps_)
    if (gap != nullptr)
      (void)VirtualFree(gap, 0U, MEM_RELEASE);
  gaps_.clear();
}

#endif

bool GuestBacking::arm_mmio_monitor(EventJournal &journal) noexcept {
#if defined(_WIN32)
  mmio_trace_.journal = &journal;
  mmio_trace_.pages = mmio_;
  g_mmio_trace = &mmio_trace_;
  exception_handler_ = AddVectoredExceptionHandler(1U, mmio_exception_handler);
  if (exception_handler_ == nullptr) {
    g_mmio_trace = nullptr;
    return false;
  }
  // JFG_DIAGNOSTIC_MMIO_STEP=1 keeps the original guard-page/single-step traps
  // (A/B qualification). Device behaviour is the same in both modes.
  char step_flag[2]{};
  const auto step_length = GetEnvironmentVariableA("JFG_DIAGNOSTIC_MMIO_STEP", step_flag, 2U);
  mmio_trace_.inplace_traps = !(step_length == 1U && step_flag[0] == '1');
  char direct_flag[2]{};
  const auto direct_length = GetEnvironmentVariableA("JFG_DIAGNOSTIC_MMIO_DIRECT", direct_flag, 2U);
  mmio_trace_.direct_io = !(direct_length == 1U && direct_flag[0] == '0');
  for (std::size_t index = 0U; index < mmio_.size(); ++index) {
    void *const page = mmio_[index];
    DWORD previous = 0U;
    if (page == nullptr)
      return false;
    if (mmio_trace_.inplace_traps) {
      std::memcpy(mmio_trace_.registers[index].data(), page, kMmioPageSize);
      if (VirtualProtect(page, kMmioPageSize, PAGE_NOACCESS, &previous) == 0)
        return false;
    } else if (VirtualProtect(page, kMmioPageSize, PAGE_READWRITE | PAGE_GUARD,
                              &previous) == 0) {
      return false;
    }
  }
  return true;
#else
  (void)journal;
  return false;
#endif
}

const MmioTrace &GuestBacking::mmio_trace() const noexcept {
  return mmio_trace_;
}

MmioTrace &GuestBacking::mmio_trace() noexcept { return mmio_trace_; }

bool GuestBacking::load_overlay_images(
    const std::span<const std::uint8_t> rom) noexcept {
#if defined(_WIN32)
  if (rom.size() != kRomSize || cart_cached_ == nullptr ||
      cart_uncached_ == nullptr ||
      overlays_.size() != jfg_generated_section_count())
    return false;
  for (std::size_t index = 0U; index < rom.size(); ++index)
    cart_cached_[index ^ 3U] = rom[index];
  DWORD previous = 0U;
  if (VirtualProtect(cart_cached_, kRomSize, PAGE_READONLY, &previous) == 0 ||
      VirtualProtect(cart_uncached_, kRomSize, PAGE_READONLY, &previous) == 0)
    return false;
  for (std::uint32_t section = 0U; section < overlays_.size(); ++section) {
    JfgGeneratedSectionMetadata metadata{};
    if (jfg_generated_section_metadata(section, &metadata) == 0)
      return false;
    if (metadata.is_overlay != 1U)
      continue;
    const std::uint64_t initialized =
        std::uint64_t{metadata.text_size} + metadata.data_size;
    if (overlays_[section] == nullptr || metadata.rom_start > rom.size() ||
        initialized > rom.size() - metadata.rom_start)
      return false;
    auto *destination = static_cast<std::uint8_t *>(overlays_[section]);
    for (std::size_t index = 0U; index < static_cast<std::size_t>(initialized);
         ++index) {
      destination[index ^ 3U] = rom[metadata.rom_start + index];
    }
  }
  return true;
#else
  (void)rom;
  return false;
#endif
}
} // namespace jfg::boot::native::detail
