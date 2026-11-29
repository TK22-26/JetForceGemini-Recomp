# RENDER-MIZAR-SLAM: Mizar's claw slam and eyes look low-fps; the breath is smooth

- Severity: medium (visual). The whole boss drops to the raw game update rate during its slam attacks.
- Status: **root cause measured; candidate fix verified by trace.** Whole-boss blocking fell from 8% to 0.3% of game updates. Unreleased; owner visual review pending.
- Reported (UTC): 2026-11-24, by the owner while automated first-Mizar runs were on screen: "visually the claw slam into the ground and the eyes still feel choppy lower fps than the others", "breath looks clean tho", "it doesnt feel slow it feel like the interpolation isnt on where it feels very low fps".
- Affected: develop high-refresh Play (Custom frame rate) in the first Mizar fight. Worse on the device clock: fewer game updates per second means larger per-update motion. Likely also v1.5.0/1.5.1, since the rule predates this work.
- Related: [first Mizar attack interpolation](mizar-attack-interpolation.md), [device-clock speed](device-clock-play-speed.md), [GH-064](github-mizar-eye-laser-crash.md).

## Evidence

Measured in guarded job `code-audit-20261124-device-speed`, step 010: develop device clock, Enhanced shadows, muted, gameplay actor trace plus interpolation trace. A traced-only `semantic-motion-detail` row was added. It records, for each rejected actor, the largest guest-world step and which rule rejected it.

- **Semantic interpolation is all-or-nothing per actor.** Any rejected vertex blocks the whole actor, which is then drawn at its endpoint pose: the game update rate, 15–19 Hz in this fight.
- **The boss is blocked in bursts.** MizarBoss motion rejections came in bursts of 3–5 consecutive game updates, repeating in a three-move rhythm. They covered 8% of its updates, in the attack moves.
- **Which rule fires.** Every rejection came from the owned-camera world bound: `semantic_world_motion_continuous`, at most 128 world units per source update.
- **How few vertices trip it.** In a typical rejected update only 3 of about 1,018 boss vertices exceeded the bound. Their largest steps were 130 (p10), 167 (median), 361 (p90) and 473 units at most. Everything else, including the eyes, dropped to the update rate with them. Eye-beam history misses occur in the same bursts.
- **A correct rejection for contrast.** The player's arena-entry relocation moved 638 vertices about 1,612 units each.
- **The breath.** Fireballs (`MizarBall`) use direct-sprite history and are not affected, which matches the owner's report.

## Cause

The bound was meant to catch relocations and model cuts ("two character heights"). For a giant boss, the fast extremity of a slam exceeds 128 units per update while the rest of the actor moves continuously. One rule per vertex then vetoes the whole actor.

## Candidate fix (no fallback)

In `include/jfg/renderer/semantic_presentation.hpp`, when only the owned-camera world bound fails, the vertex is deferred until the whole actor is known. The actor interpolates as one phase when both of these hold:

1. **Bulk check:** its median owned-camera step is within 128 units, so it is not a relocation.
2. **Size check:** every fast vertex stays within half of the actor's previous-pose extent.

Otherwise the actor is blocked as before. UV clones of deferred vertices take the decided result. The traced diagnostics record the extent of any actor still judged a relocation.

Tests in `tests/renderer/semantic_presentation_tests.cpp`:
- A large actor with one fast extremity, including a UV clone, interpolates.
- A whole-actor teleport and a vertex jumping beyond half the actor's extent stay blocked.
- The existing small-actor extremity jump stays blocked.

## Verification

Guarded job `code-audit-20261124-device-speed`:
- **Step 013 (build and tests).** The USA native build passes with generated archives byte-identical. Six renderer CTests pass: `semantic_presentation` with the new cases, `rt64_f3ddkr_texture`, `interpolation_history`, `presentation_cadence`, `vi_presentation` and `video_settings`.
- **Step 012 (traced fight).** The same traced first-Mizar fight on the device clock was run with the candidate. Exit 0.

| Measure | Before (step 010) | Candidate (step 012) |
|---|---|---|
| MizarBoss game updates blocked by the motion rule | 91 / 1,144 (8%), bursts of 3–5 in every slam | 4 / 1,190 (0.3%) |
| MizarEyeBeam updates blocked by the motion rule | (bursts with the boss) | 0 / 90 |
| playerBoy updates blocked by the motion rule | relocation only | 0 / 1,190 |

