# RENDER-MIZAR-20261115: First Mizar attack interpolation gaps

- Severity: medium; presentation quality, separate from the crash report.
- Status: v1.5.1 candidate passes component, UI and bounded USA/PAL/JP live verification; owner acceptance and release pending.
- Reported/reviewed: 2026-11-15 UTC, owner during issue #64 preparation.
- Affected build/profile: released v1.5.0 USA, first Mizar arena 386, Modern controls,
  120 FPS target. Diagnostic captures used standalone D3D12 and VSync off.
- Evidence origin: recomp and inspection of retained original-code observations.
  No original-ROM/emulator or physical-N64 comparison was performed.
- Related: [eye-laser crash](github-mizar-eye-laser-crash.md),
  [travelling-shot coverage](high-refresh-shot-effects.md),
  [high-refresh rendering](../../features/high-refresh-rendering.md).

## Symptoms and reproduction

The owner reports that Mizar's attacks look as though they remain at a lower frame
rate. Load the isolated first-fight launcher with Juno/all weapons and observe
Mizar's eye lasers, fireballs and other attacks at a high output rate. Distinguish
Mizar's skeletal/body motion, projectile motion and authored texture animation.

## Evidence and findings

Both captures use runtime SHA-256
`e6fb7b1b667dc2ef0f79b3cc677ea519a6b8da4afa9a83dfe8ffd464e975b079`,
matching #64's released binary. The inspected dispatch hook, identity tracker,
renderer adapter and interpolation history match the recorded release source
hashes. Private evidence: `issue64-mizar-lasers-20261115/attack-probe120` and
`attack-probe120-effects`, including each `analysis.json`, `probe-result.json`,
`gameplay.tsv`, `interpolation.tsv` and final capture. Trace footers report no
lost rows or incomplete writes. ROMs, saves, generated code and RAM stay private.

| Component | Established result | Limits |
|---|---|---|
| Mizar body | Uses the semantic animation history. In the second capture, 20,552 of 20,819 body diagnostic groups report zero rejected vertices. | Groups are not individual vertices or proof of every animation/frame. Some history holds remain. |
| Eye-beam tracer | Original Mizar eye-beam draw calls objDrawTracer. The host only records that helper for two objPrintCustomObject return sites, excluding the Mizar overlay call. Its changing view-space quad therefore has no registered tracer vertex history. | This is a real motion-interpolation gap, not a demonstrated cause of the Windows crash. |
| Eye glow/fireballs | Mizar's custom draws call camDoSpriteDirect, while the host sprite identity hook observes camDoSprite. No dedicated owner history is emitted for the captured eye-beam/ball objects. | Anonymous geometry matching may succeed on some frames. Duplicate shapes/texture-topology changes can defeat it; an exact per-fireball fallback percentage was not established. |
| Shock-sphere and other attacks | Encountered in the captures; their custom effect paths differ from the ordinary bullet and behavior-68 LightBeam fixes. | No blanket all-attacks or texture-animation qualification is claimed. |

The first capture records 421 MizarEyeBeam and 2,537 MizarBall changed-state rows;
these are observations, not distinct projectile counts. The second records 389
and 1,818 respectively. Its 42 addresses used by these two object types emit no
explicit tracer/beam/billboard/rigid/semantic history events. Addresses can be
reused, so the raw evidence retains identity names and timing rather than treating
an address as a permanent actor.

The renderer generates fractional phases between original scene updates. Source
scene rates in the first capture include 30, 20, 15 and 12 Hz. The second capture
records 7,004 display events over 65.54 seconds (about 106.85 per second) with a
120 target and heavy diagnostics. This is not a performance benchmark or proof
of a constant physical display rate. It does disprove a blanket claim that the
entire output is stuck at 20/30 FPS.

## Source boundaries

- [Native dispatch observation](../../../src/boot/native/guest_execution.cpp):
  camDoSprite identity hook and observe_tracer's two original-caller guards.
- [Identity tracker](../../../include/jfg/renderer/presentation_identity.hpp):
  live actor/asset/camera sprite ownership and four-vertex tracer binding.
- [Renderer adapter](../../../src/renderer/rt64_f3ddkr.cpp): owned tracer vertex
  history, billboard matching and diagnostic effect-matrix observations.
- [History policy](../../../include/jfg/renderer/interpolation_history.hpp):
  duplicate anonymous geometry cannot establish a unique previous transform.

The retained USA module-68 observations identify mizarEyeBeamDraw at 0x0440D3D8,
its objDrawTracer call at 0x0440D45C, and direct-sprite calls at 0x0440D540 and
0x0440D638. mizarFireBallDraw (0x0440CDD8) calls camDoSpriteDirect at 0x0440CF1C.
These are function/call-site observations, not copied game implementations.

## Attempts and results

1. Verified the owner launcher twice in actual Play, preserving regular profiles.
2. Ran a separate muted 120-target capture with normal combat damage for about
   100 seconds after entry. Mizar eye-beam/ball actors appeared; Juno eventually
   died normally. The process stayed alive; the reported crash was not reproduced.
