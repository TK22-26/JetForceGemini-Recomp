# PERF-DEVICE-CLOCK-20261124: Develop device-clock Play runs below real time in heavy scenes

- Severity: high for develop Play. The whole game, including music, runs at 0.81–0.88× in the first Mizar fight.
- Status: **candidate verified on this machine (`fix21`, in-place MMIO traps).** The first Mizar fight runs at 1.000× (worst 10 s 0.998×), and stretched audio is down 98% over 11.6 minutes, with the candidate capture monitor attached. Guest state is bit-identical to guard-trap builds in CPU-side parity replays. Unreleased and uncommitted; owner listening review pending; lower-end hardware not measured.
- Reported (UTC): 2026-11-24, by the owner after the [audit](code-audit-20261124.md) Mizar follow-up: "Fix this, irrelevant if native n64 slows down here thats a hardware limitation that shouldnt exist on a pc port". Later: "it doesnt feel slow it feel like the interpolation isnt on". The visual part is tracked in [RENDER-MIZAR-SLAM](mizar-slam-interpolation.md).
- Affected: develop USA Play with the default device clock (`timing=guest-cpu-and-rcp/play`), which enables the original RSP/RDP timing model. Released v1.5.0 uses the host clock and is not affected.
- Execution: guarded job `code-audit-20261124-device-speed` on the active audit investigation, owner approval "approved 2 horus". The shelved `high-refresh-rendering-20261011` investigation that owns the device-clock history was not reopened.

## Symptoms and reproduction

First Mizar fight, retained fixture: Juno with all weapons, infinite-health test mod, muted, Enhanced shadows, no game traces.

