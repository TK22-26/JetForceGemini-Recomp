# DIAG-FASTFAIL-20261115: Empty crash report after fast-fail termination

- Severity: high diagnostic limitation; loss of the stack needed to investigate crashes.
- Status: v1.5.1 candidate passes component, UI and bounded USA/PAL/JP live verification; owner acceptance and release pending.
- Origin: owner follow-up to [Mizar eye-laser crash #64](github-mizar-eye-laser-crash.md).
- Affected build: v1.5.0 Windows release and current source capture path.
- Reviewed: 2026-11-15 UTC. No commit, release or gameplay crash fix.

## Symptoms and reproduction

The #64 report has native_exit=0xc0000409 but no native_exception record or
crash stack. crash.log and hang.log are empty ZIP entries. The native runtime
registers SetUnhandledExceptionFilter; child_exception_filter calls support_crash.
That handler produces bounded text containing module identities and code offsets,
not a Windows memory dump.

Reproduce without a ROM: compile the existing support fixture with the released
support_snapshot.hpp and add modes that install the same filter before calling
__fastfail(FAST_FAIL_FATAL_APP_EXIT), abort(), or std::terminate(). Use a fresh
JFG_SUPPORT_LOG directory for each mode and MSVC release settings. Compare with
the existing access-violation fixture. No normal profiles or game processes are
needed. Private evidence ID: issue64-mizar-lasers-20261115/capture-gap.

## Actual cause of the capture gap

1. Windows fast-fail bypasses in-process exception handlers. In all three tested
   fast-fail/abort modes the process exits with 0xc0000409 without entering our
   crash writer. An access violation does enter it and writes six frames.
2. The native parent waits for child exit and records native_exit. It has no
   external exception observer, so it learns the code after losing fault context.
3. ExportSelected always creates all diagnostic ZIP entries. SanitizeFile returns
   empty text for a missing source file. A zero-byte crash.log in the ZIP therefore
   does not establish that capture ran and wrote an empty file.
4. hang.log is an explicitly requested snapshot of a live process, not an
   automatic postmortem fallback. #64 has no capture=requested marker.

The actual released managed helper was loaded from the isolated preview and its
ExportSelected method invoked on synthetic sessions. A nonexistent crash.log
became an empty ZIP entry. A valid exception/stack log survived export with its
frames intact. Thus the demonstrated blank-report path precedes ZIP sanitization.

The inspected writer, exception handler, parent, native setup, managed export,
diagnostics, frontend bridge and existing verification script all match the
reported release commit 1e2ba830b871aa3d9a80064a7fe59c579641b461 after line-ending
normalization. The hash receipt is source-identity.json. The ordinary Play path
does not install private_abort_capture: its SIGABRT hook requires explicit private
RAM-capture settings. Enabling that private hook would not cover __fastfail.

This establishes a capture defect matching #64's evidence. It does not identify
which instruction or termination primitive caused that original game failure.
In particular 0xc0000409 does not prove a stack-buffer overwrite. The reason
parameter is missing from #64 and cannot be reconstructed from the exit code.

## Tests and retained results

| Probe | Exit | In-process crash evidence | External prototype |
|---|---|---|---|
| Existing access violation | 17, the fixture filter's deliberate exit | 453 bytes, 6 frames, native_exception=0xc0000005 | Not required for the fast-fail proof |
| __fastfail with reason 7 | 0xc0000409 | Source crash.log absent | 4 frames, reason 7 |
| MSVC release abort() | 0xc0000409 | Source crash.log absent | 5 frames, reason 7 |
| std::terminate() | 0xc0000409 | Source crash.log absent | 6 frames, reason 7 |
| Handled exception under observer | 0 | No crash report | Continues to normal completion |
| Normal exit under observer | 0 | No crash report | Normal completion |

The existing integration check also passes: fault-context frames, manual PSS
freeze capture, process-identity mismatch rejection and continued target progress.
The additional fixture is private; no fault trigger was added to the game.
Evidence: fault-results.json, baseline-complete.json, external-results.json,
external-*.log, exported synthetic ZIPs and immutable step logs. The first build
step compiled both native helpers but failed on an escaped C# compiler path;
the corrected separate compiler invocation and remaining tests passed. Preserve
that failed setup record; it is not a game/capture failure.

The external proof runs the synthetic executable under DEBUG_ONLY_THIS_PROCESS,
passes ordinary first-chance exceptions through, and reads the stopped fatal
thread's context at second chance. It uses the existing module-relative frame
writer and DbgHelp, records the fast-fail parameter, then permits original fatal
termination. No full memory dump or raw memory is exported. This demonstrates a
repair direction, not a production-ready debugger or a qualified game launcher.

## Additional reporting gaps found in the same audit

- The v1.5.0 packaged USA/PAL/JP directories and their inventories omit
  jfg-support-capture.exe, although the runtime support receipt records its hash.
  scripts/release/package_beta.py::GAME_FILES omits it. CaptureFreeze expects it
  beside the runtime. This breaks manual freeze capture in that package; it does
  not cause the automatic crash-handler bypass. No freeze attempt is claimed in
  #64. Packaging and failure-status remedies remain open.
- The native frontend's FrontendSupport constructor creates a SupportSession
  without invoking SystemDetails; the older managed Launch path invokes it.
  This explains why the normal native route can export empty system.log even
  though runtime/controller/build records exist. Source finding, not a separate
  live system-inventory test. No machine/GPU fault conclusion follows from it.

## Remedy and remaining qualification

Open production work: collect fatal context outside the dying process and retain
the exception reason, report missing/failed capture explicitly, package and
verify the freeze helper, and populate native-frontend system metadata. Preserve
the existing ROM-free privacy boundary; a public report must not include ROMs,
saves, raw console text or memory dumps. A production observer needs qualification
for the native parent/child process tree, startup exceptions, shutdown, timeouts,
debugger conflicts and packaging. The synthetic prototype does not qualify those
behaviors. No current launcher/runtime binary was replaced.

## Lessons and references

Test fatal termination classes separately: a passing access-violation test does
not establish fast-fail coverage. Successful ZIP creation says nothing about
whether fault evidence was captured. Never infer a missing exception parameter
or silently call an unavailable snapshot complete.

- [Microsoft __fastfail](https://learn.microsoft.com/en-us/cpp/intrinsics/fastfail?view=msvc-170)
- [Microsoft RaiseFailFastException](https://learn.microsoft.com/en-us/windows/win32/api/errhandlingapi/nf-errhandlingapi-raisefailfastexception)
- [Support writer](../../../include/jfg/runtime/support_snapshot.hpp)
- [Export](../../../launcher/windows/Support.cs)
- [Parent](../../../src/boot/native/process_supervisor.cpp)
- [Frontend](../../../launcher/windows/FrontendBridge.cs)
- [Package inventory](../../../scripts/release/package_beta.py)

The production guard remains enabled. This work is a descendant of the existing
GH-064 investigation using its original remaining budget, not a new allowance.

## v1.5.1 candidate work (2026-11-15 UTC)

The owner authorized the reporting/interpolation/Modern Controls hotfix and
three additional hours on the same guarded investigation. Its existing roots,
usage and counters were retained. No release or external issue response is implied.

The native parent now observes its game child with DEBUG_ONLY_THIS_PROCESS when
support logging is enabled. It passes first-chance exceptions through, captures
the stopped fatal thread at second chance, records the original exception and
fast-fail reason, and then allows the original termination. A separate helper
owns DbgHelp with a three-second deadline and kill-on-close containment. Failure
retains the fault PC when available and an explicit capture failure status.
Attached debuggers and private RAM-capture sessions retain their existing paths;
an unavailable debug launch falls back to ordinary startup with a status record.

The release and launcher inventories now include and verify the capture helper.
The native frontend collects system metadata. Exported missing crash, freeze and
system evidence has an explicit status instead of an unexplained empty entry.
The privacy boundary remains module identities/code offsets, with no ROM, save,
register or memory-dump contents in the shareable report.

Windows fixtures pass fast-fail, release abort, terminate, worker-thread
fast-fail, access violation, handled exception, normal exit, watchdog exit,
missing helper and stalled helper. The existing live PSS capture and identity
rejection checks also pass. GE-Proton11-11 captures five frames and reason 7 for
fast-fail; normal and handled-exception cases exit normally without crash logs.
The rebuilt managed launcher passes 788 checks, including actual ZIP export of
external exception/stack records and explicit missing-file states; setup passes
28 checks. Packaging/program-bundle Python fixtures pass 36 tests. Full native
game lifecycle and final package qualification remain pending at this stage.

Private evidence: issue64-mizar-lasers-20261115/hotfix151, immutable step logs,
support-tests, proton-support.result.json and launcher-retest.log. Fixture-build
iterations corrected an SEH/C++ scope conflict and a required callback return;
these were test compilation issues, not game crashes. No synthetic fault trigger
was added to the production game. Hard process kills, power loss, debugger
ownership and denied capture access can still leave an unavailable stack; the
export no longer represents that state as successful capture.

This repairs the demonstrated reporting gaps. The cause of the original #64
Mizar termination is still unknown and must not be inferred from the fixture's
known fast-fail reason. Owner affected-machine testing and publication remain open.

### Normal-heap correction

The controlled replay retained the same candidate executable, external monitor,
profile and diagnostic options while setting _NO_DEBUG_HEAP=1. It restored more
than 60 displayed frames per second and retained matched Mizar effect histories,
freeze capture and normal exit. The cause was the debugger-created diagnostic
heap, not the interpolation owner lookup. The production parent now supplies a
child-only Unicode environment block selecting the normal heap; the parent's
environment remains unchanged and explicitly attached debuggers retain their
existing path. This does not change system settings or disable corruption
termination. Regression coverage verifies that the monitored child can enable
LFH, inherits its other variables, and does not alter its parent's override;
all Windows fatal/handled/normal/freeze and helper-failure cases pass again.
Fresh regional binaries and live runs are required before delivery.

The first monitored USA trace is retained at live-mizar-us/analysis.json: 285
displays in 90.809 seconds (about 3.14 FPS), with only the first fireball attack
reached. The live gate rejected this run for missing eye effects; package/source
preparation consequently did not execute. USA/PAL/JP normal exits and USA freeze
capture still passed, but were insufficient to qualify interpolation. The
normal-heap comparison and updated binaries have distinct v2 artifact names;
the initial executables and matching symbols are preserved. The first cleanup
helper hit a set/list type mismatch; every regional game had already closed
normally, so no process cleanup or owner-process termination occurred.

## v1.5.1 candidate qualification

The USA, PAL and Japanese native candidates now pass exact embedded program and
source-input identity verification. Each entered the first Mizar arena with Juno,
all fifteen weapons and ordinary damage, ran with the external crash monitor,
then closed normally with exit zero and no crash report. These are bounded
automated sessions with private muted audio and profiles; no owner acceptance,
full-fight victory or reproduction of the original #64 termination is inferred.

The USA live process also passed a freeze snapshot through the packaged helper:
the parent resolved its actual game child, captured thread frames and gameplay
continued. Windows fatal-exit fixtures, missing/stalled-helper bounds, Proton
fast-fail/normal/handled fixtures and managed ZIP sanitization tests pass.

The regional traces contain qualified eye tracer and all three direct-sprite
slots. Eye beams have matched history and moving tracer vertices; eye glows and
fireballs have matched sprite history, alongside fractional render phases.
Trace overflow/footer counters are zero. Simulation and texture animation cadence
remain unchanged; automated ownership evidence does not replace visual review.

Full Modern Controls and controller-mapping UI regressions pass after correcting
the stale pre-regional home-card fixture. No production home flow was changed.
Private evidence: issue64-mizar-lasers-20261115/hotfix151, including regional
analysis.json, native result.json, live-v2-mizar.result.json, support-tests,
proton-support-v2.result.json and launcher-tests-passed.json. The source and local
package are prepared as 1.5.1; publication and affected-user retesting remain pending.

## Final private launcher verification

The first assembled-package smoke reached the arena but failed its readiness
assertion: the test selected the separate navigation-mod profile while its driver
searched the ordinary profile's map directory. Its cleanup helper also traced
direct native descendants only and omitted the managed frontend bridge. This was
a private test-driver failure, not a package crash or an interpolation failure.
The retained attempt was closed normally after identifying the actual child
window; its native exit was zero. No unrelated process was closed.

The owner-facing shortcut now reads the authoritative current-session marker,
requires that map path to remain inside its private preview, and uses ordinary
gameplay with normal damage. The corrected smoke follows the complete native
launcher/managed-helper/game ancestry, enters Mizar with Juno and all fifteen
weapons, closes the child normally and then closes the idle frontend. It verifies
external monitoring, populated system metadata and exit zero without a crash
artifact. The release archive was not changed by this driver correction.
Evidence: packaged-fight (initial failure), packaged-fight-cleanup.json and
packaged-fight-v2/result.json under the private hotfix151 evidence directory.

## Prepared candidate source and package

The owner-authorized hotfix is prepared on local branch hotfix/v1.5.1 at commit
`2131f8e40b0ecaa7b9a1a6bd213b4de36780ad9c`. The three-region 1.5.1 archive passed inventory,
membership, native identity and checksum verification. Matching native symbols
are retained privately; no ROM, save, generated source or symbols enter the ZIP.
The actual release helper populated system metadata and exported explicit missing
capture statuses. The complete packaged launcher then entered Mizar with Juno
and all fifteen weapons using a muted private profile, observed the external
crash monitor and closed normally. A separate desktop Mizar shortcut is prepared
for owner review; existing profiles and the earlier preview remain preserved.

Private evidence: release-result.json, packaged-fight-v2/result.json and the archive
inventory under issue64-mizar-lasers-20261115/hotfix151. No remote publication,
owner visual acceptance, full-fight victory or original #64 crash resolution is
claimed. The owner explicitly instructed that deployment stop at this completed
local preparation: no push, tag, upload or publication is authorized.
The affected reporter's reproduction and a new fatal report remain the
next evidence needed to diagnose the original termination.

## Performance implication of the external capture monitor (2026-11-25 UTC, under measurement)

Found during the device-clock investigation ([PERF-DEVICE-CLOCK-20261124](device-clock-play-speed.md)). The candidate's native supervisor creates the game child with `DEBUG_ONLY_THIS_PROCESS` whenever a support log path is configured (`support_debug_enabled()`). The launcher always configures one, so normal Play would run under this debugger. Development harness sessions also log `capture_monitor=external`.

Windows reports every first-chance exception in a debugged process to the debugger before the process's own handlers run, and the debugger only answers `DBG_EXCEPTION_NOT_HANDLED`. The original-OS runtime raises first-chance exceptions as a matter of course: every guarded MMIO access takes a guard-page and a single-step exception, about 57 per retrace in the first Mizar fight. Each therefore becomes a cross-process debug-event round trip. A November 25 profile measured about 45 µs per guarded access with the monitor attached, and 25.6% of guest-thread CPU in the kernel.

Released 1.5.0 has no external monitor (`support_debugger.hpp` is untracked in the develop tree), so this would be a new cost for users if the candidate shipped as is. Guarded step 005 of job `code-audit-20261124-continue` measures replay throughput with the monitor on and off, for guard-page traps (`fix20`) and in-place MMIO traps (`fix21`, one exception per access instead of two). Result (step 008, eight alternating 130 s replays of a light scene, all hash-identical):

| Trap mechanism | Capture monitor | Retraces in 130 s (two replays) | Mean |
|---|---|---|---|
| guard page (`fix20`) | attached | 7,225, 7,267 | 7,246 (−6.4%) |
| in place (`fix21`) | attached | 7,547, 7,685 | 7,616 (−1.6%) |
| guard page (`fix20`) | none | 7,739, 7,727 | 7,733 |
| in place (`fix21`) | none | 7,740, 7,701 | 7,720 |

With guard traps, the monitor alone takes play below real time on this scene. The in-place traps (`fix21`) cut the loss to about 1.6% here, but every routine MMIO access still costs a debug-event round trip while the monitor is attached. Before this candidate ships, the owner should decide between:

- a crash monitor that is not a debugger, for example a WER runtime exception module, which can capture fast-fail terminations without seeing first-chance exceptions;
- removing routine first-chance exceptions altogether, by routing MMIO accesses in code.

Nothing in the monitor has been changed.

## Non-debugger capture through Windows Error Reporting (2026-11-26 UTC, candidate `fix24`)

The owner selected both options. The second (`fix23`, [PERF-DEVICE-CLOCK](device-clock-play-speed.md)) removes the VI, PI and AI exceptions, but MI accesses still trap about 26 times per retrace. A debugger monitor would still receive each of them. The first option makes the monitor's cost independent of the trap count.

**Feasibility** (job `code-audit-20261124-release-finish`, step 001; a standalone probe module and fixture, no game build). A probe module was put on this user's allow list (HKCU `...\Windows Error Reporting\RuntimeExceptionHelperModules`, value name the module path, DWORD 0) and registered with `WerRegisterRuntimeExceptionModule`. The fixture raised 1,000 handled first-chance exceptions, then failed:

| Failure | `SEM_NOGPFAULTERRORBOX` | Module called | Report |
|---|---|---|---|
| `__fastfail(7)`, main thread | set | no | none after 30 s |
| `__fastfail(7)`, other thread | set | no | none after 30 s |
| `__fastfail(7)`, main thread | clear | yes | 6 frames, 4 in the fixture, about 2 s after the fault |
| Access violation, unhandled | set | no | none |
| Access violation, unhandled | clear | yes | 17 frames: dispatcher frames, then the 4 fixture frames |
| Normal exit | set | no | none (expected) |

The findings:

- The per-user allow list is honoured, so no administrator rights are needed.
- WER calls no runtime exception module while the crashing process has `SEM_NOGPFAULTERRORBOX` set. That flag is inheritable, so the game child must clear it.
- `WER_FAULT_REPORTING_NO_UI` keeps WER without a dialog.
- For fast-fail, the stopped thread's live context equals the fault context WER passes. The existing helper (`jfg-support-capture.exe --crash pid tid created`) therefore unwinds it unchanged.
- WER still writes its own report and, where the system has LocalDumps configured, a dump. That is the system's normal behaviour for any crashing application.

The other-thread fast-fail was only tested with the flag set. The `fix24` integration test covers it with the flag cleared.

**Candidate `fix24` (working tree; built and qualified only through the release lanes).**

- **Parent.** On Windows, the native parent (`process_supervisor.cpp`) no longer starts the game child under `DEBUG_ONLY_THIS_PROCESS`. Where `support_debug_enabled()` would have attached the debugger, `support_wer_prepare()` (`include/jfg/runtime/support_wer.hpp`) lists `jfg-wer-capture.dll`, next to the executable, for this user. It removes entries of moved or deleted installations of the same module, then sets `JFG_SUPPORT_WER=1` for the child. If that fails, `capture_monitor=wer-unavailable` is logged and no external monitor runs.
- **Wine and Proton** have no WER and keep the debugger monitor unchanged.
- **Child.** Next to its unhandled-exception filter, the child (`native_boot.cpp`) calls `support_wer_register()`. It clears `SEM_NOGPFAULTERRORBOX`, sets `WER_FAULT_REPORTING_NO_UI`, registers the module with a block holding the crash-log path, and logs `capture_monitor=wer`.
- **Module.** `src/app/support_wer_capture.cpp` builds `jfg-wer-capture.dll`. In WerFault.exe it reads that block from the stopped process and writes the debugger monitor's format through the shared `support_capture_external()` (now in `support_debugger.hpp`): `capture_source=wer`, the exception code, the fast-fail subcode, the fault PC as frame zero, then the helper's unwind. It never claims the crash. Ordinary faults still go to the in-process filter, which records them and exits before WER runs. A report already written by the same process is kept.
- **Packaging and export.** The module joins the runtime files: the release `GAME_FILES` list, the program-bundle schema (which also now lists the already-shipped `jfg-support-capture.exe`) and the portable-package list. Its digest is recorded as `build_wer_sha256` and checked at packaging. The support export admits `capture_source=wer`, `capture_monitor=wer` and `wer-unavailable`.
- **Tests.**
  - The capture integration test gains WER modes (main-thread fast-fail, other-thread fast-fail, abort) with the module, helper and fixture in one folder. It removes the allow-list value it added.
  - The release tests reject a missing or mismatched module.
  - A launcher test checks a WER report survives export.

Compatibility: the game now writes one HKCU value per installation path (the same mechanism Chromium's per-user installs use). The released 1.5.0 has neither monitor.

**`fix24` build results (2026-11-26 UTC, job `code-audit-20261124-release-finish`).**

- **Standalone checks.** The module and the capture fixture compile with no warning in the capture headers.
- **Release lanes.** All three lanes built:

  | Lane | `jfg-native-boot.exe` | `jfg-wer-capture.dll` |
  |---|---|---|
  | USA | `b90aa720…` | `804d5090…` |
  | PAL | `a3f0999e…` | `fa4fa2b7…` |
  | Japanese | `25f5731b…` | `1543ae3e…` |

  Every cold-boot probe exited 0. The first build of this source exposed an in-place MMIO decoder defect; see [PERF-DEVICE-CLOCK](device-clock-play-speed.md).
- **Capture integration test** (module and helper from the USA lane). It passed in both the WER modes (fast-fail on the main thread, fast-fail on another thread, abort) and the existing debugger modes.
- **ROM-free Windows Release build** (CI's preset, warnings as errors). 130 of 130 tests passed (step 009b).
- **Release unit tests** pass in a git-indexed copy. They need a git checkout and cannot run in the lane snapshot.
- **Launcher CI job** (`build_launcher.ps1 -Test`, in a git copy of the same source). Passed, including the export test for a WER report.
- **USA lane against the debugger-monitored `fix23` lane** (steps 007e and 007f).
  - The first Mizar fight reached the arena in Enhanced and Original (31.9 s each, 1.00×). Enhanced had 0 omitted receivers and 0 unkeyed draws.
  - Both fights reported `capture_monitor=wer`; `fix23` reported `external`.
  - The step added only its own HKCU value, then removed it.
  - Deterministic probe replays (6,000 retraces into gameplay, run twice each) are bit-identical to `fix23`. Play replays on the lanes cannot be compared, because lane Play paces by host time.
- **Staged** as the additional runtime `runtime-release-lane-fix24` in the owner's Mizar review folder, with its own README. The folder's `runtime` stays `fix22`, the device-clock develop build, so that review is unchanged.
- **Not built:** a develop (device-clock) build of `fix24`. The develop build folder compiles the shared working tree, which also holds another agent's unfinished changes.
- **Status.** Verified on the release lanes; owner review pending. Not committed and not released.