**Remaining.** In 4 updates, a small boss part with about 2–3 owned vertices and a 662-unit extent moves 130–187 units with its whole bulk, so the bulk rule still treats it as a relocation. Resolving that needs the part's parent motion and is open. Owner visual review of the slam and eyes is pending; automated ownership evidence does not replace it.

## Owner review of the candidate (2026-11-24 UTC)

The owner played the candidate build (`D:/JFG-previews/code-audit-20261124-mizar-review`, runtime SHA-256 `11c4567a…`, Enhanced shadows, Custom 120 FPS). Report: "eyes and claw still look lower fps". The slam "makes shockwaves and fireballs", which also need checking.

Per-effect coverage from the traced run of the same build (step 012; arena only):

| Effect (actor) | Interpolation path | Result |
|---|---|---|
| Boss body (`MizarBoss`) | Semantic | 99.9% of semantic vertices matched across the scene; boss blocked in 1.7% of its frames (mostly missing history) |
| Fireballs (`MizarBall`) | Billboard sprites | 86.8% matched; unmatched: 180 new-sprite frames (no previous pose), 23 motion rejects |
| Eye beams (`MizarEyeBeam`) | Semantic and sprites | Semantic blocked 16% (new beams); sprites 79.4% matched (15 new, 12 motion) |
| Unnamed effect sprites (glow, particles) | Billboard sprites | 91.1% matched; all unmatched are new sprites |
| Debris (`MineFragment`) | Rigid | 94.5% matched |
| **Shockwave (`MizarShockSpher`)** | **None** | Present in about 1,006 updates with **no** semantic, billboard, rigid or beam history rows. Its custom draw path has no interpolation owner. The [Nov 15 record](mizar-attack-interpolation.md) already noted this gap. |
| **Claw/hand parts (`MizarHookBits`, `MizarHandBits`)**, plus wing, monolith and head bits | **None** | Separate actors with no interpolation rows. The body fix does not cover them. This is the most likely reason the claw still looks low-fps. |

**Status.** The body fix is verified. The shockwave and boss part actors are an open interpolation-ownership gap. Each needs its draw path identified and given owned history, as 1.5.1 did for the eye tracer and direct sprites. New fireball/beam sprites also present their first frame without a previous pose. A host-clock A/B launcher (`Review Mizar - host clock.cmd`, about 29 updates/s) is staged for comparison.

## Effect ownership fix (2026-11-24 UTC)

Owner approval: "approved 2 hours, fix them properly". Work ran in guarded job `code-audit-20261124-mizar-effects` on the same active investigation.

**Evidence (no guessing).** Two traced-only diagnostics were added:
- `JFG_DIAGNOSTIC_PRINT_TYPES=138,139` records every call made while `objPrintObject` draws an actor of those behavior types, with caller and arguments. `objPrintObject` takes the actor in a3.
- A `rigid-unkeyed` interpolation-trace row records any owned matrix whose vertices match no known geometry range.

Their results:
- **Behavior 139 (shock sphere).** It is drawn every frame by Mizar overlay function `0x0440F2FC`, reached through `objPrintCustomObject` with the actor in a0. That function builds a float world matrix (`render.matrix_rpy`, `mathMtxCatF`) and pushes it through unnamed main-code function `0x800419AC`. That function multiplies world by the camera with `mathMtxCatF` and converts the product with `mathMtxF2L` into the emitted matrix. Only `camPushModelMtx` was observed before, so the sphere had no owner. Its vertices are four static batches outside any model; in the trace they sit at physical `0x3094C0`–`0x309660`.
- **Behavior 138 ("bits": hand, hook, wings, monolith, head).** These had at most 8 draw calls in the whole run, and no overlay draw. They are helper actors, not the visible claw. The visible claw is the boss body, covered by the whole-actor rule above.

**Fix.** It uses existing bindings only, so there is no generated-source change:
- `objPrintCustomObject` scopes its actor (a0).
- Within that scope, the last `mathMtxCatF(world, camera, out)` followed by `mathMtxF2L(out, emitted)` binds the emitted matrix to the actor. The world source is the draw's own float matrix. The renderer's existing emitted-byte, live-actor and pose-product checks still apply.
- A custom-bound owner without model geometry keys all vertex batches under that verified matrix with one key per actor lifetime and camera. Per-address keys would make the batches conflict and disable the mesh.

