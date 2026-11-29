# GH-064: First Mizar eye-laser attack crashes v1.5.0

- Severity: high; reported progression-blocking crash.
- Status: **crash reproduced locally with Enhanced Shadows (2/2) and absent with Original shadows**. A candidate fix is in the working tree and passes the same fight. With Enhanced on, it never draws original shadows: receivers it cannot shade get no shadow. The reporter's own setting, owner review and release are pending. See [Reproduction and candidate fix](#reproduction-and-candidate-fix-2026-11-24-utc) and [Enhanced never falls back](#enhanced-never-falls-back-2026-11-24-utc).
- Reported: 2026-11-13 UTC; support session: November 12; reviewed November 15.
- Affected profile: v1.5.0, USA jfg-us-r0, Windows 10, RTX 3050 8GB, controller.
- Report: https://github.com/TK22-26/JetForceGemini-Recomp/issues/64

## Symptoms and reproduction

Reporter reached the first Mizar fight inside the pyramid four times. Other attacks
worked; each attempt crashed when Mizar fired purple eye lasers. Expected: attack
continues and the fight remains playable. Arena is room 386; the normal Continue
checkpoint can instead load anteroom 395, so entry must be qualified.

## Evidence and hypotheses

Support ZIP attachment 34777932, report 45adb33477854f43a89e889294d94e6e:
launcher/native logs record native_exit=0xc0000409. Renderer was D3D12, last
present result 0x00000000. Crash/hang stack files are empty. The exit code alone
does not establish a stack-buffer overwrite, GPU fault or exact cause.
Build source 1e2ba830b871aa3d9a80064a7fe59c579641b461; runtime SHA-256
e6fb7b1b667dc2ef0f79b3cc677ea519a6b8da4afa9a83dfe8ffd464e975b079.
Private evidence: issue64-mizar-lasers-20261115. No ROM/save data is published.

## Attempts and results

- Read issue and comments with gh; no comments existed.
- Retrieved support ZIP and reviewed build, native and launcher logs.
- Prepared an isolated first-fight launcher with all 15 weapons. Existing
  boss-aim fixtures are setup references only; their historical aim tests do not
  verify this crash. See [boss aiming](github-twin-mantis-aim-range.md).

## Actual resolution

Pending. No runtime change, verified fix, commit or release.

## Verification and remaining limits

Owner fight verification and the exact reported attack reproduction remain pending. Production guard remains
enabled. This new eye-laser crash investigation does not reopen prior aim, flight
or timing investigations. Automated sessions use a private muted audio.ini;
manual audio and regular profiles stay separate.

## Lessons for future ports and changes

Retain exact runtime identity and distinguish a Windows termination code from a
cause-level stack. Qualify actual boss combat after Continue instead of inferring
arena entry from a saved room number. A weapon grant is test setup, not a fix.

## Isolated owner launcher delivery (2026-11-15 UTC)

The desktop shortcut **JFG - Mizar Fight - All Weapons** restores a separate
private USA seed, advances title/slot/Play menus, selects Juno and uses the
existing room-395 exit into first-Mizar arena 386. The helper stops issuing
inputs at arena entry and restores the copied controller configuration. It
uses the exact released runtime hash reported above; no runtime fix was made.

The seed grants Juno weapon mask 0x7fff (15 weapons), fills each ammo slot to its
existing capacity and updates the native weapon count. The game checksum is
recomputed. Other characters and save slots are unchanged. The original archived
fixture and ordinary owner profiles are preserved. Normal damage applies;
infinite health, instant kill and unlimited ammunition are not enabled. The
entrance-warp option is disabled in the active session after reaching the arena.

Two actual Play entries reached the correct arena. The final complete helper
reached room 386 in 36.69 seconds with Juno and weapon mask 32767
confirmed by live telemetry. Controller restoration and private audio restoration
passed. Automated sessions used the private muted audio config; owner launches
use the dedicated manual profile's normal audio. The process remained running during a 45-second idle observation after arena entry; this does not establish that the reported purple eye-laser attack was exercised or safe.

Private evidence IDs: `preparation.json`, `recovered-manifest.json`,
`arena-entry.json`, `arena.png`, `final-validation.json`, `shortcut.json` and
`reporter-support.zip` under `issue64-mizar-lasers-20261115`. These contain private
save/scene context and are not public repository assets. The first setup check
correctly stopped at anteroom 395; the final helper includes and verifies its
existing arena exit. No first-Mizar death/victory, physical controller operation,
PAL/JP behavior or original-ROM laser comparison is claimed. GitHub remains open;
no external reply, commit, push or release was requested or made.

## Owner attack-cadence follow-up (2026-11-15 UTC)

The owner additionally reports that Mizar's attacks look lower-rate and requested
an interpolation check. This is separate from a demonstrated crash cause. A
bounded 120 FPS standalone capture of the same released binary and separate
all-weapons seed is retained under `attack-probe120`; analysis is retained in the [attack interpolation record](mizar-attack-interpolation.md).
The capture uses normal combat damage and private muted audio. No rendering or
simulation change has been made, and no older timing investigation is reopened.

