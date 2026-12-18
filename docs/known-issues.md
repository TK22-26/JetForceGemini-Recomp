# Known issues

Reviewed December 5, 2026. Each entry identifies its tested build and remaining verification. The [latest stable release](https://github.com/TK22-26/JetForceGemini-Recomp/releases/latest) lists the published Windows package.
Use the [issue index](development/issues/README.md) for full reproduction, attempts, causes and evidence;
[project status](status.md) and the [changelog](../CHANGELOG.md) describe delivered features.

## Open problems and verification still needed

[RecompLauncher (#71)](development/issues/recomplauncher.md) passed a direct
PAL launch and local file restore. In-app setup and cloud restore still need
verification. Managed profiles are separate from standalone saves. The v1.5.2
download predates this integration.

| Problem | Current evidence and limit |
|---|---|
| [Main-menu character stutter](development/issues/controller-connection-stutter.md) | Released in v1.5.2. The USA preview recovers after one hitch in Direct3D 12 and Vulkan. The black transition also occurs in the original game. |
| [Widescreen pause border](development/issues/widescreen-pause-border.md) | Released in v1.5.1. Verified on PAL Map. Switching native bug fixes Off restores the gap. |
| [White flash when selecting Juno](development/issues/juno-first-save-selection-flash.md) | Released in v1.5.1. In the USA replay, a quick confirmation now preserves the room and Juno's teleporter effect at 120 FPS. |
| [Vela exit door flicker in the Brig](development/issues/brig-exit-door-flicker.md) | Released in v1.5.1. In the USA replay, the gold panel remained visible on the approach and while Juno stood at the locked door. |
| [First-save freeze in the native bug fixes preview](development/issues/first-save-freeze-native-bugs-preview.md) | Released in v1.5.1 and verified in the USA Brig with **Fix native N64 bugs** On. Off restores the original scheduler race that can freeze the Brig after loading the first save. |
| [Shelved investigation renewal](development/issues/supervisor-owner-renewal.md) | The replacement ran under Windows process containment on the original investigation after an initial Store Python launch failed. |
| [Missing fast-fail crash stacks](development/issues/support-fast-fail-capture.md) | v1.5.1 candidate passes fatal-exit, ZIP, Proton and regional native lifecycle checks; live freeze helper works. Owner review/release pending. The #64 cause has since been reproduced (Enhanced Shadows); see its record. Working-tree candidate `fix24` captures fast-fail crashes on Windows through a Windows Error Reporting module instead of a debugger; it is built and checked on the release lanes and awaits owner review. |
| [Outer aiming reticle](development/issues/reticle-outline-interpolation.md) | The v1.5.2 release keeps the center and outline aligned during rapid aim. Verified in the USA Bog replay at 120 FPS. [Release qualification](releases/qualification-1.5.2.md). |
| [Weapon selection banner](development/issues/weapon-banner-interpolation.md) | Rapid A cycling passed the recorded USA Bog replay at 120 FPS, including two jumps verified in rendered frames. The owner confirmed slow cycling on the preceding build. The owner approved rapid cycling after the follow-up test on build f3afed82. Release is pending. |
| [Character-select nameplate](development/issues/character-selection-nameplate.md) | A local change now produces six different plaque poses between game updates and preserves the original endpoints. Live acceptance is pending. |
| [First Mizar attack interpolation](development/issues/mizar-attack-interpolation.md) | v1.5.1 eye-tracer and direct-sprite ownership passes regional live matched-history/moving-vertex and lifetime checks. It passed again on the develop audit candidate, including with Enhanced shadows. Visual acceptance and release pending; texture cadence is unchanged. |
| [Mizar claw slam looks low-fps](development/issues/mizar-slam-interpolation.md) | Working-tree candidates make the boss, shockwave, fireballs, eye beams, particles and the eye beam's floor shards interpolate, including on their first frame. Frame captures confirm the slam interpolates throughout. Lighting and colour changes (the eye-beam flash and glow) still step at the game's update rate. Owner review pending |
| [Colours step at the update rate](development/issues/update-rate-colour-steps.md) | Working-tree changes blend particle and breath fades (primitive/environment colours) and CPU lighting (per-vertex colours, such as the eye-beam light on Mizar and the floor) between game updates. They are verified live and staged for owner review, but not released. Effects that appear at once still appear at once. |
| [Develop device clock below real time](development/issues/device-clock-play-speed.md) | In-place MMIO traps (working tree, `fix21`) bring the first Mizar fight to real time on the development PC (1.000×, worst 10 s 0.998×) and cut stretched audio by 98% over 11.6 minutes. The game's results are unchanged. Not yet released; lower-end hardware and owner listening review pending. The unreleased crash-capture debugger costs a round trip per hardware-register access. A working-tree candidate (`fix23`) removes most of those accesses except MI, with game state unchanged. A second candidate (`fix24`) replaces the debugger on Windows with a Windows Error Reporting module, which never sees routine exceptions, and completes more register accesses directly (24.2 → 13.5 trapped per screen refresh on the release lanes). It is built and checked on the release lanes of all three regions, with game state unchanged, and awaits owner review. A third candidate (`fix25`) brings trapped accesses down to 0.49 per screen refresh, also with game state unchanged. See [fast-fail capture](development/issues/support-fast-fail-capture.md). |
| [From-ROM build fails to compile](development/issues/build-from-rom-collision-stub-warning.md) | `build_from_rom.py` uses the default profile, where an unused parameter in the native-collision stub is a warning-as-error and stops `jfg-native-boot`. Packaged releases are unaffected. A working-tree fix compiles in PAL and Japanese default-profile builds, and the script itself built a USA bundle end to end (fresh clones and generation, then its resume step) that plays the first Mizar fight in both modes. Not yet released. |
| [Mizar darkens on eye-beam attacks](development/issues/mizar-eye-attack-darkening.md) | The game itself dims an actor's main light to as little as a quarter beside strong nearby lights (Mizar's eye beams). Original keeps that. A working-tree Enhanced candidate keeps the full main light and adds the beam lights on top; it is unit-tested and screenshot-verified in an automated run, and the release-lane builds of all three regions include it. The owner's visual check is pending. |
| [Modern weapon shortcuts #65](development/issues/github-modern-weapon-shortcuts.md) | The development build restores native D-pad favorites and adds keyboard selection. The compact controller HUD aligns beneath ammo and dims to 40% after inactivity. Verified in 4:3 and widescreen. Owner review and release pending. |
| [Controller launcher menu #62](development/issues/github-controller-launcher-menu.md) | The local preview addresses clipped selections, dropped clicks and controller navigation in Start + Back settings. The desktop clear-binding icon also passed three-scale rendering checks. Physical controller retesting, the reported process-wide hang and the menu-bar visibility preference are pending. |
| [First Mizar eye-laser crash #64](development/issues/github-mizar-eye-laser-crash.md) | Reproduced locally on v1.5.0 USA/D3D12 with **Enhanced Shadows** (0xc0000409 at the first eye lasers, 2/2); no crash with Original shadows. A working-tree candidate completes the fight without ever drawing original shadows. Enhanced leaves out the shadows it cannot draw, currently those of the eye-beam craters. The reporter's shadow setting is unconfirmed. Owner review and release are pending. Workaround until then: Video > Enhancements > Shadows: Original. |
| [Negative-viewport culling / PR #59](development/issues/floor-reflection-geometry.md#independent-pr-59-validation-2026-11-09) | Original-microcode and adapter fixtures expose wrong single-sided winding in v1.5.0/current main for negative viewport X scale. Isolated correction passes focused tests; no newly affected game location or GPU visual result is claimed. Not integrated or released. |
| [Private preview save identity](development/issues/preview-save-identity-newlines.md) | Closer-camera preview marker repaired after LF-to-CRLF staging conversion; shipped USA/PAL/JP storage checks pass, saves unchanged. Owner retry pending. |
| [Stacked launcher notices](development/issues/launcher-notification-stack.md) | Local v35 stacks notices with independent animation and expiry; native UI checks pass. Owner visual acceptance remains pending. |
| [Regional ROM selector](development/issues/launcher-regional-rom-selection.md) | Local v34 has cartridge selection, remembered region and `--region`; native UI, CLI and restart checks pass. Physical-pointer owner review remains pending. |
| [Modern Aim release](development/issues/modern-aim-release-camera-snap.md) | v33 passes targeted native checks in all three versions and is owner-approved on PAL/controller. USA/JP manual testing remains pending; unreleased. |
| [Original FPS simulation parity](development/issues/original-mode-simulation-parity.md) | Released Play uses host-clock timing. A local NTSC-U build uses the guest device clock in Play and reproduces the saved bog ant tracks. Physical N64 gameplay timing is recorded for four rooms. For isolated Swamp and Character tasks, the candidate came within 0.2 ms of the standalone console benchmark. Game-level scheduling remains under qualification. The diagnostic 120 FPS loading crash is fixed on the room-48 route. Timing parity remains open. The Swamp device model reaches the console’s verified graphics interruption 1.984 ms early. In-game console tests isolated video and CPU memory contention in both Swamp and Character. Standalone console controls now show that the model overestimates the video-window cost in both drawing lists. |
| [Flying-enemy speed #48](development/issues/github-flying-enemy-speed.md) | The local USA build reproduced the recorded Bog and Swamp updates. Its Classic input path samples against measured screen production time. In three ordinary Bog runs Windows displayed 120 distinct poses per second, with a 10.55 ms longest interval. Independent timed stick changes showed a response in 89–152 ms depending on their arrival within the original update. Owner verification is open. |
| [SummerCart black lower third](development/issues/summercart-black-lower-third.md) | A black band covered approximately the lower third during the physical timing run. Its cause is open. |
| [Intermittent mouse look #32](development/issues/github-mouse-look-and-inversion.md) | Four released-v1.4.0 captures distinguish zero accepted motion in failing sessions from working delivery. Develop fixes a reproduced hosted-window delivery gap; exact reporter trigger, current-build retest and inversion direction remain unverified. |
| [Stepwise audio delay #35](development/issues/audio-crackle-persistent-latency.md) | Develop host-queue recovery has component verification and owner regression-listening acceptance. New November 1 logs contain no audio queue/device timing; the trigger and affected-user current-build result remain unknown. RTSS crackling is separate. |
| [Audio recovery support export](development/issues/audio-recovery-support-export.md) | Fixed in develop commit 067f9a8 with bounded event grammar and actual ZIP regressions. Diagnostic transport is verified; this does not establish the remaining #35 audible-delay cause. |
| [Steam Deck / Proton #40](development/issues/github-steam-deck-proton-startup.md) | Menu corrections released in v1.5.0. Windows/Proton checks and owner Bazzite review pass within their recorded scope. Owner closed the GitHub issue with reopening offered if still broken; Steam Deck hardware retest remains unrecorded. |
| [ROM-button and search-field layout](development/issues/launcher-rom-and-search-layout.md) | Main/menu ROM IDs and styles separated; label alignment and search height corrected. Windows/Proton checks and scoped visual inspection pass; owner acceptance pending. |
| [Opening Invasion audio on Bazzite](development/issues/opening-invasion-audio-proton.md) | Owner reports audible glitch and awkward opening skip; saved Linux evidence and exact cause pending. |
| [About is not a separate window](development/issues/launcher-about-separate-window.md) | Dedicated native About window now passes Windows/Proton UI and process checks. Updated Windows and USB builds delivered; owner acceptance pending. |
| [About-window opening delay](development/issues/launcher-about-window-delay.md) | Controlled Windows/Proton opens do not reproduce the delay. Bounded timing logging delivered; owner capture, cause and remedy remain open. |
| [Windows 10 black screen #58](development/issues/github-black-screen-audio.md) | Cause unverified; renderer diagnostics and Auto/D3D12/Vulkan selection released in v1.5.0. Approved troubleshooting reply posted November 9; issue remains open awaiting hosted window/API and simple direct-EXE results plus a failed-session Support ZIP. Direct launch uses its own defaults and does not prove an overlay cause. |
| [Menu icons and vignette #57](development/issues/github-menu-icon-vignette.md) | Corrections released in v1.5.0; owner-directed reply posted and issue closed November 9, with reopening offered if either symptom remains. Renderer checks and USA widescreen captures retain their scope; no new owner/reporter visual acceptance or PAL/JP capture is inferred. Open PR review remains separate. |
| [Cutscene skip completion #41](development/issues/cutscene-skip-completion-time.md) | The local Windows USA build shortens the opening and Vela's rescue by about half and reduced all nine tested selector timings. Both campaign destinations matched watched game state. Proton and release verification are pending. |
| [Vulkan diagnostic frame readback](development/issues/vulkan-diagnostic-frame-readback.md) | Screenshot capture can crash in the pinned Vulkan image-copy path. Normal no-screenshot Proton Play passes; capture remains unfixed. |
| [Gems through vines](development/issues/vine-gem-occlusion.md) | A candidate adds depth for fully opaque foliage pixels while preserving holes/blending. Component, GPU replay and normal-game checks pass; owner batch review remains pending. Original-ROM EmuHawk also shows the overlap. |
| [SS Anubis moving-platform slowdown](development/issues/ss-anubis-moving-platform-slowdown.md) | Local USA fix verified. Extra Modern camera collision checks consumed guest CPU time. The affected area reached 119.5 presented frames/s with widescreen and the Live Map window open. Owner recheck pending. |
| [Buried Goldwood drone](development/issues/drone-buried-after-hut-collision.md) | The captured actor is below the floor. The collision sequence and original-game parity remain unconfirmed. |
| [Intermittent ledge-route stutter](development/issues/tawfret-lighting-preview-stutter.md) | Captured once and not reproduced on repeated routes; cause remains unlocalized. |

Report [#38](development/issues/github-fet-bubb-crash.md) concerns another project's build and retains its recorded clarification status. The owner confirms [#54](development/issues/github-intel-launch-version-mismatch.md) is not this project's version; it was closed as not planned on November 9 without a new comment, as explicitly directed. No local defect or Intel compatibility result is claimed.

## Accepted fixes and release status

| Change | Acceptance and remaining limits |
|---|---|
| [Independent camera / #55](development/issues/github-modern-free-camera.md) | Owner-approved Free movement by default setting released in v1.5.0; approved reply posted and issue closed November 9, with reopening offered if it does not work as expected. Holding Aim retains Modern aiming; regional/device coverage was not specified. |
| [Movement toggle / #53](development/issues/github-modern-free-movement.md) | Owner-approved optional action released in v1.5.0; approved reply posted and issue closed November 9, with reopening offered if it does not work as expected. Unbound by default; Aim temporarily restores strafing. Regional/device coverage was not specified. |
| [Combat transparency / #52](development/issues/github-combat-player-transparency.md) | Released in v1.5.0; owner-approved option and 180-unit Aim framing. Approved reply posted and issue closed November 9, with reopening offered if still troublesome. Close-camera fading and native collision remain active; regional/device coverage was not specified. |
| [Night vision and damage tint #51](development/issues/github-nightvision-damage-presentation.md) | Released in v1.5.0; owner manually approved USA, PAL and JP. Approved reply posted and issue closed November 9, with reopening offered if either effect still looks wrong. Existing resolution, temporal and ownership checks retain their scope. |
| [Proton mouse confinement](development/issues/proton-mouse-confinement.md) | Owner manually confirms the current build is fully working on Bazzite on November 8. Prior failed capture is preserved; precise cause remains unconfirmed. No separate Steam Deck or regional acceptance inferred. |
| [Name-entry keyboard](development/issues/name-entry-key-animation-cadence.md), [backward body tilt](development/issues/pal-modern-backward-body-tilt.md), and [regional rescue blur](development/issues/vela-rescue-cutscene-stutter-resolution.md) | Owner confirms these three fixes in the v31 retest on November 3. The owner identifies the retest as PAL with a controller; separate US/JP visual qualification is not inferred. |
| [Audio settings window](development/issues/audio-settings-window-delay.md) | Owner confirms the replacement separate window opens immediately. The old approximately 20-second delay's cause remains unknown. Restart an existing launcher to use the new route. |
| [Enhanced Shadows / #46](development/issues/github-character-shadow-jitter.md) | Released in v1.5.0; owner-approved reply posted and GitHub issue closed November 9. Enhanced shadows remain optional alongside Original. Prior combat/chief/cinematic checks and owner acceptance retain their scope; reopening offered if Enhanced still jitters. |
| [Shot effects](development/issues/high-refresh-shot-effects.md) and [actor camera motion](development/issues/camera-turn-actor-jumps.md) | Travelling tracers, grenade shockwaves/fire, opening sparkle and Vela ship-beam corrections have their recorded owner acceptance. Suspected muzzle-flash jitter remains unconfirmed. |
| [Flight camera / skybox cadence](development/issues/cutscene-camera-cadence.md) | Owner accepts two normal live repeats and confirms space-departure jumps are gone. One earlier isolated hitch remains unexplained; Original retains its policy. |
| [Vela skirt fade](development/issues/vela-skirt-focus-tearing.md) | Owner accepts the smooth-layer repair; native checks and replay pass. |
| [Floor reflections / #47](development/issues/floor-reflection-geometry.md) | Released in v1.5.0; owner-approved reply posted and issue closed November 9. Mirrored culling restores reflected character surfaces, and separate reflected skeletal history smooths motion. Prior checks, replays and owner acceptance retain their recorded scope; reporter invited to comment for reopening if either symptom persists. |
| [Floyd objective pages / #49](development/issues/github-floyd-objectives-controls.md) | Released in v1.5.0; owner-approved reply posted and issue closed November 9. Configured Fire cycles the paused objective pages with Modern controls; native-handler, remapping checks and prior owner acceptance retain their scope. Reporter invited to comment for reopening if still broken; no additional device/region coverage inferred. |
| [Actor LOD](development/issues/actor-lod-option.md) | Owner verified live Original/High behavior in Video > Enhancements. Default remains Original. |

[Arcade traps / #50](development/issues/github-arcade-trap-controls.md) are fixed
in v1.5.0 and owner-approved after manual USA, PAL and JP testing on November 8.
The corrected original race module ID and fixed-camera input gates restore
Modern race actions. The earlier failed automated oil fixture remains in the
issue history. The owner-approved reply was posted and the issue closed November 9,
with reopening offered if still broken; no additional gameplay coverage is inferred.

The October 27 batch also contains controls/UI candidates for combat transparency,
free movement and menu/title presentation.
Their individual [issue records](development/issues/README.md) retain owner-review status.
[Batch portability validation](development/issues/local-batch-portability-validation.md) records the
unavailable pinned local WSL sanitizer boundary and the existing Linux quarantine.

## Original game and regional behavior

The local candidate adds **Fix native N64 bugs** in **Game > Settings**. It defaults to On and controls camera angle rounding, the Tawfret helper, vine occlusion, USA flight music and the two stray blue rings in Juno’s SS Anubis departure. The moving ship retained its own exhaust while a hidden ship kept drawing the extra pair over the door. Both settings were verified at Original and 120 FPS. [Booster issue](development/issues/ship-boosters-stay-in-place.md).

The owner reports a [texture wash over Goldwood's starting bridge](development/issues/goldwood-starting-bridge-texture-wash.md)
in native NTSC and requests that it be documented and preserved. Both screenshots
are retained; cause and capture setup are unspecified, and PAL/JP were not compared.
No fix is planned.

Leaving Walkway has **no music on the owner's NTSC N64** and **does have music in PAL EmuHawk**.
On November 9 the owner also reported **music present in JP**, without specifying the test setup.
Physical hardware evidence is scoped to Walkway. The three USA departure headers select 2, 21 and 23 where PAL and JP select flight cue 7. The optional US correction for Walkway, Sekhmet and Goldwood Lodge is verified in local Play, with the original selections restored by switching the setting Off. Owner listening for the current mix remains open. [Issue #45](development/issues/flight-transition-missing-music.md) and [regional catalog](original-game/bugs.md#n64-003-missing-flight-transition-music-on-ntsc-45).

PAL hardware and the JP test setup remain unverified; [PAL/JP recomp support](development/issues/regional-rom-support.md)
now uses one generation/runtime architecture and admits all three exact revisions for local
builds. Final native candidates pass fresh save/reload probes and bounded enhanced
Goldwood Play. The committed launcher passes actual import/setup/direct Play, clean
exit, save isolation and support exports for all three. Additional normal-Play
save creation/reload, checksum validation, exact-path write-failure recovery and
15-minute sessions pass. Sparse audio underrun counters in other runs remain
unexplained; the owner will report any audible problems during manual testing.
These observations do not block the handoff.
A separate public-default source-build test reaches its 8 GiB memory ceiling;
its complete compile/link qualification remains open. Campaign, feature, language,
hardware and release acceptance remain open;
published v1.4.0 packages support their pinned US ROM. The regional issue retains historical
failures, exact build identities and the current acceptance matrix.
[Named overlay owners](development/issues/regional-overlay-ownership.md) and
shared navigation bindings are implemented, with qualified record layouts and live
regional features still awaiting qualification.

The [native N64 catalog](original-game/README.md) distinguishes confirmed hardware bugs from emulator
observations and regional differences. Tawfret's camera-helper square is hardware-confirmed and was
intentionally corrected in v1.4.0; its separate camera-cut interpolation issue was recomp-specific.
[Enemy-clear door indicators](development/issues/door-enemy-lock-distance-darkening.md) also darken at
distance in EmuHawk; further original-game work is deferred and the accepted readability workaround remains.
[Ichor head flight](development/issues/ichor-head-flight-locations.md) was an unconfirmed concern and did
not justify a gameplay patch. These emulator observations are not new hardware-bug confirmations.

## Settings, controls and mods

- Older runtime bundles read their presentation and graphics API preferences at startup.
  The Windows checkout supports live changes and restores the last working device if a switch fails.
  Validation covers a US gameplay replay on Windows with D3D12 and Vulkan. [Live video settings (#63)](development/issues/live-frame-rate-settings.md)
- Modern controls support P1-P4, but some native menu subpages require keyboard/controller navigation.
  SDL/DualSense rumble, gyro and adaptive triggers are unimplemented. See [controls](features/pc-controls.md).
- Storage changes copy without overwriting destination files and restart the launcher; stop gameplay first.
  Keep the selected data directory and `storage-location.txt` with a portable installation.
- Exit warp deliberately bypasses progression for that mod action. Ordinary doors keep native requirements;
  every exit has not been qualified. Give weapons affects the current character once, not infinite ammo.
- Unlock Floyd takes effect in the next room and does not supply mission tokens. Save normally to retain
  inventory changes. Rapid duplicate grants and some command-error presentation remain documented UI limits.
- Motion blur offers Off / Reduced / Original, with Reduced the default. Some original cinematic shots are
  intentionally soft; native boss blur can be uncomfortable at high refresh rates.

## Released corrections and coverage

v1.4.0 includes the reviewed camera, roll, boss-aiming, Floyd, rain/reticle, cutscene, Mods and launcher
corrections recorded in its [qualification](releases/qualification-1.4.0.md). The Ally X reporter confirms
the originally reported bugs fixed and 120 FPS on their setup; that is not a universal performance guarantee.
Invasion slowdown also has reporter confirmation. A closed issue retains its finite verification scope;
weapon-crosshair shared cause and several reporter-specific retests remain distinct from owner acceptance.

The retained campaign run used testing mods and an unlocked-Tribals save. A separate full v1.4 SS Anubis
pass was not recorded as completed. No campaign-wide, every-device or zero-stall guarantee is claimed.
Historical private captures may have been retired under the October 28 storage cleanup; their written
findings and acceptance limits remain in the issue records, with the latest enemy-timing set excepted.

## Windows 10 setup

The prebuilt Windows x64 bundle needs no compiler or WSL. Old [source-setup workarounds](development/issues/github-windows-source-setup.md)
apply to developer builds. Linux source-build remedies are released, but a native Linux/AppImage release
is not qualified. Historical local WSL findings remain in [source validation](development/issues/release-source-validation.md);
required source/tagged-release CI later passed.

Support collection is local and best effort; nothing uploads automatically. Include version, control mode,
location and reproduction steps using the [reporting guide](playtesting.md).

FlashRAM has a shared-device candidate with passing sector, program-buffer,
bitwise-write and command-deadline tests. Final native integration, fresh slots
and separate reloads pass for each region in original-OS probes and normal
enhanced Play. Full-size checksum/padding menus and controlled failed atomic
replacement followed by an exact-path retry also pass on all three. Broader
campaign durability, power loss and hardware timing remain open; see the
[FlashRAM record](development/issues/flashram-device-contract.md).

### PAL presentation cadence (regional source candidate)

Exact VI intervals and the VI clock now reach shared history, world/blur
pairing and RT64 output scheduling, including PAL intervals such as three or
four VIs. Component tests and final native interpolation traces pass. Requested
output rate remains distinct from measured presentation performance; broader
regional motion, display and hardware acceptance remain open. See the
[regional implementation record](development/issues/regional-rom-support.md#five-hour-continuation--current-checkpoint).

### Windows automation containment

Guarded Windows work now requires unpackaged Python and uses suspended launch
before job assignment. Store Python allowed native compiler children to escape
the job despite Python itself being assigned. The 507 affected tests and actual
native compiler containment checks pass; earlier
receipts are not retroactive proof of child containment. See the
[containment issue](development/issues/windows-packaged-python-child-containment.md)
for current verification and compatibility limits.

### Modern Aim release camera transition

The owner reports that releasing Aim in Modern controls snaps the camera back
instead of sweeping into normal view. A shared source candidate preserves the
actual aimed position through the collision solver; focused components pass.
The compiler-memory blocker is corrected and all three v31 test runtimes now
contain this candidate. On November 3, the owner retested it and reported that
release remains instant. The ownership observer was attached to the normal-camera
path that ground Aim bypasses. The replacement observes the actual Aim camera
and passes two emitted-view returns in each region, plus PAL mouse/quick re-aim.
The owner rejected v32: a large initial step and stale collision recovery produce
a jagged scope-out. v33 addresses both and passes the final native checks in all three regions.
The owner approves PAL/controller. USA/JP manual testing remains pending.
The local v33 build is unreleased. Scope-in retains its native implementation.
See the [issue record](development/issues/modern-aim-release-camera-snap.md).

### Owner review dispositions, November 8

#53 and #55 are already owner-tested and approved optional Advanced control
options; no repeat acceptance is requested. The owner directs #54 be noted for
closure because the report concerns another project/version. GitHub closure
has not been performed. Current #57 verification and #58 evidence review are
recorded in their linked issue records.


The November 19 scheduler candidate for [issue 48](development/issues/original-mode-simulation-parity.md#november-19-scheduler-implementation) remains in hardware comparison. The retained Swamp and Goldwood recordings show different update rates across gameplay and the Character screen. In the Swamp recording, the game handled the final graphics interrupt within a median 0.051 ms during play and 0.017 ms on Character.

The post-VI diagnostic replay covered 364.973 units in the Goldwood hold versus 364.488 on N64. The earlier ordinary Play build advanced the ground ants in roughly half the console time. A local NTSC-U device-clock candidate reproduces their console trajectories. Wall time is still under qualification at 120 FPS. Texture timing improved under a separate diagnostic model. Whole-frame and natural-fall parity remain open. [Issue 48 measurements](development/issues/github-flying-enemy-speed.md#rechecking-the-player-facing-clock)