Files:
- `src/boot/native/gameplay_scopes.hpp`: `CustomPrintScope` and `DiagnosticPrintScope`.
- `src/boot/native/guest_execution.cpp`
- `src/boot/native/runtime_state.hpp`
- `src/boot/native_boot.cpp`
- `include/jfg/renderer/presentation_identity.hpp`: `rigid(..., world_source)` and the custom rigid key.
- `src/renderer/rt64_f3ddkr.cpp`: `rigid-unkeyed` evidence.
- `tests/renderer/semantic_presentation_tests.cpp`: custom key test.

**Verification (steps 014–015).** The USA build passes, with generated archives byte-identical. Six renderer CTests pass, including the new custom-key case. The traced device-clock fight exits 0.
- `MizarShockSpher` is rigid-owned in 4,504 frames, and **98.6% interpolate**. Before, it had no interpolation history at all.
- No unkeyed custom draws remain.
- `LightBeam` and `teleportFX` custom draws also receive verified matrix bindings; `LightBeam` already had a beam identity.
- Speed in this run was 0.972× (19.3 updates/s).

**Still open.**
- **New sprites start without a previous pose.** On their first frame, new fireball sprites (`MizarBall`, 13% of sprite frames), eye-beam sprites and effect sprites have no previous pose. A fast new projectile holds its spawn position for one source interval. The proper fix is a birth pose from the actor's own motion. Not started.
- **The small boss part** (0.3% of boss updates).
- **Owner visual review** of the slam, shockwave and eyes.

## Births from the actor's own previous position (2026-11-24 UTC)

Owner: "fix this: The proper fix is to work out its previous position from its own movement, as if it had already been travelling. -- fix the others as well -- approved 2 hours. -- look at the tails on the rocks that fly up from the claw slam those look bad still and eyes still look bad". Guarded job `code-audit-20261124-mizar-births`. Its window was capped at the investigation's remaining recorded budget (6,334 s); no budget extension was written.

**Evidence.**
- **The game stores the previous position.** For every actor type checked, `properties+0x0C..0x14` holds the position before the current update's movement:

  | Actor | Consecutive update pairs matching | First-update step |
  |---|---|---|
  | `MizarBall` | 818 / 818 | 60 units |
  | `MineFragment` | 736 / 736 | 24 units |
  | `MizarEyeBeam` | 372 / 372 | 90–120 units |

  On the first update the field holds the spawn point.
- **Draw paths.** The print-call diagnostic on the current candidate (`e1-evidence`) shows:
  - Eye beams draw through `objDrawTracer` and `camDoSpriteDirect`.
  - Fireballs draw through `camDoSpriteDirect`.
  - Rocks draw through `camPushModelMtx` (rigid, 94% interpolated) and light themselves with `lightSingleLight`.
  - The rock "tails" are not a separate trail mesh. The only remaining unowned-looking candidates are **particles** (`0x80220xxx` particle slots, about 9% new-sprite frames). Particles are not actors and have no stored previous position.

**Changes.**
- **Tracer births (eye beams).** `PresentationTracerIdentity` records the actor's previous-minus-current offset, bounded to 256 units and finite only. Each new tracer vertex gets a birth endpoint at that offset. A tracer birth with no owned camera must pass the same projected-motion check as other semantic vertices.
- **Sprite births (eye sprites, fireballs).** `PresentationSpriteIdentity` records that offset in clip space, through the current view × projection. A keyed billboard mesh with no previous pose starts from its matrix translated by it, subject to a projected-motion bound. A larger jump is still a cut.
- **Tests.** `semantic_presentation_tests.cpp` and `interpolation_history_tests.cpp` cover: a birth interpolates; with no offset the old behavior holds; an over-large jump is still a cut.

**Verification.**
- **Tracer births** (build `runtime-births`, steps 002–003). Renderer tests pass. In the traced device-clock fight, `MizarEyeBeam` semantic frames blocked fell from 16% to **0 of 157**; 24 new beams (96 vertices) started from their previous position.
- **Tracer and sprite births together** (build `runtime-births2`, SHA-256 `b06d504c…`, steps 006–007). Six renderer CTests pass. The first attempt (step 004) failed to compile because a test variable shadowed another; it was renamed. In the traced device-clock fight (exit 0, 0.955×):

  | Effect | Before | After |
  |---|---|---|
  | `MizarBall` sprites | 86.8% matched | **98.7%**; 139 births interpolated, 0 new sprites held |
  | `MizarEyeBeam` sprites | 79.4% | **90.2%**; 24 births interpolated, 0 held (the rest are motion rejects) |
  | `MizarEyeBeam` semantic | 16% blocked | **0 of 231** blocked; 36 births |
  | `MizarShockSpher` | — | 98.6% |
  | `MineFragment` rigid | — | 94.3% |

