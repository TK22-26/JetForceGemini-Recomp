# RENDER-COLOR-STEP: Colours and translucency change only at the game's update rate

- Severity: medium (visual smoothness at high refresh rates; no gameplay effect)
- Status: verified live. Primitive/environment colours are blended in USA `fix20`/`fix21` and in default-profile PAL and Japanese builds. Per-vertex lighting colours are blended in USA `fix22`, staged for review. Owner visual review is pending; nothing is committed or released.
- Reported and last updated (UTC): 2026-11-25
- Affected versions, execution profile, platform and settings: all builds with frame interpolation (presentation above the game's update rate, for example the 120 FPS profile). Original-rate presentation is unaffected because nothing is presented between updates.
- Evidence origin: recomp frame captures (private jobs `code-audit-20261124-fixall` and `code-audit-20261124-remaining`).
- Related: [Mizar claw slam interpolation](mizar-slam-interpolation.md) (where the limit was first measured); source `cmake/renderer/rt64_color_interpolation.cmake`, `src/renderer/rt64_f3ddkr.cpp` (`prepare_interpolation`).

## Symptoms and reproduction

At 120 FPS in the first Mizar fight, positions and matrices blend between game updates but colours do not. Mizar's far breath clouds fade out in steps. Frame captures of six consecutive updates after a breath show the cloud's fade as pixels that change only at update boundaries (7,617 held pixels in one capture). The eye beam's whole-screen purple flash and the beam's lighting on Mizar also change once per update.

## Evidence and hypotheses

- RT64 interpolates vertex positions (`pos - vel * (1 - weight)` in `RSPProcessCS`) and texture coordinates. Vertex shade colours (CPU-lit in this game) and the per-call RDP constants (primitive, environment colour) always use the current update's values.
- The working tree adds a traced-only diagnostic, `JFG_DIAGNOSTIC_COLOR_SOURCES=1` with the interpolation trace. It records the vertex shade, primitive and environment colours and the combiner for each billboard, rectangle-draw and orthographic call.
- **Measured (step 008c, one traced Enhanced Mizar fight, runtime `fix19`):** 244 billboard identities lived at least six updates. Primitive alpha changed on 239 of them, environment colour on 221 (alpha) and 198 (RGB), primitive RGB on 98 and the combiner on 210. Vertex shade colour and alpha changed on none. The breath and particle fades are carried entirely by RDP constants, so blending primitive and environment colours is the right mechanism, and a per-vertex colour velocity is not needed for them.
- **Measured:** RT64's per-call `rect` is RDP state that persists after a rectangle draw. A triangle call issued after a full-screen rectangle reports that rectangle (about 1,380 such calls per update). Real rectangle draws are identified by RT64's `Projection::Type::Rectangle`.

## Attempts and results

| Date | Hypothesis and change/experiment | Result | Decision and evidence |
|---|---|---|---|
| 2026-11-25 | Blend primitive/environment colours for calls that keep their identity across consecutive scene updates (runtime `fix19`, SHA-256 `734fd849…`) | Built and tests passed. The Enhanced fight (no omitted receivers, no suppression, no unkeyed draws) and the Original fight both completed. **No call was ever blended (0 keyed calls).** The adapter runs before RT64's `fullSync` copies each call's RDP parameters into the draw data, so the draw-data vector it checked was still empty | Informative failure. Breath captures against `fix14`: held pixels 8,170 / 13,630 / 2,636 against 7,579 / 7,097 / 147. That spread is capture variance; frames render identically |
| 2026-11-25 | `fix20`: write the previous colours into the call descriptors that `fullSync` copies; limit rectangle identity to rectangle draws | Not built yet. Step 013 stopped at a CMake re-run caused by a concurrent working-tree change (see the code-audit log), before any `fix20` binary existed. The source change compiled in the default-profile PAL and Japanese builds (step 008d) | Rebuilt after the owner's go-ahead (job `code-audit-20261124-continue`, step 001; SHA-256 `7754771d…`, from a corpus regenerated under the current catalog) |
| 2026-11-25 | Same `fix20` renderer change in the default-profile PAL and Japanese runtimes of step 008d (both compiled it; object files are newer than the edit). Breath captures, Enhanced, 120 FPS, interpolation trace (step 015) | PAL: 33,072 and 30,923 blended calls over about 1,370 updates each (about 940 keyed calls per update). Japanese: 40,641 blended calls over 1,479 updates. All runs exited 0, and the captured frames render normally (breath gas fades within updates, no colour artefacts). The same runtimes passed the step 012 Enhanced and Original fight checks | Mechanism verified live. No regional baseline exists for a held-pixel comparison, so the visual gain is not quantified |

The `fix19` candidate works in three parts:

- **Identity.** A call is the same call across updates when it has the same billboard owner key, semantic vertex key or rigid key on its first vertex, together with its ordinal under that key. Matched calls require the transform or semantic history to be matched. A full-screen rectangle is identified by its projection position, combiner, other-mode and ordinal.
- **Adapter.** When the colours differ from the previous update, the adapter stores the previous update's colours in two new RDP parameter fields and sets `cameraFade.z`.
- **Shader.** `RasterPS` blends the current colour with the stored previous colour by the presented frame's weight, which the workload queue supplies through a new frame parameter, `jfgColorWeight`. Calls without a previous colour keep their own, so nothing fades in from nothing.

The blend is active only with interpolation.

| 2026-11-25 | `fix22`: per-vertex shade colour velocity. RT64 gains a colour velocity buffer through its vertex processing (`RSPProcessCS` `srcColVel`), set up like position velocity. The adapter fills it for meshes whose local shape (`meshes[m].key`: model-space positions and topology), ordinal among equal shapes and vertex count agree across consecutive updates, under an identical or matched transform | Eye-beam captures: about 310 meshes pair and about 160 vertices change colour per update. Mizar's lit head and the floor glow now change gradually inside an update, with no colour artefacts. Held pixels against `fix21` went 7,939 → 1,880 and 476 → 1,950, too dependent on the captured moment to quantify. Replay retrace hashes are identical to `fix21` (7,694); the live fight holds 1.000× (worst 10 s 0.999); the Enhanced and Original checks pass | Verified (job `code-audit-20261124-continue`, steps 015–016; SHA-256 `5c4ff708…`). Staged in the owner's review folder |

## Actual resolution

Pending verification.

## Verification and remaining limits

- Verified (PAL, Japanese): calls blend every update, fights complete, Enhanced shadows unaffected (step 012).
- Verified (USA `fix20`, job `code-audit-20261124-continue` step 002). Each delay ran a breath capture on `fix14` and on `fix20`. Held pixels went from 6,720 to 2,905, from 5,594 to 4,856 and from 2,538 to 2,278, with 28,775, 33,621 and 31,084 blended calls. The Enhanced fight shows no omitted receivers, no suppression event and 0 unkeyed rigid draws, and the Original fight completes. Held pixels also include texture animation and lighting, which still change once per update, so they don't fall to zero.
- Pending: owner visual review.
- Per-vertex shade colours (CPU lighting) are blended in `fix22`. Still not blended: fill-colour rectangles, lit (`G_LIGHTING`) vertices, whose colour RT64 computes on the GPU, and any change with no previous value (an effect's first frame). A mesh whose shape changes between updates (a deforming effect) keeps its native colour step.

## November 28 draw ownership correction

The original colour-history traversal consumed indexed mesh faces for raw RDP rectangles and triangles. That allowed a new full-screen effect to inherit an unrelated mesh colour and shifted the indices used by later draws. The local USA preview now follows RT64's separate vertex streams. Quick character selection and the Brig door were verified with captured presentations at 120 FPS. [Juno selection](juno-first-save-selection-flash.md) and [Vela exit door](brig-exit-door-flicker.md).

## Lessons for future ports and changes

- The F3DDKR adapter's interpolation preparation runs before RT64's `fullSync`. Per-call state must be changed in the call descriptors, not in the draw-data vectors `fullSync` fills afterwards. A blend counter in the trace caught this; a build and a passing fight did not.
- RT64's interpolation has no colour channel. Colour blending needs an identity across updates as positions do. This game's semantic and owner keys provide one, so no new matching is required.
- Blending a colour that toggles every update (a damage blink) turns a square wave into a triangle wave. It still reads as a blink at 120 FPS. A change with no previous colour (a flash that starts) still appears at once.