Real-N64 reference (2026-11-28, SummerCart recorder v5, [TIMING-MIZAR-ATTACKS](mizar-attack-frequency.md#console-session-2026-11-28-recorded-with-v5)): the console runs this fight at full speed, 59.83 retraces/s, and at 17.9 game updates/s (3–4 retraces per update). The develop build at 1.00× runs it at 18.2–18.5 updates/s with the same attack gaps.

- Develop device clock: 0.81–0.88× game speed, 14.4–15.6 game updates/s.
- Host clock: 0.94–1.0×.
- The timing trace's `os-host-vi` rows show 20–22 ms of host time per 16.7 ms guest VI. Lateness grows to 10–24 s and never recovers, by design ("Never catch up a stale clock").

## Evidence

- **Not CPU-bound.** A user-mode stack sampler (dbghelp `StackWalk64`, matched PDB) found no saturated thread. The guest CPU thread ran 44% of the time, the original-RSP worker 32%.
- **Waiting on each other:**
  - The guest thread spent 35% of samples in `WaitOnAddress`, under `advance_original_rsp` → `OriginalRspClock::advance`.
  - The RSP worker spent 74% in `WaitOnAddress`, under `jfg_measure_rsp_with_bus` → `sample_bus` → `RdramBusClock::at`.
- **Mechanism.** The RSP/RDP model charges RDRAM contention computed from the CPU's traffic in the same bus window. The worker therefore waits for the guest to finish each window, and the guest waits for the worker's frontier before passing it. The result is a fine-grained producer/consumer ping-pong.
- **Recording attempt.** An elevated WPR trace, recorded by the owner, could not be read: xperf and wpaexporter both abort with `0x80070032` on a provider event at the end of the trace. That attempt is retained; the user-mode sampler replaced it.

## Candidate change

`state.rdram_contention_lockstep` (default off in Play) gates creating the `RdramBusClock`. Without it the RSP/RDP model runs ahead with no CPU bus samples, exactly as on the host clock with the original RSP. Its timing depends only on its inputs, so it stays deterministic.

`JFG_DIAGNOSTIC_RDRAM_CONTENTION=1` restores the coupled contention model for hardware-parity work. Files: `src/boot/native/runtime_state.hpp`, `src/boot/native_boot.cpp`, `src/boot/native/guest_execution.cpp`.

## Results

All runs exited 0, in the same fight with the fixture above.

| Run | Speed | Game updates/s | Host ms per VI (mean / p50) | Lateness at end |
|---|---|---|---|---|
| Before | 0.831 | 14.9 | 21.4 / 21.4 | 21.7 s |
| Candidate | 0.946 | 18.7 | 17.9 / 20.0 | 6.0 s |
| Candidate (repeat) | 0.956 | 18.7 | 17.8 / 19.5 | 5.5 s |
| Candidate with `JFG_DIAGNOSTIC_RDRAM_CONTENTION=1` (control) | 0.839 | 15.3 | 21.1 / 22.4 | 20.0 s |

The control returns to the old speed, so the lockstep was the main cost.

**Combined build not yet measured clean.** The later build also contains the [RENDER-MIZAR-SLAM](mizar-slam-interpolation.md) interpolation rule and the concurrent session's newer working-tree changes. Its three untraced runs measured 0.739, 0.797 and 0.834×, but none on a quiet machine:
- Two overlapped the concurrent session's compiles, with system CPU 73–75% busy against about 25% for the runs above.
- The third overlapped an unrelated local ComfyUI process holding about 8 cores (68% busy).

These runs are not valid speed evidence. The combined build needs one run on an idle machine.

## Audio slows down in spots (owner report, 2026-11-24)

The owner heard the audio slow down in spots while reviewing the candidate, and asked for a long capture of audio timing only. Guarded job `code-audit-20261124-audio-capture` ran the first Mizar fight for 11.6 minutes:
- latest candidate `runtime-births2`, default device clock, Enhanced, infinite health;
- muted through a private `audio.ini`;
- only `JFG_PHASE8_PCM_CAPTURE` (PCM plus an events CSV) and the always-on VI timing trace;
- a quiet machine, 20% CPU.

**Results.**
- **Speed:** game speed 0.954× (worst 10 s window 0.879×). Per-second dips went down to 0.56× (at 417 s), and 44% of seconds were below 0.95×.
- **Clean delivery:** 0 device underruns and overruns in the game's counters; one `underrun` event; 236 missing frames in total.
- **Stretching:** output was time-stretched in **674 of 696 seconds**, about 13,000 stretched frames per second against about 22,500 delivered. It averaged 14,034 frames/s when the guest was below 0.90× and 12,677 frames/s at 0.98× or faster.

**Cause.** `ClockedPlayback` estimates the producer's rate from packet arrival. It time-stretches (slows, keeping pitch) whenever that estimate is below 0.955 or less than 125 ms is queued. With the device-clock guest at about 0.95× and dipping further, the estimate keeps crossing that threshold, so playback slows in spots. This is a symptom of the device clock not keeping real time; it is not a separate audio defect. The A1 latency drain engaged once (`anchor-drain-begin`/`end`). Released builds use the host clock, which does not clock audio to the guest.

**Remedy.** Bring the device clock to full real time (the remaining limits below). Changing the stretch threshold would hide the symptom and is not proposed. Private evidence: `code-audit-20261124-audio-capture/a1-audio-11min`, `audio-capture.json`.

## Fix-all renewal profile and an informative failure (2026-11-25)

Guarded job `code-audit-20261124-fixall`, steps 021 and 026. Muted, Enhanced, untraced, about 19% background CPU, no builders.

**Profile (step 021, runtime `fix6`, sampler attached, 0.89×).** Guest thread:
- **17%** waiting on the RSP frontier (`OriginalRspClock::advance` → `WaitOnAddress`);
- **19%** RT64 display-list processing at graphics-task launch (`submit_live_graphics_at_launch` → `Rt64Shell::submit`). Of that, 6% is RT64 `fullSync`, 6% is interpolation preparation and about 5% is display-list decoding;
- the rest is game code: the OS dispatcher, VI context swap, PI DMA start and scheduler, plus interrupt-mask handling.

The RSP thread is busy 52% of the time. Half of that is the cycle-level RSP issue model, and about 10% is the RDP display model.

**Informative failure: asynchronous submission (step 026).** The tried design ran graphics submission at launch on a dedicated shell thread, with every other renderer call waiting for it first. That keeps RT64 used by one thread at a time; the scene identity already comes from the frozen launch image. Measured in alternating order:

| Build | Run 1 | Run 2 | Worst 10 s |
|---|---|---|---|
| `fix7`, synchronous | 0.992× | 0.986× | 0.97×, 0.968× |
| `fix8`, asynchronous | 0.987× | 0.985× | 0.945×, 0.932× |

There was no gain. The guest calls the renderer again almost immediately after a launch, at the next VI framebuffer check or present, so the overlap is negligible. The change was reverted rather than kept as complexity with no effect.

**Current speed.** On this machine the candidate now averages about 0.985–0.99× in the Mizar fight, untraced, with worst 10-second windows of 0.93–0.97×. Brief dips below the 0.955 stretch threshold remain, so audio can still slow in spots.

## RSP/RDP timing model: replay parity harness and checkpoint fix (2026-11-25)

Owner direction: "go ahead with speed work now. Do option 1 with regression testing to verify that you are not introducing error". Job `code-audit-20261124-fixall`, steps 029–046.

**Regression method.** Rather than judging by eye, every model change must reproduce the unmodified model bit for bit on real jobs.

- A traced-only capture (`JFG_DIAGNOSTIC_RSP_TASK_DUMP` in `src/boot/rcp/original_rsp_clock.hpp`, armed by a trigger file) records live RSP jobs. Each record holds the SP image, the full RDRAM snapshot, display state, raster memory (new export/import in `raster_memory.c`), yield cycle, the live result, the published progress and the output raster.
- Two sets of 96 consecutive jobs were recorded in the Mizar fight, after the first claw slam and after the first eye beam (about 1.9 GB, private).
- `tests/boot/rsp_replay_harness.cpp` replays them through `jfg_measure_rsp_with_bus` exactly as the live worker does, including the per-launch history shared by yield resubmissions and the launch's RDRAM kept alive with it. It hashes the success flag, the complete measurement and the output raster, keeps every progress callback, repeats each job to prove determinism, and times it.
- The unmodified library is saved as the baseline. A candidate passes only if every job's result and raster hash are identical and its published progress is identical (or, for a yield replay that starts from a different checkpoint, an exact suffix of the baseline sequence). The only field excluded is `reused_cycles`, which records which checkpoint a yield replay began from.
- **Harness fidelity:** every job replays deterministically, and every first-attempt job (77/83 and 78/82 non-cancelled) matches its live outputs bit for bit. The others are yield replays whose live history predates the recording.
- **Diagnosed on the way:** a harness crash came from the harness itself freeing a launch's RDRAM while its checkpoints still pointed into it (fixed). The non-debug harness link also crashed once; the debug-linked harness, like the game's own `/DEBUG` link, is used throughout.

**Findings.**

| Measurement | Result |
|---|---|
| Model throughput, harness | Graphics jobs 85–91 M RSP cycles/s; other jobs 93–105 M. The real RSP runs at 62.5 MHz. |
| Model throughput, live (recorded host time) | 69–77 M cycles/s, still above real time |
| Path counters (`JFG_RSP_PATH_COUNTERS`, analysis builds only), slam set | 60% of RSP cycles run in native kernels (25.5 M instructions); 40% run on the per-cycle path (11.6 M instructions, about 3.5× the cost per instruction). 12.5 M of 18 M loop steps start at PCs that are not 16-byte aligned. |
| Speculation and yields | Each frame the worker runs the graphics task to completion (about 2.1 M cycles), then the game yields it for audio at about 1.03 M or 1.9 M cycles. 43–48% of RSP-thread time is spent in jobs that are later cancelled. The yield replay from the last checkpoint costs 2–7 ms per frame, and **the CPU waits for it**. |
| Why the replay was long | The 8 MB checkpoint budget charged every checkpoint for the whole raster surface (about 1.4 MB) and a full copy of every written RDRAM page, although both are shared. Only a handful of checkpoints fit, so the spacing grew to 0.4–0.5 M cycles. |

**Candidates.** Each passed parity unless noted.

| Candidate | Parity | Effect |
|---|---|---|
| 1: native blocks at 8-byte-aligned PCs | 192/192 identical | No reliable gain (measured on a busy machine) |
| 2: blocks at any PC, a kernel for every word | 192/192 identical | Native instructions +12%, but attempts ×2.6. Graphics +0.5%, audio −5 to −8%. Not kept. |
| 3: blocks also at branch targets | 192/192 identical | Most target entries refused (fetch latch not ready after the refill). No gain; not kept. |
| 4: raster charged by page versions, 16K spacing | Failed on yield jobs under a whole-sequence rule | Only progress-callback counts and `reused_cycles` differed, which led to the suffix rule above |
| 5: same, under the suffix rule | 192/192 identical; RSP clock tests pass | Yield replay 5.6 → 2.7 ms (slam) and 4.6 → 1.6 ms (eye) per job |
| **6: plus copy-on-write RDRAM pages** | 192/192 identical; RSP clock tests pass | **Yield replay 7.3 → 3.2 ms (slam) and 4.7 → 1.7 ms (eye) per frame.** Speculative RSP work is about 10% higher, off the CPU's critical path. |

Candidate 6 is in `src/boot/rcp/original_rsp.c` and `raster_memory.c`. Candidates 1–3 were reverted.

**Live comparison (step 048).** Runtime `fix10` (old checkpoints) against `fix11` (candidate 6), alternating, untraced, muted, 70 s holds. The machine was carrying about 50% background CPU throughout (other applications, no builders), so absolute speeds are low.

| Runtime | Mean speed | Worst 10 s | p99 present |
|---|---|---|---|
| `fix10` | 0.751, 0.780, 0.780 (mean 0.770) | 0.656, 0.659, 0.673 (mean 0.663) | 102.7–103.4 ms |
| `fix11` | 0.782, 0.788, 0.777 (mean 0.782) | 0.709, 0.698, 0.674 (mean 0.694) | 97.8–104.1 ms |

Result: +1.6% mean and +4.7% in the worst windows, with emulated results unchanged.

**Repeat long audio capture (step 050, runtime `fix11`, 11.7 minutes, muted).** This run is not representative. Background load averaged 52% of the CPU (peak 75%) throughout; a sample during the run attributed about 3.4 of 8 cores to an unrelated application, `longshot`. Guest speed was 0.689×, worst 10 s 0.616×, and audio was stretched in 699 of 701 seconds. Like the earlier capture, it confirms that stretching follows guest speed. A clean comparison needs a quiet machine.

**Thread priority (tried, reverted).** Nothing in the runtime sets a thread priority, so the guest CPU thread and the RSP/RDP worker were raised to `THREAD_PRIORITY_ABOVE_NORMAL` in runtime `fix12`. Step 052 compared it with `fix11`, alternating, at about 24% background load:

| Runtime | Mean speed | Worst 10 s |
|---|---|---|
| `fix11` | 0.962, 0.956, 0.961 | 0.917, 0.916, 0.927 |
| `fix12` | 0.945, 0.965, 0.963 | 0.900, 0.932, 0.906 |

No difference. The heavy-load case that motivated it could not be reproduced once the other application stopped, and on low-core machines (Steam Deck) above-normal emulation threads could starve RT64's render threads. Reverted rather than kept unproven.

**Profile after the checkpoint fix (step 062, runtime `fix14`, sampler attached, 24% background).** Guest thread: RSP frontier wait **13.5%** (was 17.4%); renderer submission at task launch 20.5%, of which interpolation preparation is 6.5% and RT64 `fullSync` 5.6%. The renderer submission is now the largest share.

**Asynchronous submission, second attempt (steps 063–064, runtime `fix15`).** The asynchronous design was re-applied with a traced-only record of which renderer call waited for it. The record never wrote, because the shell's destructor does not run at game exit. Alternating against `fix14`:

| Runtime | Mean speed | Worst 10 s | Presents over 50 ms |
|---|---|---|---|
| `fix15` | 0.962, 0.967 | 0.931, 0.936 | 968, 959 |
| `fix14` | 0.961, 0.962 | 0.924, 0.931 | 1,037, 1,004 |

Within noise, apart from slightly fewer slow presents. The renderer submission is not on the critical path of the dips. Reverted again; two consistent results settle it.

**Long audio capture on the review build (step 065, runtime `fix14`, 11.6 minutes, about 24% background, muted).** Guest speed 0.935× (worst 10 s 0.867×). 61% of seconds were below 0.95×, and the stretch was engaged in 690 of 699 seconds (median about 15,100 stretched of 22,000 delivered frames per second); no missing frames. The earlier capture, on a quieter machine, measured 0.954×, 44% and 674 of 696 seconds. **The audio slowdown is therefore not fixed.** Playback stretches almost continuously because the device-clock guest stays a few percent below real time, and the checkpoint fix does not change that long-run picture. The cause is the speed shortfall, not the audio path.

**CPU-side parity method (job `code-audit-20261124-remaining`, steps 002–007).** The RSP replay harness cannot check changes to how the CPU and the RSP worker interleave, so a second method compares whole sessions:

1. One Play session from boot into gameplay records the game-visible controller stream (`JFG_PHASE9_INPUT_RECORD`). It uses the retained seed save, key presses for menus, and no mods or warps.
2. Each runtime replays that stream by poll (`JFG_PHASE8_INPUT_REPLAY`, `JFG_PHASE9_REPLAY_BY_POLL=1`) and writes a guest-state hash every retrace (`JFG_PHASE9_RETRACE_HASH`). The hash covers the front mode, RNG seed, player, globals, camera and every actor.
3. Two runtimes are equivalent on the session when their hash sequences agree over the common prefix.

The number of retraces reached in a fixed 130 s wall time doubles as a deterministic throughput measure.

**Bounded RSP speculation (tried).** Heavy frames ran a full speculative graphics task, re-ran it to the audio yield, then ran the remainder again: about 48 ms of RSP work for 33 ms emulated. Runtime `fix16` bounded speculation to 4 checkpoint intervals ahead of the CPU, and `fix17` to 16. Both are hash-identical to `fix14` over every common retrace (up to 7,054). Neither is faster in replay throughput (retraces in 130 s):

| Runtime | Replays |
|---|---|
| `fix14` (unbounded) | 7,675, 7,674, 7,665, 7,054 |
| `fix16` (4 intervals) | 6,886, 7,182 |
| `fix17` (16 intervals) | 6,949, 7,414 |

Bounding speculation removes the parallel overlap: the worker idles and the CPU later waits for a serial catch-up.

The live Mizar comparison (step 011) agreed. It alternated runs, untraced and muted, with 70 s holds at about 33% background load:

| Runtime | Mean speed | Worst 10 s |
|---|---|---|
| `fix14` | 0.847, 0.966, 0.899 | 0.361, 0.926, 0.837 |
| `fix17` | 0.886, 0.829, 0.878 | 0.804, 0.412, 0.781 |

No gain. Reverted to the `fix14` bound (two intervals, bus-owned jobs only).

Two lessons follow. Discarded speculative work is not idle time: the worker runs it in parallel with the CPU. Removing it only pays when the CPU is waiting on it, and the profile shows that it is not.

**Guarded MMIO is the largest remaining CPU-side cost (step 014b, runtime `fix19`, 2026-11-25).** The recorded parity session was replayed by poll for 130 s with the existing fault profile (`JFG_DIAGNOSTIC_MMIO_PROFILE=1`, gameplay trace). It reached 7,016 retraces, about 0.90× real time. Handler time is measured from guard-handler entry through single-step completion and guard re-arm. It excludes the first exception delivery and includes preemption.

| Page | Reads | Writes | Accesses per retrace | Handler time | Per access |
|---|---|---|---|---|---|
| MI | 40,421 | 144,081 | 26.3 | 8.3 s | 45 µs |
| VI | 7,018 | 98,239 | 15.0 | 4.8 s | 46 µs |
| PI | 17,384 | 57,624 | 10.7 | 3.2 s | 42 µs |
| AI | 10,514 | 10,519 | 3.0 | 1.0 s | 46 µs |
| SI | 2,886 | 8,652 | 1.6 | 0.5 s | 47 µs |
| Total | | | about 57 | 17.8 s of 130 s | |

The guest thread spent 22.0 s in the kernel against 64.1 s in user mode, 25.6% of its CPU time.

Each guarded access takes two exceptions (guard page, then single step) and a `VirtualProtect` re-arm. Changing a page's protection in a multi-threaded process likely costs a cross-processor TLB flush, which fits the 45 µs per access. Static search of the corpus shows where the accesses come from: constant-base MMIO sites sit in a few OS routines. They include the per-frame VI context swap (`fn_000_1663`, 27 VI sites), PI DMA and status routines (`fn_000_1626`/`1627`/`1670`/`1671` and others), an MI interrupt-mask routine (`fn_000_1594`), AI buffer routines and SI. The three "hot" recompiled functions in the `fix14` profile (`__osDispatchThread`, `fn_000_1663`, `fn_000_1626`) are each MMIO-accessing functions. Their leaf samples are very likely the faulting instruction waiting while Windows handles the trap.

The existing direct routes cover only the MI-mask accesses in exception entry, scheduler park and dispatch, plus the qualified SP accesses. This measurement is the strongest lead for the remaining below-real-time play and the audio stretch: about 14% of wall time is trap handling, before kernel exception delivery is counted.

**Candidate: in-place MMIO traps (runtime `fix21`, job `code-audit-20261124-continue`, owner "approved - continue 8 hours").** The trap mechanism changes; the device behaviour does not.

- **Register storage.** The device registers live in a host-side shadow (`MmioTrace::registers`) instead of in the guarded pages. The pages stay `PAGE_NOACCESS` for the whole session, so no protection change is ever made.
- **In-place completion.** On an access violation inside an MMIO page, the handler decodes the faulting instruction with `include/jfg/boot/x64_memory_move.hpp`. That decoder covers only plain `mov`, `movzx`, `movsx` and `movsxd` loads and stores, register or immediate. The handler then completes the access on the thread context and advances RIP.
- **Same device logic.** The per-device logic is moved verbatim into `mmio_prepare_access` (before the access) and `mmio_complete_pending` (after it). Both trap paths call it, with `pending_*` pointing at the register storage the instruction used.
- **Other instructions.** Any other instruction is single-stepped against the page exactly as before. The first 16 such instructions are logged to stderr as `jfg-mmio-stepped` lines with their bytes.
- **A/B switch.** `JFG_DIAGNOSTIC_MMIO_STEP=1` restores the guard-page mechanism, so the same binary can be compared.

Unit test `jfg.x64_memory_move` covers the accepted encodings, the high-byte and REX cases, immediates and the rejected forms. Qualification: hash-identical CPU-side parity replays (in place, stepped and `fix20`), the per-access cost under the MMIO profile, then the live speed and long-audio checks.

An alternative was rejected for now: routing statically identified constant-base sites through regenerated code, an extension of the direct MI-mask and SP routes. It needs per-instruction bindings in three regions and regenerated archives, while in-place completion covers every page without touching generated code.

**`fix21` qualification, exactness and cost (steps 006–007).** `fix21` (SHA-256 `f932812c…`) is `fix20` plus the in-place traps. The renderer tests and the decoder test pass; the decoder test was compiled standalone with `/W4 /WX`, because the shared build has `JFG_BUILD_TESTS=OFF`. Five 130 s poll-driven replays of the recorded session were run with per-retrace hashes: in place twice, `JFG_DIAGNOSTIC_MMIO_STEP=1` twice, and `fix20` once. **All ten pairs are hash-identical over every common retrace (up to 7,672).** No instruction needed the single-step path in any run; every MMIO access was decoded and completed in place.

With the MMIO fault profile (in place, 130 s, 7,532 retraces), compared with the `fix19` guard-trap profile:

| Page | Accesses per retrace | Per access, guard (`fix19`) | Per access, in place (`fix21`) |
|---|---|---|---|
| MI | 25.8 | 45 µs | 0.49 µs |
| VI | 15.0 | 46 µs | 3.3 µs |
| PI | 10.0 | 42 µs | 0.56 µs |
| AI | 3.0 | 46 µs | 0.49 µs |
| SI | 1.7 | 47 µs | 0.67 µs |
| Total handler time | | 17.8 s | 0.53 s |

Guest thread CPU: kernel time 22.0 s → 13.5 s (share 25.6% → 16.2%); CPU per retrace 12.3 ms → 11.1 ms.

The handler time excludes exception delivery. Each access still raises one access violation, half as many exceptions as before. Under the candidate capture monitor, each exception is a debug-event round trip; that is the remaining kernel time. Step 008 measures the monitor's share.

**Capture monitor cost (step 008).** The working-tree support capture runs the game as a debugged child whenever a support log is configured. The launcher always configures one. Eight alternating 130 s replays of the recorded session, with percentages against the real-time limit of about 7,740:

| Trap mechanism | Capture monitor | Retraces in 130 s (two replays) | Mean |
|---|---|---|---|
| guard page (`fix20`) | attached | 7,225, 7,267 | 7,246 (−6.4%) |
| in place (`fix21`) | attached | 7,547, 7,685 | 7,616 (−1.6%) |
| guard page (`fix20`) | none | 7,739, 7,727 | 7,733 |
| in place (`fix21`) | none | 7,740, 7,701 | 7,720 |

All eight are hash-identical over the common 7,225 retraces. On this light scene the monitor alone takes guard-trap play below real time. In-place traps recover about three quarters of the loss, because each access raises one exception instead of two and no protection change. Without the monitor both mechanisms run at the real-time limit. The remaining monitor cost is one debug-event round trip per MMIO access. Removing it means raising no exception for routine MMIO (routing those accesses in code), or a crash monitor that is not a debugger.

**Live first Mizar fight (step 009).** `fix21` was run alternately in place and with `JFG_DIAGNOSTIC_MMIO_STEP=1` (the same binary using guard traps): Enhanced, muted, untraced, 70 s holds, with the launcher-like support log (capture monitor attached) and 18–27% background load:

| Mode | Mean speed | Worst 10 s | p99 present |
|---|---|---|---|
| In place | 0.998, 1.000, 1.000 (mean 0.999) | 0.969, 0.999, 1.000 | 68.7–70.1 ms |
| Guard traps | 0.972, 0.991, 0.987 (mean 0.983) | 0.925, 0.980, 0.955 | 71.4–72.5 ms |

Further `fix21` in-place runs:

- Enhanced, traced: 1.000× (worst 0.999), no omitted receivers, no suppression event, 0 unkeyed rigid draws.
- Original: 1.000×.

No instruction took the single-step path in any session. This is the first develop measurement of the first Mizar fight at real time with the capture monitor attached. The long audio capture follows (step 010).

**Long audio capture on `fix21` (step 010).** The first Mizar fight was held for 11.6 minutes: Enhanced, muted, launcher-like support log (monitor attached), about 19% background load. It is directly comparable with the `fix14` capture (fixall step 065):

| Measure | `fix14` | `fix21` |
|---|---|---|
| Guest speed | 0.935× | 1.000× |
| Worst 10 s | 0.867× | 0.998× |
| Seconds below 0.95× | 60.5% | 0% (slowest second 0.956×) |
| Seconds with audio stretch | 690 of 699 | 132 of 696 |
| Stretched frames | 10,020,556 | 201,740 (−98%) |
| Missing frames | 0 | 0 |

The remaining stretch is a small catch-up in a minority of seconds: a median of 616 stretched frames out of about 22,000 delivered in each affected second. On this machine the audio slowdown in the first Mizar fight is essentially gone. Not yet measured: lower-end hardware (Steam Deck), heavier background load, and other scenes.

**Regional `fix21` (steps 012–013).** PAL and Japanese default-profile builds (the `build_from_rom.py` profile) of the same tree: PAL `9d947f8e…` → `2329ffca…`, Japanese `752391f6…` → `d52c39a9…`. Their corpora were regenerated under the current catalog; compiled inputs are byte-identical, but the new corpus path forced a full recompile. First Mizar fight, 60 s holds, muted. Speeds are given against each region's real time (PAL 50 Hz). The earlier default-profile builds from the same afternoon are in brackets:

| Run | Speed vs real time | Enhanced checks |
|---|---|---|
| PAL Enhanced | 0.986 (0.737) | 0 omitted receivers, 0 unkeyed, eye shots 98.6 vs 102.1 |
| PAL Original | 0.994 (0.792) | eye shots 93.0 vs 100.7 (game's own dimming kept) |
| Japanese Enhanced | 0.984 (0.705) | 0 omitted receivers, 0 unkeyed, eye shots 97.8 vs 100.5 |
| Japanese Original | 0.997 (0.749) | eye shots 91.1 vs 100.4 |

The default profile has no direct MI-mask or SP routes, so every one of its MMIO accesses used guard traps, and in-place completion helps it most.

Replay retrace counts no longer separate the variants. Paced to real time, 130 s allows about 7,790, and these light replay scenes already run near that limit. Another agent's game session was running on the same machine during the later replays (counts 5,037–5,311), so wall-clock comparisons from this window carry that contention. Hash parity is unaffected.

**Candidate: exception-free device-register access (`fix23`, job `code-audit-20261124-release-prep`, owner-selected).** In-place traps still raise one exception per access. Under the candidate capture debugger, each one is a cross-process round trip. `fix23` removes the exception for the routines that make almost all device accesses:

- **Variants.** `scripts/build/prepare_direct_io_access.py` selects every generated main-section routine that loads a constant device-register base: 26 routines in each of USA, PAL and Japanese. It found them through the corpus descriptor's `main` section and checked each entry address against its first instruction. It compiles copies whose only change is the name.
- **Proxy accesses.** `src/boot/direct_io_access.cpp` redefines the five `MEM_*` macros for those copies as a proxy with the same host address, width and type. A read or write that lands on a device register calls `jfg_io_access`, which runs `mmio_prepare_access`, the register operation and `mmio_complete_pending` on the shadow registers: the same device logic and journal as a trapped access, without the exception. Every other access is the original memory access. 64-bit context saves (`SD`/`LD`) stay plain and would still trap if they ever reached a device page.
- **Dispatch.** The copies are dispatched by entry address after the existing MI-mask and SP routes, which keep priority where they are compiled in.
- **A/B switch.** `JFG_DIAGNOSTIC_MMIO_DIRECT=0` disables the route.

Tests: `tests/build/test_direct_io_access.py` covers the generator. Qualification: hash parity with the route on and off and against `fix22`, the remaining traps under the MMIO profile, and live speed with the monitor attached. Results follow below.

**`fix23` results (2026-11-26 UTC).** `fix23` (SHA-256 `bbd0716c…`) first linked in release-prep step 007. The first build, 002, had failed with LNK1181 because the concurrent cutscene-pool library had not been built. Release-prep's qualification, 008, measured nothing: every game window, including the previous `fix22` runtime, was closed from outside within about 2 s of opening (status `window-closed`, exit 0). That happened during the owner's interruption. Job `code-audit-20261124-release-finish` repeated the qualification (step 002):

- **Guest state.** Four 130 s poll-driven replays: `fix23` twice, `fix23` with `JFG_DIAGNOSTIC_MMIO_DIRECT=0`, and `fix22`. They ran 7,593–7,717 retraces and are hash-identical over every common prefix.
- **Remaining traps** (MMIO profile, 7,538 retraces, compared with `fix21`):

  | Page | `fix21` per retrace | `fix23` per retrace |
  |---|---|---|
  | VI | 15.0 | 1.0 |
  | PI | 10.0 | 2.3 |
  | AI | 3.0 | 0.5 |
  | SI | 1.7 | 1.25 |
  | MI | 25.8 | 25.8 |

  The routes therefore removed the VI, PI and AI exceptions. The VI accesses were the costliest, at 3.3 µs each. MI accesses do not come from the 26 converted routines and still trap, so `fix23` does not make Play exception-free. With in-place completion they cost about 0.5 µs each, about 13 µs per retrace. Under a debugger monitor, though, each is still a round trip. The non-debugger crash capture in [DIAG-FASTFAIL-20261115](support-fast-fail-capture.md) removes that cost regardless of the trap count. Locating the MI sources (likely the exception and interrupt paths outside the converted main-section routines) is open.
- **Live first Mizar fight.** `fix23` and `fix23` with the route off, alternating. These ran while a ComfyUI process outside this job used about seven cores: system CPU about 70% before the game, against about 15% in earlier runs. Pacing from this window (for example 0.949×, 18.8 presents/s) measures that contention, not the change, and is not compared with earlier windows.

**Defect found: the in-place decoder dropped moves that straddle a code page (2026-11-26 UTC, release-finish step 006b).** The first `fix24` lane build failed its USA cold-boot probe. Guest state was unchanged: the state hash `f3843536…` is identical to `fix23`. The game child, however, printed 16 `jfg-mmio-stepped page=2 offset=00c write=0 bytes=8b04` lines, so the native parent rejected its output. PAL and Japanese builds of the same source passed.

- **Diagnosis.** A read-only scan of the USA executable and its PDB found the cause. The fallback load in `jfg_mmio_mask_read32` (offset `+0xde`, `8b 04 30`, `mov eax,[rax+rsi]`) begins two bytes before a code page boundary in that build.
- **Mechanism.** The in-place handler gave the decoder only the bytes up to the end of the faulting instruction's page. It rejected the truncated move and single-stepped every such access. That costs a protection change, a single step and stderr diagnostics, instead of an in-place completion. `fn_000_1594` calls the helper on every route, and its fallback runs whenever the CPU bridge declines the MI-mask operation. Code layout alone decides whether a build is hit, so any build with in-place traps (`fix21` onward) could fail the same way.
- **Remedy (candidate).** `x64_instruction_window` (`include/jfg/boot/x64_memory_move.hpp`) gives the decoder up to 15 bytes across the boundary when `VirtualQuery` reports the next page as committed and readable. Otherwise it keeps the bytes before the boundary, and the access is single-stepped as before. The decoder test covers the window and a straddling `mov eax,[rax+rsi]`.
- **Status.** The decoder test passes with warnings as errors. All three `fix24` lanes rebuilt with the fix (step 006c), and every cold-boot probe exited 0 with no stepped access. The USA probe's state hash is unchanged (`f3843536…`). Replay parity and the trap profile are measured in step 007d. Because layout decides whether a build is affected, the decoder test is the regression check, not one build's probe.

**`fix24` route order on the release lanes (2026-11-26 UTC, release-finish steps 007e and 007f).** On the lanes, Play sets `JFG_DIAGNOSTIC_DIRECT_SP_ACCESS=1` by default outside the reference clock (`jfg_native_boot_main.cpp`). In `fix23`, therefore, the SP variant of the exception entry ran before its direct variant and completed only the SP accesses. `fix24` tries the direct variant first.

- **Traps per retrace.** Play profiles without any capture monitor, so each build's binary alone is measured:

  | Page | `fix23` lane | `fix24` lane |
  |---|---|---|
  | MI reads | 7.5 | 0 |
  | MI writes | 13.2 | 11.9 |
  | VI | 1.0 | 0 |
  | AI | 0.5 | 0 |
  | SI | 1.5 | 1.0 |
  | PI | 0.5 | 0.5 |
  | **Total** | **24.2** | **13.5** |

- **Guest state.** Deterministic probe replays are bit-identical to `fix23`, retrace by retrace. They use the instruction-model clock and the recorded stream poll by poll, and run 6,000 retraces into gameplay, twice per build. That holds with the default routes and with the SP and MI-mask routes forced on, which is the reordered path. PAL and Japanese probes are identical as well.
- **Remaining traps.** About 12 MI writes per retrace and 1.5 SI and PI accesses still trap. The only generated code that addresses MI is the three system routines, the interrupt-mask routine `fn_000_1594` (through `jfg_mmio_mask_write32`) and the support span `fn_000_1250`. The trapping sites have not been attributed, because no diagnostic records the faulting instruction. A next step would sample first-chance exception addresses with an external debug-event reader and resolve them through the PDB.
- **Cost.** With WER capture there is no debugger round trip, and an in-place trap costs about 0.5 µs, so the remainder is about 7 µs per 16.7 ms refresh.
- **Status.** Verified on the release lanes. The develop (device-clock) build of `fix24` was not made: the develop build folder compiles the shared working tree, which also holds another agent's unfinished changes. Not committed; owner review pending.

**Remaining trap sites found, candidate `fix25` (2026-11-27 UTC, owner-approved job `code-audit-20261124-mi-traps`).** Step 001 played the `fix24` USA lane with no capture monitor. Once gameplay started, an external debug-event reader attached to the game child for 30 s. It recorded each first-chance access violation's instruction and fault offset and passed every exception on, so the game's own handler completed it unchanged. Then it detached, and the game kept running. Of 25,618 trapped accesses, with none single-stepped:

| Function | Access | Count | Per retrace |
|---|---|---|---|
| `fn_000_1253_recomp` (`__osDispatchThread`) | `MI_INTR_MASK` write | 22,924 | ~12.7 |
| `fn_000_1640_recomp` | SI writes at offsets 0x0 and 0x4 | 898 each | 0.5 each |
| `fn_109_0000_recomp` (overlay) | PI read at 0x10 | 898 | 0.5 |

- **Cause.** Both main-section routines have direct-I/O variants. In original-OS mode, however, a mapped SDK routine runs its original body straight from the generated table (`guest_execution.cpp`, mapped-call path). That path never reaches the route chain of generated calls. A PDB scan found that `fn_000_1253_recomp` is entered only through its table wrapper. The exception entry reaches it through `LOOKUP_FUNC`, which dispatches it as a mapped call. This also explains why the MI-mask route never removed these writes in the develop build (MI 25.8 per retrace in release-finish step 002).
- **Remedy (candidate `fix25`).** The mapped-call path runs the routine's direct-I/O variant when one exists: the same generated body, probes and timing. The overlay PI read has no variant and stays.
- **Results (step 003).** All three lanes built with `fix25`: USA `jfg-native-boot.exe` in `lane-us/runtime-fix25`, plus PAL and Japanese. Every cold-boot probe exited 0 with no stepped access.
  - Deterministic probes are bit-identical to `fix24`, retrace by retrace. On the USA lane, four runs alternating over 6,000 retraces into gameplay end on state hash `a4674f55…`; the same holds with the SP and MI-mask routes forced on. PAL and Japanese 3,000-retrace probes match too.
  - Play without any monitor: **0.49 trapped accesses per retrace, against 13.45 for `fix24` and 24.2 for `fix23`.** No MI, SI, VI or AI access traps any more. The one remaining trap is the overlay's PI status read (0.49 per retrace), which has no direct variant.
  - Mizar fight in Enhanced and Original: arena at 32.3 s and 31.2 s, 1.00× on a quiet PC, `capture_monitor=wer`. Enhanced had 0 omitted receivers and 0 unkeyed draws. Only this job's HKCU value was added and removed.
- **Status.** Verified on the release lanes. The develop build and the commit were skipped by the owner (another agent is still changing the shared tree). Not committed; not released.

## Remaining limits and next steps

- **Not yet real time in every window.** On a moderately loaded machine (about 24% background) the candidate averages about 0.96× with 10-second dips to about 0.92×; at about 50% background it falls to about 0.78×. Measured and excluded as the dip's cause: RSP model throughput (above real time), the yield-replay wait (fixed), renderer submission overlap (no gain) and thread priority (no gain). Still unmeasured: the guest CPU's own cost in heavy moments (its probes and native spans) and host scheduling under load. Earlier measurement: 57–59% of VIs exceeded 17 ms. In a sampled run of the candidate, the guest thread still waits 13% of its time for the RSP frontier while the guest idles on an RSP/RDP result. The cycle-level RSP issue model (`rsp_issue_cycle`, `rsp_cycle_`) and raster model (`measure_depth_span`, `coverage`) are the RSP thread's cost.
- **Hardware parity.** Dropping CPU-induced RDRAM contention from the RSP/RDP timing makes modeled RSP/RDP tasks finish a little sooner than on hardware. Parity measurements that need it must set the diagnostic.
- **Lessons.** A per-window cross-thread handoff costs microseconds of wake latency per window and dominated this scene. Measure thread wait states before attributing a slowdown to emulated hardware cost. User-mode stack sampling works without elevation when ETW tools cannot read a trace.

Private evidence: `D:/JFG-private/code-audit-20261124-device-speed` (steps 001–013, `sample-report.json`, `sample-report-fix.json`, `fix-mizar.json`).