The completed standalone captures encounter MizarEyeBeam actors without process
termination, so the reporter's crash remains unreproduced locally. Normal player
death ends the idle combat coverage. The interpolation check establishes a
missing custom eye-tracer binding and absent direct-sprite ownership; it does
not establish the cause of 0xc0000409. See the separate record for precise scope.

## Empty capture investigation (2026-11-15 UTC)

The owner requested diagnosis of the empty crash report itself. The
[capture-gap record](support-fast-fail-capture.md) establishes that fast-fail,
MSVC release abort and std::terminate bypass our in-process writer and reproduce
0xc0000409 with no source crash.log. The actual released exporter converts that
absence into an empty ZIP entry; it preserves a valid stack in a positive control.
An external synthetic observer captures 4-6 frames and reason 7 for those known
fixtures. That reason must not be attributed to #64: the original report did not
retain it. The cause of the Mizar failure is still unknown. Production external
capture integration is open; no runtime fix or replaced owner launcher is claimed.

## Owner-authorized v1.5.1 preparation

The owner requested fixes for crash reporting and attack interpolation, removal
of the Modern Controls Experimental label, and an x.x.1 hotfix; three hours were
approved on the existing guarded investigation. The reporting and interpolation
records now track implemented candidates and their verification. The original
eye-laser termination remains unreproduced and its cause remains open. A passing
capture fixture or renderer binding check is not a resolution of this crash.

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

## Static audit hypotheses (2026-11-24 UTC)

A read-only [code audit](code-audit-20261124.md) found code paths that end in `0xc0000409` with
an empty in-process stack. These are hypotheses only. Nothing was reproduced, and no runtime
change or reporter setting is established.

**Leading candidate: optional Enhanced Shadows.**
- `EnhancedShadowRenderer::prepare` throws when any receiver draw lacks a resolved caster.
- It runs inside the RT64 render thread, which has no handler, so the throw ends in
  `std::terminate` and then abort.
- Earlier Enhanced crashes include a missing-caster stop and one `native_exit=0xc0000409`
  capture ([shadow record](github-character-shadow-jitter.md)).
- v1.5.0 also had no tracking for Mizar's custom eye-beam drawing.
- The reporter's shadow setting was not captured.
- Next checks: ask for `shadows.ini`, and run the existing Mizar launcher with Enhanced enabled
  through the supervisor.

**Other candidates:**
- guest `break` (`do_break`);
- a jump-table `switch_error`;
- any C++ exception inside a dispatched call, which `one_shot_dispatch` converts into abort;
- an RT64 shader-compile thread exception.

**Diagnostic gap.** The trap name printed by `fail_closed` goes to stderr. The launcher's
`ConsoleLine` filter drops it and only counts it in `omitted`. Comparing that count in the
original launcher.log with a clean session would show whether a trap message was printed.

## Reproduction and candidate fix (2026-11-24 UTC)

The owner approved six hours for the audit ("approved 6 hours", "finish everything"). The work ran
through guarded job `code-audit-20261124-remediation` with the production guard enabled. Every
automated session used a private muted `audio.ini`.

**Setup.** The scenario is the retained first-Mizar fixture:
- the seed save, menu automation and room-395 exit into arena 386;
- Juno with all 15 weapons, normal damage, no input after arena entry;
- the exact released USA runtime, SHA-256 `e6fb7b1b…b079`, the reporter's runtime;
- 120 FPS custom video, D3D12.

An idle player is killed before Mizar reaches the eye lasers. The first Enhanced run therefore
showed no eye-beam actors, and its clean exit does not count as a test. The later runs enable the
existing infinite-health test mod at arena entry so the fight reaches the attack.

| Run | Runtime | Shadows | Eye-beam actor rows | Result |
|---|---|---|---|---|
| 1 | v1.5.0 | Enhanced | 22 | `native_exit=0xc0000409` 0.5 s after the first eye beam. Child output: `Enhanced shadows: unresolved caster/receiver geometry; qualification blocked` |
| 2 (repeat) | v1.5.0 | Enhanced | 17 | Same exit and message |
| Control | v1.5.0 | Original | 24,232 | Full 300 s fight, exit 0 |
| Candidate | develop candidate | Enhanced | 8,421 | Full 300 s fight, exit 0; support log shows `failure=enhanced-shadows/unresolved-fallback` |

**Demonstrated cause in v1.5.0.**
- The Enhanced Shadows collector cannot resolve the caster for receiver draws in the eye-laser scene.
- `EnhancedShadowRenderer::prepare` therefore throws on the pinned RT64 render thread.
- That thread has no handler, so the throw reaches `std::terminate` and then abort, which gives `0xc0000409` with no in-process stack.
- The reporter's `omitted=1` fits one dropped stderr line such as this message. That count alone cannot prove it, because clean sessions also report `omitted=1`.

**Still unconfirmed.** That the reporter used Enhanced Shadows. Their `shadows.ini`, or a v1.5.1+ report, would confirm it.

