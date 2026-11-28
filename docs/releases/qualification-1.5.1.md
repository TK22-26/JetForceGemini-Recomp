# v1.5.1 hotfix qualification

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
