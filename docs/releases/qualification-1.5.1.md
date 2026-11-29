# v1.5.1 hotfix qualification

## Published Windows package

[v1.5.1 for Windows x64](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.1) became the latest stable release on 2026-11-29 UTC. The annotated tag points to [the merge of PR #66](https://github.com/TK22-26/JetForceGemini-Recomp/commit/ae2a0ba92c738ef24e80800ff308a0e43504bfdf). The release workflow verified all three public assets. The SHA-256 for the 151,577,086-byte ZIP is `4db41314df087b204d9ba267458ee946e154e517371d6c266806475831078588`. The launcher uses the release commit. The USA, PAL and Japanese runtimes use qualified revision `0389d7f6`.

## November 28 release candidate

The release branch targets v1.5.1 for Windows x64 with the USA, PAL and Japanese runtimes. The November 15 archive predates these changes. The final asset inventory records the launcher commit and each runtime identity. The checks below identify which scenes were exercised. A full campaign run on this patch is outstanding.

- [Original N64 bugs](../original-game/bugs.md) documents the new default-on preference and the individual regional and hardware observations.
- [S.S. Anubis platform room](../development/issues/ss-anubis-moving-platform-slowdown.md) records the repeated slowdown, Modern camera cause and measured replay at about 119 presented frames per second.
- [First-save Brig freeze](../development/issues/first-save-freeze-native-bugs-preview.md) records the USA On/Off replay and original scheduler checks for all three revisions.
- The [Juno selection flash](../development/issues/juno-first-save-selection-flash.md) and [Brig exit flicker](../development/issues/brig-exit-door-flicker.md) share a raw-vertex colour-history fix. The USA D3D12 first-save replays covered character confirmation and the door approach.
- The [widescreen pause frame](../development/issues/widescreen-pause-border.md) fix covers the shared outer metal artwork. PAL Goldwood Map had 64 pixels of exposed grid in the sampled rails with the setting Off and zero with it On. The regional draw lists cover the other pages. Automated tests verify the original 4:3 projection.
- The [Mizar investigation](../development/issues/github-mizar-eye-laser-crash.md) identifies the Enhanced Shadows failure and records regional fight checks. The [support investigation](../development/issues/support-fast-fail-capture.md) tracks the subsequent Windows Error Reporting integration.

The USA, PAL and Japanese Windows x64 runtimes built at revision `0389d7f6` passed embedded identity checks and 200 native retraces each. The local three-region ZIP, inventory and SHA-256 file passed package verification. The inventory identifies both the launcher revision and each regional runtime revision. [Release checks](../development/issues/release-151-checks.md)

## November 15 candidate history

Status: locally qualified source candidate, 2026-11-15 UTC. Owner review and
publication remain pending. No remote tag, upload or release is established here.

The hotfix repairs fatal crash reporting, missing capture-helper packaging,
missing native-frontend system metadata and empty report statuses; adds Mizar eye
tracer/direct-sprite interpolation ownership; and removes the Modern Controls
Experimental badge and note. CMake and informational version: 1.5.1; assembly:
1.5.1.0. Existing control and save profiles remain compatible.

## Verification

- Windows fatal-exit fixtures cover fast-fail (including a worker thread), abort,
  terminate and access violation; normal and handled exceptions remain clean.
  Missing and stalled helpers preserve the fault PC with explicit bounded failure.
  Manual freeze snapshots preserve process identity and continued progress.
- Proton fixture checks pass fast-fail capture with reason 7 and five stack frames,
  plus clean normal and handled exits. This is not full Proton gameplay coverage.
- Thirty-six packaging/bundle tests, semantic lifetime regressions, 788 managed
  launcher checks, setup/storage checks and both full controls UI suites pass.
  The UI fixture's obsolete pre-regional home-card assertion was corrected to
  the existing three-region library contract; production home behavior is unchanged.
- All twelve Mizar caller/target bindings pass original-program qualification.
  USA/PAL/JP native candidates pass embedded identity verification and bounded
  first-Mizar sessions with all fifteen weapons, ordinary damage, external crash
  monitoring and normal close. USA live freeze capture resolves the game child.
- All regional traces show matched eye-beam history, moving tracer vertices,
  matched eye/fireball sprite history and fractional render phases, with zero
  overflow/footer counters. This establishes the missing ownership paths, not a
  claim that texture animation or original simulation now runs at display rate.

The original CPU/RSP compiler output was reused with freshly qualified Linux
normalization. A preliminary Windows normalization was rejected by source-hash
validation because of line-ending conversion; its evidence is preserved. No fresh
ROM compilation is claimed. Private build receipts pin the actual pre-link native
source closure, generated outputs, dependencies and post-link executable. Package
assembly must compare this closure against the clean source checkout, retain
matching symbols privately and validate the complete three-region inventory.

Private receipts are under issue64-mizar-lasers-20261115/hotfix151. Final local
package verification is recorded by release-result.json and the archive inventory;
this source record does not claim publication. The owner-approved three-hour
investigation retains its production guard, prior execution charges and counters.

## Remaining limits

The original #64 termination remains unreproduced and its cause is unknown.
No full-fight victory, broad campaign, affected-machine crash resolution or owner
visual acceptance is claimed. Automated games used muted test-only audio and
isolated saves; original profiles and the earlier preview remain preserved.
See [reporting](../development/issues/support-fast-fail-capture.md),
[Mizar presentation](../development/issues/mizar-attack-interpolation.md) and
[original report](../development/issues/github-mizar-eye-laser-crash.md).

## Final monitored-runtime performance check

The initial external-monitor candidate exposed Windows' diagnostic heap policy:
the USA trace averaged 3.14 FPS. A same-binary normal-heap comparison restored
116.97 FPS while retaining fatal monitoring, effect histories and freeze capture.
The production fix supplies a child-only Unicode environment selecting the normal
heap. It preserves the parent's environment and explicitly attached debuggers.
Windows LFH/environment regressions and refreshed Proton fatal/normal/handled
checks pass. The rebuilt USA, PAL and Japanese binaries then passed their live
effect and lifecycle checks at approximately 116.2, 117.0, 110.5 FPS respectively
with a 120 FPS target and diagnostics. This is bounded scene evidence, not a
hardware-wide performance guarantee. Slow candidates and matching symbols remain
preserved; only the corrected v2 binaries are admitted to the local package.

The validation worker uses a retained official CPython 3.11 distribution and the
unchanged hash-locked dependency set. The initial Python 3.13 dependency attempt
was correctly rejected because the lock admits CPython 3.11 binary wheels.
No dependency pin/hash was relaxed. The owner explicitly requested no deployment;
local completion does not authorize a push, tag, upload or publication.

## November 28 release checks

The draft PR's initial Linux build found lambda parameters shadowing earlier VI-clock test values. The Windows Debug crash fixture also took the CRT's quiet abort path instead of exercising the fatal report used by the release runtime. The fixture now selects that reporting path and the Linux test uses distinct parameter names. The source-history check identified authored controller artwork, synthetic compiler fixtures and numeric RDP counter readings. Their exact reviewed Git blobs are registered in the repository hygiene inventory. CI reruns and final regional package verification are pending.