**Open.**
- **Rock-tail particles.** Particle sprites (unnamed `0x80220xxx` slots) were 86.7% matched in this run; 298 new particles are still held at their spawn point. A trail particle barely moves by itself, so its own previous position would not help. A new trail particle has to follow its emitting rock for its birth interval, using the rock's previous-minus-current offset. That needs the particle → emitter link, for example the updating actor at `partAllocate`. Not started.
- **Eye-beam sprite motion rejects** (about 10%).
- **Owner visual review.**

## Owner 120 FPS review and effect map (2026-11-24 UTC)

**Owner report** from a 120 FPS video: these are still not at 120 FPS:
- the breath's far clouds "much past his mouth" (each lasts about 9 output frames);
- the eye-beam particle sparkle;
- the ground sparks from the eye beams;
- the white, wispy movement tails on the rocks from the claw slam;
- the rocks' ground explosions.

Work ran under the owner's renewal ("approved new time for fixes and additions 2 hours"). The documented `--renew-once` command was issued on the shelved audit investigation: authorization `owner-20261124-effects-lighting-2h`, job `code-audit-20261124-effects-renewal`, expiry 22:04:37 UTC.

**Evidence.** Traced-only `JFG_DIAGNOSTIC_TRACE_CALLS`, steps 002–003:

| Draw path | Evidence | Status |
|---|---|---|
| CPU effect lines: `fxDrawLine` from one generator (`0x8006D5E8`, 4,096+ calls) with 2D screen coordinates; `fxOutputLines` plots them into the framebuffer | **Corrected 2026-11-25:** the `fxDrawLine` callers are only the reticle overlay (`0x00D00xxx`), not the sparks or tails. The attribution was wrong. | Superseded by the frame-capture qualification below. |
| Particle sprites: `camDoSprite` from `0x8005D59C`, the identified partDraw site; `partAllocate` (`0x800604AC`) passes the emitting actor as its sixth argument: `MineFragment` 37, `MizarBoss` 19, `MizarEyeBeam` 2, and some particles | Rock-tail puffs, explosions and breath particles | **Births fixed** (below). |
| Unowned sprites: `camDoSprite` from `0x800245C4` (6–12 per draw) and `0x80024B60`; Mizar-overlay `camDoSpriteDirect` from `0x0440101C` | None runs inside an actor draw scope, so there is no owner; likely the far breath clouds and other effect sprites | **Open.** Needs new call-site bindings for all three regions through the binding pipeline. |

**Particle births** (build `runtime-particles`, SHA-256 `661170a1…`, steps 004–005). The emitter recorded at `partAllocate` is kept per particle slot and serial. A new particle sprite takes its emitter's previous-minus-current offset as its birth pose, through the tested billboard birth path. Renderer tests pass. In the traced fight (exit 0, 0.973×):

| Sprites | Before | After |
|---|---|---|
| Particles | 86.7% matched; 298 new ones held | **94.3%**; 108 births follow their emitter; 134 new ones still held, mostly spawned by other particles |
| `MizarBall` | 98.7% | 99.2% |
| `MizarEyeBeam` | 90.2% | 93.3% |

The shockwave stayed at 98.5%.

## Frame-capture qualification (2026-11-25 UTC)

Guarded job `code-audit-20261124-fixall` (owner `/goal` "fix all of the found issues", 8-hour renewal).

**Particle routines (steps 010–011).** `partDraw` (US `0x80063730`) and every routine it calls were located in all three regions from each ROM's own `jal` words. In the Mizar fight:
- The procedural geometry routine (`0x8005D93C`, both lists) and `0x80062A90` emit **no vertices**.
- The model-particle routine (which does push through `camPushModelMtx`) draws no particles.
- So the breath clouds, rock puffs and explosions are **sprite particles**. Those match between updates 94–98% of the time, with births taken from their emitter or parent particle (steps 005–007).

**Method.** A traced-only capture trigger (`JFG_RT64_CAPTURE_TRIGGER`, `src/renderer/rt64_interpolation_capture.hpp`) records every presented frame (120 FPS Custom profile) of six consecutive source scenes. It fires when a harness sees the effect appear. A "held map" marks pixels that change across scene boundaries but never inside a scene, which is exactly what the owner's 120 FPS video shows as low-fps.

