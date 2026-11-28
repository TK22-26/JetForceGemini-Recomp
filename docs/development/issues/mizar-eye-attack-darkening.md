# RENDER-MIZAR-DARK: Mizar goes very dark during his purple eye-beam attacks

- Severity: low/medium (visual).
- Status: **cause identified; Enhanced-only candidate built, unit-tested and live-verified by automated screenshots** (2026-11-25). The owner's visual check is pending, and nothing is committed or released. Original keeps the game's own attenuation.
- Reported (UTC): 2026-11-24, by the owner from a 120 FPS capture: "I question mizars lighting on purple eye beam attacks. He goes very dark for a second for no real reason".
- **Owner direction:** "updated shadows should fix it tho (original can stay dark if thats how it really is)", then "enhanced*". With Enhanced on, Mizar should not go dark. Original keeps the authentic look if real hardware is dark too.
- Affected: first Mizar fight, during the eye-beam attack. The darkening also appears in automated screenshots of Original-shadows runs and the released v1.5.0 runtime, so it predates this work.
- Related: [RENDER-MIZAR-SLAM](mizar-slam-interpolation.md), [GH-064](github-mizar-eye-laser-crash.md).

## Evidence

Guarded job `code-audit-20261124-effects-renewal`, step 002. The traced-only `JFG_DIAGNOSTIC_TRACE_CALLS` diagnostic logs calls with caller and arguments.

- **Not the screen fade.** All 31 `fxDrawFade` calls (from `0x8006BE18`) occur at VI 1808–1899, the arena intro. **None** fall inside the nine eye-beam windows (for example VI 2519–2683 and 2866–3033). `fxFadeOn` is called every frame from two fixed sites with constant arguments.
- **Not a light-setup call.** Only 7 of 68 `lightSetObjectLight` calls fall inside eye-beam windows; the others are spawn-time light setups. `lightSelectNearby` (from `0x80021B64`) runs every frame.
- **The whole view tints purple**, Juno and the floor included, while Mizar darkens. That points at the per-object lights (ambient and directional colors) the game builds into the display list, or at the eye beam acting as a nearby light, rather than a shadow.

## Cause (2026-11-25)

Guarded job `code-audit-20261124-fixall`, steps 009, 014 and 015. Traced calls captured 0x80 bytes of Mizar's light parameters (boss `+0x18C`) at every `lightPrepare` call from the Mizar overlay.

- The parameters hold a light count at `+0x0E`, the main light at `+0x20..+0x27`, and nearby-light slots from `+0x30` (stride `0x20`, intensity at slot `+0x15`).
- Outside eye attacks the count is 1 and the main light is pure ambient 255 (`+0x24` word `00ff00ff`).
- During eye attacks the eye-beam lights join as one or two nearby lights with intensity up to 254. The count rises to 2 or 3, and the ambient falls to `0x40`–`0xD8` (seen: `00400040`, `009e009e`, `00b800b8`).
- The game does this itself. The light selector (US `lightSelectNearby` at `0x80021B8C`, instructions `0x80021F60..0x80021FD8`) scales the main light by `(319 − brightest) >> 8` whenever the brightest nearby light is `0x40` or more. Next to a 254 light that is 65/256, so ambient 255 becomes 64. The eye-beam point lights then light only the faces turned toward them.
- Mizar does not call the shared selector (step 015: no `lightSelectNearby` call carries his parameters). His slot-68 overlay has its own copy of the same code at `0x0440003C` (same constant `0x13F` at `0x04400420`). Overlays 9, 12 and 102 contain the constant too.
- The vertex colours are computed by the game's own recompiled CPU code (`lightPrepare` `0x800221F0` and its one-, two- and N-light routines). The unaligned 64-bit loads and shifts those routines use (`ldl`/`ldr`/`dsrl32`) were checked against the recompiler's helpers and are correct. So Original's darkness is the game's authored behaviour. It has not been compared with real hardware.

Ruled out on the way: an earlier `lightSelectNearby` post-call correction (step 014) had no effect on Mizar, because his overlay never calls that function.

