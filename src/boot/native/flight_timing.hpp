// Private NTSC-U observer for the SummerCart flight-timing wire format (issue 48).
// Included inside the native host namespace after the regional bindings and State.
namespace flight_timing {
enum Event : unsigned { update = 1, shot, passes_away, fall, contact, remove, free_request };
constexpr auto unknown = 0x80000000U;
// Same NTSC-U guest variable as the cartridge recorder's VI field.
constexpr std::uint32_t guest_vi_counter = 0x8010598cU;
constexpr auto collision = game_overlay_token("overlay.collision.squaddie_control") - 0x10600U;

inline unsigned species(const NativeGameMemory& ram, std::uint32_t actor) {
  if (!ram.valid(actor, 0xa4) || ram.u16(actor + game_member("layout.actor.type")) != 24) return 0;
  const auto header = ram.u32(actor + game_member("layout.actor.header"));
  if (!ram.valid(header, 20)) return 0;
  if (ram.u32(header+4) == 0x44726167 && ram.u32(header+8) == 0x47616c61 &&
      ram.u32(header+12) == 0x7869616e && !ram.u8(header+16)) return 1; // DragGalaxian
  if (ram.u32(header+4) == 0x47616c61 && ram.u32(header+8) == 0x7869616e &&
      ram.u8(header+12) == '5' && !ram.u8(header+13)) return 2; // Galaxian5
  return 0;
}

inline void record(State& state, Event event, std::uint32_t actor, std::uint32_t timestep = unknown) {
  const auto host_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
  NativeGameMemory ram({state.rdram, kRdramSize});
  const auto type = species(ram, actor);
  if (!type || (event == free_request && ram.u8(actor+0xa0))) return;
  const auto properties = ram.u32(actor+0x4c);
  const auto health = ram.valid(properties, 8) ? static_cast<std::uint32_t>(
      static_cast<std::int32_t>(ram.s16(properties+6))) : unknown;
  const auto room = game_view(ram).u32(game_data_ref("globals.currentLevel"));
  state.flight_trace.event("flight-v1", {++state.flight_sequence, static_cast<std::uint32_t>(state.cpu_count),
      state.vi_retraces, state.flight_stage, event, actor, ram.u32(actor+0x68), ram.u16(actor+0x4a), health,
      ram.u32(actor+0xc), ram.u32(actor+0x10), ram.u32(actor+0x14),
      ram.u32(actor+0x1c), ram.u32(actor+0x20), ram.u32(actor+0x24), timestep,
      (room << 8) | type, static_cast<std::uint64_t>(host_ns)});
}

// NTSC-U __scHandleDP entry, also sampled by the cartridge scheduler observer.
constexpr std::uint32_t dp_handler = 0x80050924U;

inline void scene_dp(State& state) {
  const auto now = std::chrono::steady_clock::now();
  NativeGameMemory ram({state.rdram, kRdramSize});
  const auto game = game_view(ram);
  if (game.u8(game_data_ref("globals.frontendMode")) != 16U) return;
  const auto host_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
  state.flight_trace.event("scene-dp", {state.vi_retraces, game.u32(game_data_ref("globals.currentLevel")),
      static_cast<std::uint64_t>(host_ns), state.cpu_count});
}

// Sample the primary player at the same viFrameSync return as the cartridge.
inline void scene_frame(State& state) {
  NativeGameMemory ram({state.rdram, kRdramSize});
  const auto game = game_view(ram);
  if (game.u8(game_data_ref("globals.frontendMode")) != 16U) return;
  const auto list = game.u32(game_data_ref("globals.playerList"));
  const auto count = game.u32(game_data_ref("globals.playerCount"));
  auto actor = count && ram.valid(list, 4) ? ram.u32(list) : 0U;
  if (!actor || !ram.valid(actor, 0xa4)) actor = 0;
  const auto stick = (static_cast<unsigned>(ram.u8(game_data("diagnostic.controllerStickX"))) << 8) |
                     ram.u8(game_data("diagnostic.controllerStickY"));
  const auto host_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
  state.flight_trace.event("scene-frame", {state.vi_retraces, state.cpu_count,
      game.u32(game_data_ref("globals.currentLevel")), actor, actor ? ram.u16(actor+0x4a) : 0U,
      actor ? ram.u32(actor+0xc) : 0U, actor ? ram.u32(actor+0x10) : 0U,
      actor ? ram.u32(actor+0x14) : 0U, stick, game.u32(game_data_ref("globals.controlButtons")),
      game.u8(game_data_ref("globals.pauseActive")), game.u8(game_data_ref("globals.gVideoDeltaTime")),
      static_cast<std::uint64_t>(host_ns), ram.u32(guest_vi_counter)});
}

// NTSC-U scheduler callbacks shared with the cartridge workload recorder.
inline void workload(State& state, const char* event, std::uint32_t task = 0U) {
  NativeGameMemory ram({state.rdram, kRdramSize});
  if (game_view(ram).u32(game_data_ref("globals.currentLevel")) != 118U) return;
  const auto host_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
  const bool valid = task && ram.valid(task, 0x40U);
  const auto wait_queue = (ram.u32(0x800a35e4U) ? 0x80000000U : 0U) | (ram.u32(0x800fe4c0U) & 0xffffU);
  state.flight_trace.event(event, {state.flight_stage, state.vi_retraces, state.cpu_count,
      ram.u32(0x800feb88U), wait_queue, task, valid ? ram.u32(task) : 0U,
      valid ? ram.u32(task + 0x34U) : 0U, static_cast<std::uint64_t>(host_ns)});
}

inline void workload_enter(State& state, std::uint32_t target, std::uint32_t scheduler) {
  switch (target) {
    case game_code("game.viFrameSync"): workload(state, "work-sync-enter"); break;
    case game_code("game.rcpWaitDP"): workload(state, "work-wait-enter"); break;
    case 0x800507f8U:  // __scHandleRSP
    case dp_handler: {
      NativeGameMemory ram({state.rdram, kRdramSize});
      const bool rsp = target == 0x800507f8U;
      const auto offset = rsp ? 0x2f4U : 0x2f8U;
      const auto current = scheduler && ram.valid(scheduler, offset + 4U) ? ram.u32(scheduler + offset) : 0U;
      const auto task = current && ram.valid(current, 0x50U) ? current + 0x10U : 0U;
      workload(state, rsp ? "work-rsp-handler" : "work-dp-handler", task);
      break;
    }
  }
}

// Read the VI-selected RGB5551 image at the interrupt, before the guest
// handles it. This gives neutral/pressed runs a presentation-independent
// image boundary, including fields that never schedule a new host present.
inline void ground_video_field(State& state, const ViDeviceClock& clock) {
  static const bool enabled = [] {
    char value[2]{};
    return GetEnvironmentVariableA("JFG_DIAGNOSTIC_VI_IMAGE_TRACE", value, sizeof(value)) == 1 &&
        value[0] == '1';
  }();
  if (!enabled) return;
  const NativeGameMemory ram({state.rdram, kRdramSize});
  if (game_view(ram).u32(game_data_ref("globals.currentLevel")) != 118U) return;
  const auto scan = clock.scanout_at(state.cpu_count);
  if (!scan || (scan->control & 3U) != 2U || scan->width != 320U) return;
  auto copy = clock;
  const auto line = copy.current(state.cpu_count);
  if (!line) return;
  const unsigned pitch = scan->width * 2U;
  const unsigned displacement = pitch * (((scan->control & 64U) && (*line & 1U)) ? 2U : 1U);
  if (scan->origin < displacement) return;
  const auto address = scan->origin - displacement;
  if (address > kRdramSize - 320U * 240U * 2U) return;
  std::uint64_t hash = 14695981039346656037ULL;
  for (unsigned y = 0; y < 44; ++y) {
    const unsigned row = (2U * y + 1U) * 240U / 88U;
    for (unsigned x = 0; x < 72; ++x) {
      const unsigned column = (2U * x + 1U) * 320U / 144U;
      const auto value = ram.u16(0x80000000U + address + (row * 320U + column) * 2U);
      hash = (hash ^ (value >> 1U)) * 1099511628211ULL;
    }
  }
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  state.flight_trace.event("ground-vi-image", {state.vi_frames, state.vi_retraces, state.cpu_count,
      ram.u32(guest_vi_counter), address, scan->origin, hash, static_cast<std::uint64_t>(
          std::chrono::duration_cast<std::chrono::nanoseconds>(now).count())});
}

// Ground profile uses the same clock and word order as the cartridge's JFGA ring.
inline void ground_update(State& state, std::uint32_t target, const recomp_context& ctx) {
  if (target == 0x80044facU) {
    ++state.flight_stage;
    return;
  }
  const bool player = target == game_code("game.controlPlayer");
  if (!player && target != collision + 0x10600U) return;
  NativeGameMemory ram({state.rdram, kRdramSize});
  const auto actor = static_cast<std::uint32_t>(ctx.r4);
  if (!ram.valid(actor, 0xa4) || game_view(ram).u32(game_data_ref("globals.currentLevel")) != 118U) return;
  if (player) {
    const auto list = game_view(ram).u32(game_data_ref("globals.playerList"));
    if (!game_view(ram).u32(game_data_ref("globals.playerCount")) || !ram.valid(list, 4) || ram.u32(list) != actor) return;
  } else {
    const auto header = ram.u32(actor + game_member("layout.actor.header"));
    if (!ram.valid(header, 16) || ram.u32(header+4) != 0x5a6f6d62U || ram.u32(header+8) != 0x6965416eU ||
        ram.u8(header+12) != 't' || ram.u8(header+13)) return;
  }
  const auto host_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
  const auto stick = (static_cast<unsigned>(ram.u8(game_data("diagnostic.controllerStickX"))) << 8) |
                     ram.u8(game_data("diagnostic.controllerStickY"));
  state.flight_trace.event("ground-v1", {++state.flight_sequence, static_cast<std::uint32_t>(state.cpu_count),
      state.vi_retraces, state.flight_stage, player ? 3U : 1U, actor, stick, ram.u16(actor+0x4a),
      game_view(ram).u32(game_data_ref("globals.controlButtons")), ram.u32(actor+0xc), ram.u32(actor+0x10),
      ram.u32(actor+0x14), ram.u32(actor+0x1c), ram.u32(actor+0x20), ram.u32(actor+0x24),
      static_cast<std::uint32_t>(ctx.r5), (118U << 8) | (player ? 4U : 3U), static_cast<std::uint64_t>(host_ns)});
}

// Sample at the end of the same player call as ground-v1. The next entry can
// be a complete source update later than the movement being measured.
inline void ground_player_return(State& state, std::uint32_t actor) {
  NativeGameMemory ram({state.rdram, kRdramSize});
  const auto game = game_view(ram);
  const auto list = game.u32(game_data_ref("globals.playerList"));
  if (game.u32(game_data_ref("globals.currentLevel")) != 118U ||
      !game.u32(game_data_ref("globals.playerCount")) || !ram.valid(list, 4) ||
      ram.u32(list) != actor || !ram.valid(actor, 0x28)) return;
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  state.flight_trace.event("ground-player-return", {state.vi_retraces, state.cpu_count, actor,
      ram.u32(actor+0xc), ram.u32(actor+0x10), ram.u32(actor+0x14),
      static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count())});
}