3. Ran a second bounded capture with the existing small-effect matrix diagnostic.
   It confirmed active intermediate presentation and absent explicit eye/ball
   ownership. Aggregate small matrices also include skeletal/other draws, so their
   hold counts cannot be assigned exclusively to fireballs. Retained as an
   informative limit instead of publishing a misleading per-effect percentage.
4. Checked source hashes against the exact release receipt and retained private
   source call sites. No runtime or generated-code changes were made.

## Actual resolution and remaining verification

Open. The eye-beam path needs a qualified actor/lifetime/camera binding for its
custom tracer call. Direct-sprite effects need their own qualified ownership,
including multiple glows per actor where applicable. A repair must preserve
birth/death, texture-frame cadence, camera cuts, allocation reuse and regional
bindings. Removing the caller guard alone would assume the wrong owner register
and is not a safe remedy. Validate moving vertices/anchors and appearance after
any change; do not speed up simulation to disguise missing presentation history.

No crash fix, full-fight victory, owner acceptance, PAL/JP qualification or
release is claimed. The production guard stayed enabled; this bounded check
addresses the new first-Mizar report and does not reopen prior timing work.

## v1.5.1 candidate implementation (2026-11-15 UTC)

The qualified Mizar eye-tracer caller now supplies its actor from the verified
saved register. Qualified direct-sprite calls bind the emitted anchor to the
fireball actor or either of the eye glow/flare slots. The histories distinguish
actor lifetimes, control allocations, assets and camera identities; changed
scratch bytes, stale anchors and retired/replaced actors reject old history.
The original simulation and texture-animation cadence are retained.

All twelve caller/target relocations were checked against the retained original
US/PAL/JP program models. The eye draw's complete original body establishes its
USA entry at 0x0440D3D8; the earlier 0x0440D410 note referred inside that body and
has been corrected. ROM-free semantic regressions pass distinct glow/flare
slots, moving scratch anchors, control replacement, invalid assets, retirement,
staleness, actor removal and camera-key separation.

The first standalone regression command omitted the overlay-address object at
link time; the corrected command passes. A Windows re-normalization attempt
changed generated-source line endings and was correctly rejected by the native
source-hash gate. Its inputs and outputs are preserved. Re-normalization is now
using the supported Linux generation path, preserving the original CPU/RSP
compiler output and recording fresh bindings and output hashes. This is not a
claim that the ROM compiler stages were rerun. Live matched-history and moving
vertex checks are pending. No all-attacks, full-fight victory, owner acceptance
or resolution of the separate #64 crash is claimed at this stage.

### Normalization receipt recovery

The Linux normalization wrapper reached its 900-second command limit after the
Japanese normalizer wrote sources.json and runtime-manifest.canonical.sha256,
its terminal artifacts. USA and PAL receipts were already complete. The Japanese
compiler-input hashes were independently rechecked against the preserved initial
receipt, the full output set was hashed on Windows, and the regional producer
fingerprint was verified before native build admission. The ordinary native
source and embedded-identity gates remain required; no hash gate was weakened,
partial executable accepted or production guard budget bypassed. Both the timed
command and recovered receipt are retained. This recovery completes receipt
hashing and does not claim another ROM compiler run.

The documentation-progress step also stopped at a Windows default-codepage read
of the UTF-8 changelog. Its completed records were preserved; the unexecuted tail
was resumed with explicit UTF-8 and affected text encoding restored. No source or
runtime defect is attributed to this preparation failure.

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

## Develop audit candidate check (2026-11-24 UTC)

The owner asked to "verify that purple eye shots are being interpolated properly too" during the
[audit](code-audit-20261124.md) Mizar follow-up. Guarded job `code-audit-20261124-mizar-visual` ran
the USA develop audit candidates in the first Mizar arena, muted, with the infinite-health mod, the
gameplay actor trace and the interpolation trace:
- Original shadows on the device clock;
- Original shadows on the host clock;
- the no-fallback Enhanced candidate on the host clock, with `JFG_DIAGNOSTIC_ENHANCED_SHADOWS_STRICT=0`.

All three passed the same eight checks used for 1.5.1: qualified eye tracer draws; direct-sprite
slots 0x100–0x102; matched eye-tracer history; moving tracer vertices; matched eye and fireball
sprite history; fractional render phases; zero trace-overflow footers.

| Run | Eye-tracer history matched / valid | Moving tracer vertices | Fractional render share |
|---|---|---|---|
| Device clock, Original | 160 / 192 (83%) | 81% | 86% |
| Host clock, Original | 391 / 431 (91%) | 87% | 76% |
| Host clock, Enhanced | 207 / 245 (84%) | 76% | 86% |

Every unmatched history entry but two (out of 245, a 4-tick gap) is a beam's first frame. A
first frame has no earlier pose to blend from, so it is expected to be unmatched. Automated
ownership evidence still does not replace owner visual review. Private evidence:
`i1-candidate-device-original`, `i2-candidate-host-original` and `s1-suppress-host-enhanced`
(analysis.json) under the job directory.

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