| Capture (runtime `fix7`) | Interpolated inside scenes | Held (changes only at scene boundaries) |
|---|---|---|
| Eye-beam attack, 6 scenes, 27 frames | Boss, eye beam, glow, Juno and the HUD reticle | **The purple shards the beam throws along the floor**: 1,644 px at half size |
| Claw slam, 6 scenes, 29 frames | Nearly everything, including the shake, the shockwave, the rocks and the explosions | Scattered edge pixels only (798 px, 74 held in at least three boundaries) |

**Shards.** The trace names them: `LightBeam` actors drawing 4- and 8-vertex batches under their own verified `camPushModelMtx` matrix (`rigid-unkeyed`, 2,666 rows). They have no model instances, so no geometry range matched and the rigid key stayed empty. Candidate (`presentation_rigid_key`): an actor with no model, limb or glass identity is keyed by its own verified matrix, as custom draws already are. Actors with any of those identities still need their exact ranges to match.

- The first version keyed every model-less actor. That broke a severed-limb safety test: a misaligned batch from a limb actor became keyed (step 027, informative failure). The rule was narrowed.
- A unit test covers a model-less shard (keyed) and the limb case (not keyed) in `semantic_presentation_tests`.
- **Live verification (step 049, runtime `fix11`, two eye-beam captures of six scenes each):** `rigid-unkeyed` rows fell from 2,920 to **0**. In the steady capture the held area fell from 1,644 to 578 px (half size). The arcs of held floor shards are gone; a few small specks remain, most likely shards in their first interval with no previous pose yet.
- In the other capture one scene boundary changes 62,290 px at once. That is the eye beam's whole-screen purple flash, a per-update colour change rather than motion.
- **Rigid births (step 053, runtime `fix12`):** a newly keyed custom or model-less draw now starts from its actor's own previous position (`properties+0x0C`), through the same tested birth path and projected-motion bound as sprite births. In two eye-beam captures of six scenes:
  - steady capture: 355 held pixels (half size), and no floor-shard specks remain;
  - other capture: 3,622 held pixels, which are the eye-beam light's per-update brightness steps on the floor glow and the boss's lit legs.
- **Remaining limit:** lighting and colour (vertex colours, the beam's light and the whole-screen flash) change at the game's update rate. Interpolation blends positions and matrices, not colours.

**Breath clouds (steps 057 and 059).** Captures triggered 0.8 s and 1.6 s after the first `MizarBall` (the green breath) appeared:

- On runtime `fix13`, the near half of the cone, the large clouds around Juno that are far from the mouth, was held (6,504 px).
- Visible breath billboards are 97.5% matched (2,852 of 2,924 rows). Their positions interpolate.
- A billboard keeps its owner key while it grows, but only its matrix was blended, so its size stepped at the update rate. Billboard corners are now blended in billboard space too: each corner is keyed by owner and ordinal, and RT64 applies the local velocity under the interpolated matrix. A change larger than the sprite's own extent keeps the native step. On runtime `fix14` it engages on 8,158 of 10,142 sprite-scenes.
- What still steps inside the cone is the gas's translucency and colour fade (7,617 px held), the same colour limit as above. Blending material or vertex colour between updates would need RT64 support that does not exist.
- **Update (2026-11-25):** the gas's fade is carried by primitive/environment colours. Those now blend between updates (working-tree `fix20`/`fix21`, [RENDER-COLOR-STEP](update-rate-colour-steps.md)). USA breath captures hold fewer pixels against `fix14` in all three pairs. Per-vertex lighting (the eye-beam light on the boss and the floor) is being addressed separately in the same record.

## Review build (2026-11-25)

Review build `fix14` (`jfg-native-boot.exe` SHA-256 `01f92920bb331bbd151d22a46d6e84f2d349992ebeafc1f289054b3616a7e1a1`) is staged in the owner's private Mizar review folder. The previous runtimes are kept.

Final verification, step 060:
- **Enhanced:** exit 0, no omitted shadow receivers, no suppression event, zero unkeyed rigid draws, 2 of 1,034 boss updates motion-blocked; eye-shot brightness 96.9 against 100.6 otherwise.
- **Original:** exit 0; eye-shot brightness 91.6 against 99.2 otherwise (the game's own dimming).

Nothing is committed or released.

## Lessons

- **No silent fallbacks.** Rejection of a whole actor's interpolation is a silent quality fallback; measure the failing check before changing it. The owner asked that fallbacks be removed at the source, not tolerated.
- **Absolute world bounds and boss scale.** Absolute world bounds tuned on character-sized actors do not transfer to bosses. Prefer rules that are relative to the actor.