**First candidate (superseded).** The first candidate drew the original shadows for a whole frame whenever an Enhanced frame was unresolved. The owner rejected it on review (see [the follow-up](#enhanced-never-falls-back-2026-11-24-utc)): "if enhanced shadows is enabled its not allowed to fallback to original ever. That entire shadow pipeline should be removed for enhanced". The trap-name support lines (C2) would also have named this failure.

Private evidence ID `code-audit-20261124-owner6h` holds `mizar-v150-enhanced-health`,
`mizar-v150-enhanced-health-repeat`, `mizar-v150-original-health-2`, `mizar-candidate-enhanced` and
the step logs and results. They contain private save and scene context only.

## Enhanced never falls back (2026-11-24 UTC)

**Owner rule.** With Enhanced Shadows on, the original shadow pipeline is never drawn. That holds for any frame, any receiver and any error.

**Candidate change.** See [AUDIT-20261124 C1](code-audit-20261124.md#candidate-changes-2026-11-24). The change is in the working tree.
- **Omitted receivers.** The collector records every identified original shadow receiver it cannot shade in `EnhancedShadowFrame::suppressed`. The renderer treats those receivers as eligible and skips their original draw, so they get no shadow. The causes are:
  - an unresolved receiver actor;
  - a missing caster (reason 2);
  - an invalid caster pose;
  - a receiver in a framebuffer narrower than 320 or not 16-bit.
- **Unchanged receivers.** Resolved receivers in the same frame still get Enhanced shadows. There is no whole-frame switch any more.
- **Conflicting sprite poses.** These keep the first pose for that actor. They no longer drop the Enhanced frame.
- **Counting.** Omissions are counted. The first one writes `failure=enhanced-shadows/unresolved-suppressed` to the support log.
- **Qualification.** Runs with `JFG_RT64_INTERPOLATION_TRACE` still stop hard. The new diagnostic override `JFG_DIAGNOSTIC_ENHANCED_SHADOWS_STRICT=0|1` forces either behavior, so a traced run can record the omissions without stopping.

**Verification.** Guarded job `code-audit-20261124-mizar-visual`, steps 005–008. Muted, first-Mizar fixture, infinite-health mod.

| Check | Result |
|---|---|
| Isolated compile check (renderer, RT64 units, collector test) | Passed |
| USA native build in the shared directory, generated archives byte-identical | Exe `native-suppress`, bundle verified |
| `jfg.rt64_f3ddkr_texture` with new omission cases (unresolved caster; framebuffer narrower than 320) | Passed |
| Host clock, Enhanced, traced, strict=0, 90 s hold | Exit 0. 10,012 omitted receiver draws, all reason 2 (no caster). The owners are `MizarEyeBeamCrater` actors. |
| Develop device clock, Enhanced, untraced, 90 s hold | Exit 0 through the eye-laser attack. Support event present. |
| Screenshot check under Juno: frames with a near-black area over 600 px | Original 15/71 frames; superseded fallback 11/70; new candidate 0/52 (host) and 0/52 (device). The blotchy black original shadow under Juno is gone; her soft Enhanced shadow stays throughout. |

**Owner direction (2026-11-24).** "We dont want fallbacks we want to fix the issuer properly without needing a fallback at all." Omitting a receiver is still a fallback. It only replaces the crash and, in testing, hides information. The proper fix is to give `MizarEyeBeamCrater` a real Enhanced caster, so no receiver is unresolved. That work is open.

**Crater casters (2026-11-25, candidate, test-verified live).** The `MizarEyeBeamCrater` actors (behaviour 113) declare no model instances in their header (`+0x1F` = 0), and they are not sprite-rendered. Their `actor+0x6C` word aliases their control block (`+0x68`), so it is not zero. That is why the first attempt, which required a zero models pointer, matched nothing (step 009: still 8,048 omitted receiver draws, all reason 2).

The shadow capture now gives every header-declared model-less actor the same authored-footprint caster proxy that sprite actors use: a sphere at the actor origin with radius `control.scale × 10`. Its lifetime comes from the actor (`include/jfg/renderer/presentation_identity.hpp`).

Guarded job `code-audit-20261124-fixall`, step 014, Enhanced, traced, strict=0, 70 s hold through several eye attacks: exit 0, **zero omitted receivers**, and no `unresolved-suppressed` support event. Under Enhanced the craters now have soft Enhanced shadows instead of none, so no receiver needs omitting in this fight. The owner's visual check is pending.

Private evidence: `code-audit-20261124-mizar-visual`, including `s1-suppress-host-enhanced` (analysis.json, shots), `s2-suppress-device-enhanced`, `suppress-mizar.json`, `native-suppress` and step logs 005–008.

**Remaining work.**
- Owner visual check of the new candidate in the Mizar fight with Enhanced on.
- Choose whether the fix also goes to the prepared 1.5.1 hotfix branch.
- Reply to the reporter. No GitHub reply, commit or release has been made.
- ~~Optional: Enhanced shadows for the eye-beam craters~~ (candidate, see Crater casters).
- Regional live check (job `code-audit-20261124-remaining`, step 012): default-profile PAL and Japanese builds of the working tree, Enhanced, traced, 60 s holds through the eye attacks. Both exited 0 with zero omitted receivers, no `unresolved-suppressed` event and zero unkeyed rigid draws.
