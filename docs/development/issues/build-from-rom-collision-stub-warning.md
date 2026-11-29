# BUILD-ROM-20261125: Default-profile from-ROM build fails to compile

- Severity: high for source builds. `scripts/build/build_from_rom.py` cannot produce an executable. Packaged releases are unaffected.
- Status: verified, not released. The fix is in the working tree, not committed. Default-profile PAL and Japanese compiles pass. A fresh end-to-end `build_from_rom.py` run built a USA bundle (with the script's own resume step after an outside collision), and that bundle played the first Mizar fight in Enhanced and Original.
- Reported (UTC): 2026-11-25; last updated 2026-11-26
- Affected versions, execution profile, platform and settings:
  - Source tree since commit 6ef37e9 ("Implement shared US, PAL and Japanese program architecture"), including the current develop tree.
  - Windows MSVC, default original-OS CMake profile: the profile `build_from_rom.py` configures. It leaves `JFG_EXPERIMENTAL_NATIVE_COLLISION` OFF, and `JFG_WARNINGS_AS_ERRORS` is ON by default.
  - Builds configured with the release initial cache `cmake/native_release.cmake` are unaffected. That covers the release lane and the enhanced review/dev builds.
- Evidence origin: recomp build logs (private job `code-audit-20261124-remaining`, step 008).
- Related: [ROM bootstrap](../rom-bootstrap.md); source `include/jfg/boot/native_collision.hpp`.

## Symptoms and reproduction

Configure a native build the way `build_from_rom.py` does: default profile, generated code enabled, phase 6/8 native boot. Then build `jfg-native-boot`. Compilation stops in every translation unit that includes `native_collision.hpp`:

```
native_collision.hpp(36,67): warning C4100: 'layout': unreferenced formal parameter
native_collision.hpp(36,67): error C2220: the following warning is treated as an error
```

It occurred 11 times in a PAL build. The generated game code and every other library compiled; only the final executable target failed.

## Evidence and hypotheses

- Without `JFG_NATIVE_COLLISION_ENABLED`, the header selects an inline stub of `native_collision_execute` that calls the generated function and ignores its `layout` argument. The parameter was named, so `/W4` reports C4100, and `jfg-native-boot` builds with `/WX`.
- The release initial cache forces native collision ON, so that branch is never compiled there. The release, the regional lane and the US dev build all use that cache, which explains why no prior build caught it.
- CI does not build `jfg-native-boot` with generated code, because that needs a private ROM-derived corpus.

## Attempts and results

| Date | Hypothesis and change/experiment | Result | Decision and evidence |
|---|---|---|---|
| 2026-11-25 | Fresh PAL configure as in `build_from_rom.py` (no initial cache) for the Mizar regional verification | Generated code compiled; `jfg-native-boot` failed with C2220/C4100 at the stub | Root cause identified: the unused named parameter in the disabled-collision stub |
| 2026-11-25 | Leave the stub's layout parameter unnamed | Default-profile `jfg-native-boot` compiles and links for PAL (SHA-256 `9d947f8e…`) and Japanese (fresh build directory, `752391f6…`); the source tree was unchanged during the build (step 008d) | Same default-profile PAL build directory as the failure, reconfigured from the working tree (job `code-audit-20261124-remaining`) |
| 2026-11-25 | End-to-end `build_from_rom.py` run (job `code-audit-20261124-release-prep`, step 001): USA ROM, fresh build root, fresh dependency clones, fresh WSL generation, default profile | Clones, extraction, WSL CPU and audio generation and configure succeeded, and all generated code compiled. At 00:05 UTC another agent edited `cmake/renderer` files (D3D12 DXIL raster specialization) in the shared tree mid-build. The edits triggered parallel CMake re-runs inside the build, which collided (`configure_file` permission denied; camera-fade patch site missing) | Not attributable to the script or the stub fix. Rerun pending on a stable tree |
| 2026-11-25 | The script's own `--resume-native` on that workspace, with the owner's go-ahead once the other work was done (release-prep step 004) | Native build passed: exit 0 in 8.8 minutes, bundle `jfg-us-r0`, executable SHA-256 `9b59d822…`. The source tree was unchanged during the build. The smoke test started the bundle, but both game windows were closed from outside before the arena (after 26 s and 2 s, during the owner's interruption; status `window-closed`, exit 0) | The build half of the end-to-end run is verified. The play check is repeated on the same, unchanged bundle in job `code-audit-20261124-release-finish`, step 003 |
| 2026-11-26 | Play the same bundle (SHA-256 verified unchanged): first Mizar fight, muted, Enhanced and Original, with game runs serialized against other agents' (job `code-audit-20261124-release-finish`, step 003) | Both reached the arena: Enhanced at 36.7 s, eye beams from 12.8 s; Original at 39.4 s, eye beams from 24.4 s. Both exited 0 and no other game ran. Pacing (0.87–0.90×) was measured under heavy outside load (about 70–78% CPU) and is not a result | **End to end verified** for the USA default profile: fresh clones and generation, the script's own resume after the collision, the bundle, then live play in both modes |

## Actual resolution

The disabled-collision stub in `include/jfg/boot/native_collision.hpp` declares its `NativeCollisionLayout` parameter without a name. That matches its intent, since the argument is unused when native collision is not compiled in. Behaviour is unchanged. The change is in the working tree only; no commit or release exists yet.

## Verification and remaining limits

- Default-profile PAL and Japanese builds of `jfg-native-boot` compile and link with warnings as errors. Their first-Mizar-fight live checks are recorded in the code-audit log (step 012).
- End to end (2026-11-26): `build_from_rom.py` built a USA bundle from a fresh build root. It started from fresh dependency clones and fresh WSL generation; an outside CMake collision needed the script's own `--resume-native`. The bundle (`9b59d822…`) then reached the first Mizar arena in Enhanced and Original. The script's `--play` launcher path was not used; the harness played the bundle directly.
- Not repeated: PAL and Japanese through the whole script (their default-profile compiles were verified separately).
- Observation: the default-profile PAL and Japanese builds completed the first Mizar fight but ran well below real time on the device clock: PAL 0.62–0.66×, Japanese 0.70–0.75×. The USA release-cache build ran about 0.85–0.97× on the same machine the same afternoon. The default profile omits the native play optimizations, native collision and the five-slot workload queue. As [ROM bootstrap](../rom-bootstrap.md) states, a default source build does not qualify measured performance. Whether from-ROM builds should select the release cache is a separate decision. **Update:** with in-place MMIO traps (`fix21`), the same default-profile builds run the fight at 0.986–0.994 of real time (PAL) and 0.984–0.997 (Japanese); see [PERF-DEVICE-CLOCK](device-clock-play-speed.md). The low speed was largely guarded-MMIO trap cost, which the default profile felt most because it has no direct routes.

## Lessons for future ports and changes

- The default from-ROM profile and the release initial cache compile different preprocessor branches. A header change must compile under both.
- A local check that builds `jfg-native-boot` in the default profile, as `build_from_rom.py` does, would catch this class of break before release.