## Enhanced remedy (candidate)

`include/jfg/renderer/enhanced_lighting.hpp`, hooked in `src/boot/native/guest_execution.cpp` around the newly qualified `game.lightPrepare` binding. It applies only when Shadows is set to Enhanced:

- Before `lightPrepare` runs, the main light is recomputed from the game's own inputs, either the level header (`+0xDB`/`+0xDC` when `+0xDF` is set) or the parameters (`+0x0C`/`+0x0D`).
- It is rewritten only when the stored bytes are exactly the selector's attenuated output for one of the nearby lights' intensities. Parameters written by any other code, or left unattenuated, are untouched.
- After the call the game's bytes are put back, so guest state is unchanged.
- The nearby lights still add their own colour on top of the full main light.
- This covers the shared selector and every overlay copy, because they all feed `lightPrepare`.

Binding and qualification:

- `game.lightPrepare` was added to `config/roms/core-bindings.json` for USA, PAL and Japan (step 016). In each region the body was identified by its own `jal` at `+0x180` to that region's qualified `game.lightSingleLight`. All three qualify.
- The USA normalized corpus was regenerated (step 017). Every compiled input is byte-identical, and the only additions are the binding and its digests.
- The PAL and Japanese corpora were regenerated with this catalog from the preserved generation workspaces under the current normalizer (job `code-audit-20261124-remaining`, step 008d), and both regions' native builds use them. The shared regional release lane's corpus is older than the current normalizer and was not updated in place (step 001 stopped before any copy). On 2026-11-26 the lane corpora for all three regions were regenerated under the current catalog and normalizer, and the lanes built from them (job `code-audit-20261124-release-finish`, steps 004 and 005). In the first Mizar fight on each lane build (USA, PAL and Japanese Enhanced) there were 0 omitted receivers, 0 unkeyed draws and no suppression event. The PAL and Japanese Original fights reached the arena; their brightness was not measured in these runs. The lane builds are unreleased, and owner review of the eye-beam brightness is still pending.
- The operand offsets match in all three regions' selectors (step 012).

Tests: `jfg_rt64_f3ddkr_texture_tests` (`enhanced_main_light_case`) covers the exact Mizar case, the level-header case with a shift, the restoration after the call, and leaving unattenuated or foreign parameters alone.

Live check (step 022, runtime `fix6` built on the regenerated corpus; 70 s holds through 7–8 eye attacks each, muted, traced; both exit 0):

| Mode | Shots taken while an eye beam is live | Mean boss-area luminance, eye vs other shots | Darkest eye shot |
|---|---|---|---|
| Original | 55 | 90.1 vs 100.3 | 72.6: near-black purple Mizar, as reported |
| Enhanced | 79 | 97.6 vs 101.8 | 87.1: full red and yellow colours |

The remaining few percent under Enhanced is the beam effects and the camera framing, not the boss lighting. Screenshots and analysis are in `v4-light-*` of the private job.

Regional live check (job `code-audit-20261124-remaining`, step 012). Default-profile PAL and Japanese builds of the working tree (`9d947f8e…`, `752391f6…`), 60 s holds, muted; Enhanced runs traced:

| Region and mode | Exit | Eye shots | Mean luminance, eye vs other | Darkest eye shot |
|---|---|---|---|---|
| PAL Enhanced | 0 | 33 | 98.7 vs 101.4 | 89.2 |
| PAL Original | 0 | 62 | 90.9 vs 100.2 | 74.0 |
| Japanese Enhanced | 0 | 54 | 97.5 vs 100.3 | 87.2 |
| Japanese Original | 0 | 76 | 93.2 vs 100.2 | 72.3 |

Both regions behave as the USA build does: Original keeps the game's own dimming, and Enhanced keeps the boss lit.

## Next steps

1. ~~Trace the lights the game emits for Mizar's draw~~ (done, see Cause).
2. Optional: compare with real hardware (SummerCart) to confirm what Original should show. The darkening comes from the game's own code, so hardware is expected to match.
3. ~~Verify the Enhanced candidate live~~ (done, step 022). Owner visual check pending.