// Only a positive return from this particular call in SquaddieControl enters its contact branch.
inline std::uint32_t enter(State& state, std::uint32_t target, const recomp_context& ctx) {
  if (state.ground_trace_enabled) {
    ground_update(state, target, ctx);
    return 0;
  }
  const auto actor = static_cast<std::uint32_t>(ctx.r4);
  switch (target) {
    case 0x80044facU: ++state.flight_stage; break; // same stage entry as the cartridge
    case collision+0x10600U: record(state, update, actor, static_cast<std::uint32_t>(ctx.r5)); break;
    case collision+0x10548U: record(state, shot, actor); break;
    case collision+0xc038U: record(state, passes_away, actor); break;
    case collision+0x9a14U: record(state, remove, actor); break;
    case game_code("game.objFreeObject"): record(state, free_request, actor); break;
    case collision+0x4f88U:
    case 0x80016208U: {
      if (!section_addresses) break;
      const auto base = static_cast<std::uint32_t>(section_addresses[game_module(OriginalModule::collision)]);
      const bool is_fall = target == collision+0x4f88U;
      if (static_cast<std::uint32_t>(ctx.r31) != base + (is_fall ? 0x11de4U : 0x11f70U) ||
          (is_fall && actor != 12U)) break;
      // Generated overlay globals live in the leased sparse guest mapping.
      // s2 is the collision module's named actor-pointer word at these two calls.
      constexpr auto module = game_module(OriginalModule::collision);
      constexpr auto member = game_overlay_data("flight.actor", OriginalModule::collision);
      static_assert(member + sizeof(std::uint32_t) <= game_overlay_extent(OriginalModule::collision));
      const auto pointer = static_cast<std::uint32_t>(ctx.r18);
      const auto offset = static_cast<std::uint32_t>(pointer - kKseg0);
      if (!state.active_overlay_sections.contains(module) ||
          base != jfg::game::linked::sections[module].linked_address ||
          pointer != base + member || offset > kGuestAddressSpan - sizeof(std::uint32_t)) break;
      std::uint32_t falling_actor{};
      std::memcpy(&falling_actor, state.rdram + offset, sizeof(falling_actor));
      if (!is_fall) return falling_actor;
      record(state, fall, falling_actor);
      break;
    }
  }
  return 0;
}
} // namespace flight_timing
