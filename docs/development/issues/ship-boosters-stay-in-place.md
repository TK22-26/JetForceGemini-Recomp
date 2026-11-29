# Ship boosters stay in place during Juno's SS Anubis departure

The fixes in this record shipped in [v1.5.1 for Windows x64](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.1). [Publication checks and regional scope](../../releases/qualification-1.5.1.md#published-windows-package)

**Fixed and verified in local US Play. Owner review of the candidate and public release are pending.** On November 27 the owner confirmed an original-game visual bug.
During Juno's departure after rescuing Vela, the ship travels away while its
boosters stay where they were. The owner also recalls it in other cinematics.
The reported example is cosmetic. The original ROM region, capture setup and
other affected shots have yet to be identified.

## Finding the shot

Play through Vela's rescue as Juno, then watch his departure from SS Anubis.
The earlier campaign review identified this departure as **Cargo Leaving Seq,
room 341, group 1**. Group 0 uses the same room for the Walkway route. The
six shots of Vela's rescue also have their own identifiers. The earlier
departure review covered hangar doors and skipping.
[Campaign departure record](optional-cutscene-skipping.md#2026-10-20-preview8-follow-up-vela-input-and-juno-departure)
and [scene inventory](../cutscene-skip-review.csv).

## Owner screenshot, November 27

The supplied 945 × 470 frame shows an orange object toward the upper left and
two blue-white glows above the central hangar door. These are landmarks for
matching the shot. The owner observed the boosters staying in place as the
ship moved. The owner identified the stationary effect as the two blue rings above the door, to the right of the ship.

Private reference: `D:/JFG-private/juno-departure-boosters-20261127/owner-departure.png`.
SHA-256: `210f54ba3a293f205bb79be1eb1b02f197b2362e665c2326f41969b95d593841`.

## Related Git history

Commit `d98d7fc` identified animated ships' engine cones and their attachment
bones for high-refresh rendering. The renderer tracks two alternating vertex
buffers and handles a cone's first appearance between game updates. The recorded
US ship observations cover scenes 365, 93, 15 and 102. They establish an
interpolation fix. That commit did not address the duplicate draw on successive original game frames in 341/1.
[Flight investigation](cutscene-camera-cadence.md#ship-provenance-cause-and-candidate)
and [renderer tests](../../../tests/renderer/semantic_presentation_tests.cpp).

## Cause, correction and verification

Cargo Leaving Seq hands the departing hull from one animated ship actor to another. The first actor stays near the door and its hidden flag is set. Its separate engine draw callback in original module 73 still emits both cones. The second, visible actor already carries its own exhaust. This produces the two stationary blue rings the owner identified.

With **Fix native N64 bugs** on, the supported hidden ship presents an empty cone list for that callback. The original callback still performs its display-list cleanup and the list is restored on return. The moving ship keeps its two cones. Off restores the original hidden-actor draw. The callback's original instructions and layout were checked in the USA, PAL and Japanese ROMs. [Draw guard](../../../include/jfg/renderer/hidden_ship_thrusters.hpp).

Four real US Play sessions compared the same departure with both settings at Original and 120 FPS. Each cone on the visible ship appeared in both alternating display lists in every run. Each cone on the hidden ship appeared in both lists with Off and neither list with On. Frames retained from the same part of the shot show the two rings above the hangar disappear. Other cinematics and non-US Play were outside these captures. When an effect appears detached, check whether a hidden actor still draws it after handing off the visible hull.

Private evidence is under original-bugs-and-anubis39-20261127, including paired images, final RDRAM, regional callback inspection and the ship-result report.

## Initial investigation plan

Compare consecutive original game frames across the departure. Identify which
draw produces the stationary effect and compare its position to the same
engine on the moving ship. The animated ship's cone is one candidate. The
visible booster could also be a separately drawn effect.

Under **Fix original game bugs**, On should keep each affected booster at its
engine as the ship moves and turns. Off should reproduce the original
separation. Check both at Original FPS and 120 FPS, using an unaffected
departure as a control for the existing interpolation. Extend the correction
to other scenes once the same attachment fault is demonstrated there. The
November 27 review located the scene, opened manual Play with a copied
USA Brig checkpoint and retained the owner's screenshot. Draw identification and paired local validation followed, as recorded above.
