# Original N64 bugs

Hardware-confirmed observations and owner-reported native behavior are recorded
separately. A screenshot alone does not establish the console or capture setup.

## Confirmed on original N64 hardware

### N64-001: Tawfret chief cinematic shows a camera-helper square

- **Symptom:** a small yellow floating square is visible beside the chief in several cinematic shots.
- **Reproduction:** view the Tawfret chief cinematic and inspect the background around the chief;
  native resolution and television blur can make the helper resemble scenery.
- **Hardware evidence:** the owner rechecked the original N64 and confirmed it in the 2026-10-22
  investigation. The earlier claim that hardware did not show it was withdrawn. Exact ROM region,
  revision, console model and display were not recorded; they must not be inferred from the US code analysis.
- **Expected/actual:** an animation camera should supply a viewpoint without presenting its helper mesh;
  the old camera object remains drawable after another camera is selected.
- **Established cause:** starting path 13 clears the actor's hidden bit. Subsequent camera commands
  change the active view without stopping that path, so the ordinary draw gate submits its `camera` mesh.
- **Supporting emulator/analysis evidence:** Angrylion/software-RSP observation and actor-state analysis;
  removing the camera mesh in an immutable display-list replay isolated 120 changed pixels. These
  complement the hardware report rather than replacing it.
- **Recomp decision: fixed intentionally.** The supported `AnimCamera` is hidden only at its draw
  boundary, with the original flag restored immediately. Camera simulation and legitimate props with
  the same behavior remain intact. Included in **v1.4.0**; owner accepted the reviewed sequence at 120 FPS.
- **Current local candidate:** On hides the helper at draw time. Off allows the original mesh to appear. The separate camera-cut correction remains active in both modes.
- **Limits:** not an exhaustive survey of every camera helper, ROM region or cinematic.

The separate bad-angle camera-cut interpolation was a recomp defect, not this native bug.
See the [complete investigation, failures, source and validation](../development/issues/tawfret-chief-camera-and-square.md)
and [published qualification](../releases/qualification-1.4.0.md).

### N64-003: Missing flight-transition music on NTSC (#45)

- **Symptom:** flight music is absent when leaving Walkway in the original NTSC game.
- **Hardware evidence:** on October 31 the owner explicitly rechecked this departure
  on physical NTSC N64 hardware and confirmed the absence. Console/display details
  and a separate check of each reported Vela departure were not recorded.
- **Classification:** the owner deferred a correction on November 8. On November 9
  the owner clarified that this is an original regional difference and that a bug
  in the USA release is the suspected explanation, not an established cause.
- **Regional comparison:** the owner heard music on the same departure in the
  original PAL ROM using EmuHawk. This is not a PAL hardware test. On November 9
  the owner also reported music present in JP; the JP test setup was not supplied.
- **Regional cause and remedy:** the US Walkway, Sekhmet and Goldwood Lodge departure headers select tunes 2, 21 and 23. The PAL and Japanese headers for those shots all select tune 7. In the local candidate **Fix native N64 bugs** defaults to On and selects 7 for the three matching US routes. Off restores the original selections and handoffs. All three choices were exercised in both modes in US Play. Owner listening for the current mix and further hardware checks remain open.

See the [issue history](../development/issues/flight-transition-missing-music.md)
and [regional observations](regional-differences.md).

## Confirmed in the original game code

### Graphics task can finish without waking the game thread

The November 27 USA preview froze during movement in the S.S. Anubis Brig after loading the first save. A clone-shadow task had finished while the main thread still waited for its completion. The original USA, PAL and Japanese scheduler routines can each drop that message when the display processor finishes first and the signal processor completes a task after a yield request. In the verified USA preview, **Fix native N64 bugs** On uses the game's normal completion path in that case. Off restores the original scheduler. Console frequency has not been measured. [First-save investigation](../development/issues/first-save-freeze-native-bugs-preview.md).

## Owner-reported native bugs

### N64-004: Ship boosters stay in place during Juno's departure

The owner confirmed that the boosters stay in place as the ship moves away
in the original game. The example is Juno leaving SS Anubis after rescuing
Vela. Region and hardware setup were unspecified. The two stationary blue rings come from an older, hidden ship whose engine callback still submits its cones. **Fix native N64 bugs** suppresses that actor's cones and preserves the moving ship's exhaust. Off restores the two rings. Both settings were verified at Original and 120 FPS in the USA candidate.
[Issue and related engine-cone history](../development/issues/ship-boosters-stay-in-place.md).

### N64-005 — Widescreen Start menu border

Press Start during gameplay with widescreen enabled. On Map the green grid extends beyond the metal rail. The owner identified this as an original-game bug and observed the gap on other pause pages. A PAL replay reproduced it at Goldwood. Enabling the setting extends the outer metal frame across the pause pages. The PAL Map replay verified both settings. [Investigation and validation](../development/issues/widescreen-pause-border.md)

### N64-002: Texture wash over the Goldwood starting bridge (NTSC)

- **Symptom:** the owner describes a weird texture that "washes over" the
  Goldwood starting bridge. Two supplied screenshots show the bridge deck from
  nearby views; the reported moving effect is not captured by still images alone.
- **Reported:** 2026-11-07, by the owner, who identifies this as an original-game
  bug in **NTSC**. Exact ROM revision, console/display and screenshot capture
  source were not specified. This records the native-game report without
  inferring a separate physical-N64 test from the screenshots.
- **Location/reproduction:** inspect the starting bridge in Goldwood. Exact
  movement, camera angle, timing and repeatability were not recorded.
- **Cause:** unknown; no rendering cause has been established or investigated.
- **Recomp decision: preserve; no fix requested.** The owner explicitly asked
  for documentation only. No runtime change, experiment or fix is scheduled.
- **Limits:** cosmetic report; no gameplay effect reported. PAL and JP behavior
  is unverified, not assumed to match NTSC.
- **Evidence:** both original screenshots are retained privately with hashes in
  the [issue record](../development/issues/goldwood-starting-bridge-texture-wash.md).
