# GH-047: Floor reflection cadence and missing reflected geometry

- Status: owner-approved reflected geometry and motion corrections released in v1.5.0; approved reply posted and GitHub issue closed on 2026-11-09, with reopening offered if either symptom persists.
- Report: [GitHub #47](https://github.com/TK22-26/JetForceGemini-Recomp/issues/47).
- Owner follow-up: 2026-10-25, after development commit d98d7fc; reaffirmed fixed 2026-11-08.
- Severity: visible rendering defect; no gameplay failure reported.

## Current resolution

On November 8 the owner confirmed **#47 is fixed**. Correct mirrored face culling
restores the reflected geometry, and separate reflected skeletal animation history
provides smooth motion without corrupting ordinary actor history. This reaffirms
the October 25 acceptance and retained automated verification.

Both corrections are released in
[v1.5.0](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.0).
On November 9 the owner approved the reply and closure, specifically requesting
that the reply also mention incorrect character culling. The
[posted reply](https://github.com/TK22-26/JetForceGemini-Recomp/issues/47#issuecomment-6734744212)
describes smooth high-frame-rate reflections and the correction for apparent
missing parts of reflected characters. GitHub closure was verified; the reporter
was invited to comment with the location and character if either symptom remains,
and the owner will reopen it.

No additional route, character or regional testing is inferred from this update.
The independent PR #59 validation below records an additional negative-viewport
compatibility defect and an isolated tested candidate. It does not revoke the
accepted visual correction
or constitute approval of that PR. Earlier unreleased and pending-approval entries
below retain their historical context.

## Symptoms and reproduction

The owner believes reflected motion may already run at 60 FPS, but reports
persistent missing regions of reflected character models: apparent missing
vertices/triangles and see-through areas resembling the earlier skirt defect.
The defect is reportedly always visible. The first area offers easy access to
reflective surfaces. The supplied capture is Juno in Goldwood room 92, using a copied profile at 120 FPS.

## Evidence and hypotheses

Separate geometry visibility, winding/culling, depth/alpha behavior and native
reflection updates from interpolation. Similar appearance does not establish
the same cause as the accepted proximity-fade repair; that correction concerns
the added Modern close-camera fade. Do not change global culling, depth or alpha
rules without matching the reflected draw and native behavior.

No remedy or verification is claimed at intake. Preserve the working geometry,
camera, light, fire and marker changes. Use copied profiles/saves, muted hidden
replays and the existing guarded investigation with all counters preserved.
The owner approved up to three hours. No GitHub response is authorized.

## Tracker intake

The #47 reporter uses v1.4.0 on Windows 10, GTX 1080 and an Xbox controller.
They report lower-rate character reflections at high output rates, while flying
enemy debris reflects smoothly. Their suggested location is the beginning of
Mizar's Palace with Juno or Vela; it happens every attempt. No comments or support
capture are attached at intake. The owner's missing-geometry symptom is additional
to that original cadence report; investigate whether the causes are related.

## October 25 capture and first hypothesis

The owner completed the copied-profile, 120 FPS capture in Goldwood's first
reflective room. The snapshot, controller input and render traces are retained
privately on D:. A muted replay reproduced the final pose. The original capture
is unchanged. Its neutral disconnected controller samples retained Modern mode
5, which the replay parser rejects; a private replay copy canonicalized only
those otherwise-zero disconnected samples to mode 0. This recording/reader
mismatch is a diagnostic tooling limitation, not evidence of a gameplay fault.

The original `realReflectPrint` brackets its mirrored draws with native
`G_SETGEOMETRYMODE(0x1000)` / `G_CLEARGEOMETRYMODE(0x1000)`. Our DMA triangle
handler overwrites culling from triangle flags and viewport sign alone. The
first candidate retains the guest mode separately and applies its winding
reversal, preserving native double-sided triangles and restoring ordinary
culling after the pass. This is a candidate pending replay and live verification.
The consulted GLideN64 DMA triangle handler has the same overwrite; it does not
independently establish correct JFG reflection behavior.

Animation cadence remains a separate investigation: mirrored skeletal draws
use a temporary adjusted camera matrix outside the regular camera registry.
No cadence resolution is claimed yet.

## Confirmed causes and candidate remedy

There are two independent presentation faults:

1. **Face winding.** The reflected world transform reverses handedness. The
   native pass explicitly requests front-face culling, but the HLE DMA triangle
   handler discarded that request. It drew the reflected model's inner/back
   surfaces, producing apparent holes rather than missing source vertices.
   Retain guest geometry state separately from RT64's per-triangle state, apply
   the requested reversal, keep double-sided flags, and honor the native clear
   at the end of the pass. This applies in Original and interpolated modes.
2. **Skeletal motion ownership.** The native reflection routine emits an
   actor-specific adjusted camera matrix, outside the normal camera registry.
   The skeletal palette therefore had no matched reflection animation history.
   Observe that exact native conversion and retain its inverse-actor, mirrored
   actor, view and projection operands. Accept only unchanged matrix bytes and
   the same live actor/model allocations. Validate the operands against the
   decoded matrix, fold the mirror into the bone's world transform, and use the
   ordinary camera for presentation. A separate reflection history namespace
   prevents reflection birth/death from blocking the direct model's animation.

This does not replace the native reflection system, increase simulation speed,
change the water's opacity, or remove model faces. Native scene cuts, invalid
matrices, freed actors, overwritten buffers and stale records still reject
history. No floating camera guess or position-only identity is used.

### Validation and remaining limits

- Native F3DDKR, semantic presentation, interpolation history and RT64
  interpolation suites pass. Checks cover normal/mirrored and negative-viewport
  culling, double-sided triangles, restoring ordinary culling, buffer reuse,
  actor retirement, room changes, and independent reflection birth/death.
- The copied-input Goldwood replay completes at 120 FPS and Original FPS. The
  source save hash remains unchanged. Comparison images show the corrected
  reflected outer surfaces. These are same-route comparisons, not claims of
  bit-identical timing: startup pacing and scene counts vary between runs.
- The final 120 FPS replay accepts all 924 observed reflection matrix bindings.
  It matches 1,382,130 of 1,386,456 reflected vertex samples across the route;
  only three reflection draws lack history (initial cadence and newly appearing
  reflected geometry), with no conflicting or invalid samples. In the final
  continuous scenes, all 1,506 reflected samples match, increasing total matched
  semantic samples from 3,312 to 4,818.
- Original FPS completes the route without semantic reflection interpolation,
  as intended. The interpolation screenshot helper produces no Original-mode
  images; its post-run image assertion failed after the successful game exit.
  Do not count that helper failure as a game failure or claim Original screenshots.
- The owner preview is 120 FPS with the FPS box hidden and a separate copied save.
  Owner visual acceptance and the reporter's Mizar's Palace/Juno/Vela retest
  remain pending. No public issue reply, release, or closure is authorized.

Private evidence: `D:/JFG-private/reflection-geometry-20261025/`, including the
sealed baseline, original inputs, private input normalization receipt,
`replay-validation.json`, native test/build results, and the preview receipt.
Initial compiler attempts exposed incorrect opcode macro names and a missing
matrix-conversion forward declaration; corrected builds and tests passed. A
source edit attempted during compilation was refused by Windows; no preview
binary was replaced while running.

### Transferable lessons

Keep guest rendering state separate from host-derived per-primitive state.
A mirrored model needs reversed winding and independently owned motion history.
Shared source vertices and bone palettes do not make the ordinary and reflected
passes interchangeable. Capture native transform provenance before temporary
stack/matrix storage is reused, and make reflection visibility independent of
ordinary actor interpolation.

Source: [F3DDKR adapter](../../../src/renderer/rt64_f3ddkr.cpp),
[presentation identity](../../../include/jfg/renderer/presentation_identity.hpp),
[native conversion observer](../../../src/boot/native/guest_execution.cpp). Related:
[Vela proximity fade](vela-skirt-focus-tearing.md),
[actor history fallback](camera-turn-actor-jumps.md).

## Owner acceptance, October 25

The owner approved the reflection fix after two checks. They did not specify
those checks' exact characters or locations, so no additional route coverage is
claimed. Both corrections are accepted locally and remain unreleased. Their
newly reported laggy shadow is separate work under GH-046; it does not revoke
reflection acceptance. The original #47 reporter has not yet retested this build.

## October 27 local batch audit

Status: owner-approved local reflected geometry and motion corrections; unreleased.

Correct mirrored face culling and keep mirrored skeletal presentation history separate from ordinary actor draws.

Verification: Recorded Original/120 native and Goldwood replays passed; Owner approved after two checks; unspecified additional route coverage is not assumed. No GitHub action was performed.

## Open PR #59 review, 2026-11-04 UTC

Static review of [PR #59](https://github.com/TK22-26/JetForceGemini-Recomp/pull/59),
head `b075dd46101c2fbeb3fa82a8e036a4004f123bba`, compared its complete single-file
diff with `develop` at `ed5f7c79e02040d8277dcf04434e0b08b7c97952`. No PR code was
built or run, and no merge, remote review, closure or contributor message followed.

The proposed guest-front-cull tracking, task reset and double-sided handling
substantially overlap the accepted develop fix. It does not add our separate
reflected skeletal animation history. Owner acceptance on October 25 belongs to
our implementation, not this PR head; the contributor's own gameplay tests are
separate evidence.

There is one real semantic difference to resolve before substituting algorithms:
current `dma_triangles` combines viewport sign with the guest mirror bit; the PR
removes viewport-sign handling. Their single-sided negative-viewport cull choices
are opposite. Current `rt64_f3ddkr_texture_tests.cpp` explicitly covers those two
cases. The PR cites original-microcode analysis; existing test expectations alone
also do not prove that develop's rule matches the microcode. This static comparison
establishes a disagreement, not a newly reproduced game defect in either version.

Recommendation: treat the main visual fix as substantially superseded, retain
contributor credit, and narrow any further review to the viewport rule with an
original-microcode/reference comparison and regression evidence. Do not blindly
merge the older main-based patch or claim it is needed for the already accepted
reflection visuals. GitHub reports mergeable against main but blocked, with no
submitted review or reported checks; the precise block reason is unestablished.
Existing owner acceptance and pending reporter/release status remain unchanged.

## Post-release PR #59 review, 2026-11-09

Re-read the complete PR diff at unchanged head
`b075dd46101c2fbeb3fa82a8e036a4004f123bba` against current published `main`
`3bbef565de1302f6489c9dfd0fc15525621fbd6a`. GitHub now reports merge conflicts,
with no submitted reviews or reported checks. This supersedes the November 4
mergeability observation, not its retained source findings.

Current `src/renderer/rt64_f3ddkr.cpp` already retains guest geometry state,
resets it per task and preserves double-sided triangles while reversing mirrored
face culling. It also retains the separately implemented reflection animation
history. The owner-approved visual remedy is now released in v1.5.0.

The remaining algorithm difference is negative viewport X scale: current code
combines viewport sign with the mirror bit, while the PR uses only the mirror
bit. `tests/renderer/rt64_f3ddkr_texture_tests.cpp` covers both negative-viewport
cases, but those expectations alone cannot settle the original-microcode rule.
No new game defect or microcode equivalence was established by this review.

Recommendation: close this PR as substantially superseded by the released fix,
acknowledging the contributor's independent investigation. Preserve the viewport
question for a narrowly scoped follow-up supported by original-microcode or
reference-render evidence; do not require a wholesale rebase of the old fix.

This was a source/document review only. The production guard remains enabled;
the existing high-refresh investigation is shelved with zero remaining normal
attempts/activity. No build, test, replay, guard mutation, code change, merge,
remote review, contributor message or PR closure was performed.


## Independent PR #59 validation, 2026-11-09

**Current recommendation: retain and adapt the PR's culling correction.** This
execution-backed finding supersedes the earlier closure recommendation above.
The owner requested independent research and explicitly approved a two-hour
continuation of the same production investigation. The guard stayed enabled;
original roots and counters were preserved. No PR comment, review, merge,
closure, commit or release was performed.

**New limitation:** released v1.5.0/current main `3bbef565de1302f6489c9dfd0fc15525621fbd6a`
selects the wrong winding for single-sided DMA triangles with negative viewport
X scale. Severity: medium rendering compatibility defect, reproduced in command
fixtures; no new affected gameplay location has been reproduced. Prior owner
acceptance of the normal reflection surfaces and animation remains valid in its
recorded scope. Positive viewport and double-sided cases retain their behavior.

### Independent source and execution evidence

- Read the original guest reflection commands and disassembled the original RSP
  bytes, rather than treating the PR description or existing tests as an oracle.
  The per-triangle update at IMEM `0x1754` through `0x1770` controls back culling
  from flag `0x40`, preserving the guest front bit. Triangle setup uses that
  front bit to redirect the single-sided test; double-sided triangles stay
  uncullable. Its determinant uses already-transformed screen coordinates.
- [GLideN64's DMA handler](https://github.com/gonetz/GLideN64/blob/master/src/gSP.cpp)
  explains the inherited viewport-sign rule, but is not independent proof of JFG
  hardware behavior. The pinned
  [RT64 winding implementation](https://github.com/rt64/rt64/blob/5473732a822a4423b5696e7cb18fecc425a59875/src/hle/rt64_rsp.cpp)
  already incorporates viewport scale into screen positions and swaps triangle
  indices for front culling. Applying the viewport sign again in our adapter
  selects the opposite face for a negative scale.
- Executed the untouched original triangle-mode and triangle-setup instructions
  using the scalar/vector handlers from
  [CXD4 revision 00906a9](https://github.com/mupen64plus/mupen64plus-rsp-cxd4/tree/00906a92641c540a64e4e7505012157315314810).
  Two instruction-fetch observation hooks stop at bounded entry/exit points;
  instruction semantics were unchanged. This is original-microcode execution
  with synthetic post-transform vertex-cache inputs, not a full game or RDP run.
- All 48 nondegenerate, unclipped cases cover six vertex orders, both viewport
  signs, both guest mirror-bit states and both triangle sidedness flags.
  **PR rule: 0 mismatches; current rule: 12 mismatches.** All disagreements are
  single-sided negative-viewport cases. Degenerate/clipped geometry, full vertex
  transformation and hardware timing are outside this oracle's scope.
- Verified the original 4,752-byte code and 2,048-byte constant-data blobs are
  byte-identical in USA, PAL and Japanese ROMs. SHA-256:
  code `41c7f6dc9ff906d876bc858b36a0ddb0b78313f53b2a2df8a740f66c8af406d4`;
  data `0763ee36082c69cc8328261c700deb0ff13682f56c2bfeffada97433600333ac`.
  This establishes shared code, not regional gameplay validation.

### Isolated candidate and regression result

A detached worktree at the current main commit retains our existing guest-mode
tracking, task reset and reflected animation history. The candidate only removes
the second viewport-sign adjustment and updates the two incorrect expectations.
A new fixture passes actual matrices, vertices and DMA commands through the
adapter and checks emitted index order/screen-space winding against the 48
independent reference decisions. Running with interpolation on/off and framebuffer
widths 16/320 gives **192 cases: baseline 48 disagreements, candidate zero**.
The existing baseline texture suite passes despite encoding the wrong rule;
the final corrected fixture and complete renderer texture suite also pass.

Private evidence ID: `pr59-validation-20261109-owner2h`, including
`ucode-provenance.json`, `oracle-source-receipt-v2.json`, `oracle-cases-v2.json`,
`regional-ucode-comparison.json`, both adapter comparison receipts,
`adapter-final-validation.json`, `pr59-candidate.patch`, and build/test logs.
The initial interpreter harness failed to link its external callback; the initial
adapter probe used the wrong RT64 matrix member name. Both were corrected and
their failures retained. The first dependent candidate step stopped at its failed
prerequisite without applying changes. None is a game/runtime failure.

**Status: verified in focused tests; private candidate, awaiting gameplay visual
validation and integration.** No production code in the owner's checkout changed.
The contributor's exact old-base PR was not built unchanged. Before merging an
adapted PR, retest Mizar's Palace and SS Anubis with ordinary/reflected characters,
Original/high-refresh presentation and both render backends. The CPU fixtures do
not claim GPU output or live visual acceptance.

Lesson: tests that repeat an implementation's cull-mode choice can preserve its
mistake. Keep reference-derived screen-winding decisions and original guest state
separate from host-derived per-triangle geometry state.

## Owner-approved PR #59 comment, 2026-11-10 UTC

The owner explicitly approved posting the revised contributor follow-up.
The [posted comment](https://github.com/TK22-26/JetForceGemini-Recomp/pull/59#issuecomment-6755290460)
reports the scoped microcode and adapter results, requests a rebase preserving
existing state tracking and reflection animation, and asks the contributor to
verify Mizar's Palace and SS Anubis on D3D12/Vulkan with Original/high-refresh
presentation. It asks for results and any untested combinations.

The remote body was read back and matched against the approved UTF-8 text,
normalizing line endings and the terminal newline only. PR #59 remains open;
no merge, formal review approval, new test or release occurred. The isolated
candidate and pending gameplay/GPU validation retain their status above.
