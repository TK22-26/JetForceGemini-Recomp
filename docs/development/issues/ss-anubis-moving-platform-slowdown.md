# SS Anubis slowdown at one spot in the moving-platform room

The fixes in this record shipped in [v1.5.1 for Windows x64](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.1). [Publication checks and regional scope](../../releases/qualification-1.5.1.md#published-windows-package)

**Fixed in local US Play. Owner recheck and public release are pending.** On November 27 the
owner reported reproducible slowdown at one spot in the SS Anubis room with
moving platforms. The Live Map window was open and the owner reported a widescreen view. Other parts of
the room provide a nearby comparison. The capture below identifies the player's
route and measures the drop in both game updates and presented frames.

The manual Play session prepared that day used a copied USA Brig checkpoint
with a custom 120 FPS cap and VSync off. The owner
reported a localized performance problem and did not report a progression
blocker. The measurements below identify the Modern shoulder camera as the source.

Mark the player's position and view and repeat
the same approach with the map open in widescreen. Compare frame times
at that spot and just outside it. Repeat the same pass with the map closed,
then compare widescreen with 4:3 while holding the map state fixed. Record game
update and presentation intervals separately to distinguish slowed game motion
from uneven frame delivery.

## November 27 camera investigation

The modern shoulder camera repeated the original scenery collision routine while
searching for a clear camera position. In the owner's 132–140 s sample the
median was 12 additional queries and 69.86 ms in that part of the camera
update. The 156–164 s control had zero additional queries. A second USA Play
session repeated all 12 Live Map warps, reached room 39 and also triggered the
search. The main game update paid emulated CPU time for these extra presentation
queries at every obstructed position.

The candidate runs supplemental queries on a private snapshot using the selected
ROM's collision routines. The first game query still runs on the guest clock.
The private probe uses the same 16 original regional collision functions, including moving-model intersections when loaded. The snapshot owns its RAM and CPU temporaries. If a query cannot be evaluated there, the game executes the original path. The camera keeps its existing collision search and the renderer keeps its six-retrace cutoff. This repair applies with either native-bug preference. [Regional extraction](../../../scripts/build/prepare_camera_probe.py) and [snapshot execution](../../../src/boot/native_camera_probe.c).

With the copied Brig checkpoint and input sequence, a shorter route enters the docking sequence and takes the native exits 35 → 37 → 40 → 39. Both builds reached the affected X/Z band facing yaw 0x8000. The old build measured 8.34 updates and 14.06 presented frames/s over 385 consecutive matching intervals. With native fixes Off, the candidate measured 19.23 updates and 119.40 presented frames/s over 712 intervals. Median camera work fell from 65.37 ms to 1.10 ms with a median of 12 probes in both runs. The repaired probes consumed zero emulated CPU counts. The original owner capture below supplies the separate severe 7.48 FPS window. A candidate with the default setting also sustained 119.73 presented frames/s there.

Two initial full-route candidate replays stopped at the room 26 area-clear prompt when the copied button sequence no longer aligned. Those runs provide no room 39 result. The docking fixture preserves the room entrance, real exits, Modern camera, exact copied profile and Live Map export. The initial automated timing runs consumed that export without rendering a separate map window. Private evidence is under original-bugs-and-anubis39-20261127. The observed cost came from charging the emulated clock for extra camera checks introduced by the PC controls. Camera collision and game cadence should be tested together when adding more such queries.

A release rebuild also isolates the recompiler's odd floating-point register alias in the copied CPU context. The regional probe bodies compile from all three original instruction streams and reject out-of-range memory accesses in both floating-point register layouts. The final US executable repeated the owner-profile fixture with Off, yielding 19.17 updates and 119.21 presented frames/s across 658 affected intervals. At four exact focus positions shared by both builds the same query count yielded the same camera distance and constraint status. At the most frequent position both selected 159.1669 after 12 probes.

### Widescreen and the separate Live Map window

A second matched pair used the original game's widescreen option and the real launcher Live Map window on an isolated desktop. The only changes to each test save were the screen-option bit and its checksum. Both final RAM captures had the wide bit set. The map viewer published 481 and 498 distinct room 39 models respectively while the game ran. Both runs used the same copied Brig save, Modern shoulder camera, door route and 120 FPS target. The patched run had **Fix native N64 bugs** set to Off.

| Affected area in room 39 | Matched intervals | Game updates/s | Presented frames/s | Median extra camera time |
| --- | ---: | ---: | ---: | ---: |
| Previous USA preview | 370 | 8.43 | 14.94 | 65.71 ms |
| Final USA preview | 458 | 18.11 | 119.54 | 1.07 ms |

The final build retained the median of 12 probes. Its median source interval fell from 7 to 3 retraces. The original capture and automated passes measure this specific room and camera direction. The final private USA runtime SHA-256 is 91395503ac511b90ed6a8d9dfed8068b99f39558568392bad713858fe7cb03ca. Both actual map windows and game processes exited normally.

## November 27 owner capture

At the owner's request, the USA launcher started a manual diagnostics session
with a fresh copy of the Brig checkpoint and the Live Map open. The runtime
SHA-256 is `128754d7e2db27d38db27f3eb64136abf9bbcf50fe9b8a386abd8aa3f29d42b5`.
The profile uses Custom 120 FPS, VSync off, and frame logging with the overlay
hidden. The final original-game display flags word was 0x900000e9. Its widescreen preference bit (0x40000000) was clear in the owner capture and in the initial matched replays. The gameplay timeline, compact game timing and presented-frame CSV
all contained data during play. The owner reported widescreen enabled.

Private capture root: `D:/JFG-private/anubis-owner-capture-20261127-131235-219`.
The diagnostics session began at 13:12:37 UTC. The session manifest identifies
the support and live map directories. Frame CSVs are under `profile/performance`.
The game and Live Map closed normally. The final RAM snapshot and logs are
present in private storage.

## Measured slowdown in room 39

The player entered from room 40 about 116 seconds into the gameplay trace.
The slowdown recurred around Z 2600–2700. Moving back to approximately
(−774, −64, 2350) restored high-refresh output in the same room. The camera yaw
in the sampled passes and stationary comparison was 0x8000. These coordinates
describe the recorded route. The full extent of the affected area is unknown.

| Elapsed gameplay time | Video retraces sampled | Game updates/s | Presented frames/s | Median frame interval |
| --- | --- | ---: | ---: | ---: |
| 118–126 s, first slow pass | 6994–7462 | 8.05 | 8.05 | 119.61 ms |
| 132–140 s, repeated pass | 7830–8302 | 7.48 | 7.48 | 134.09 ms |
| 148–152 s, another pass | 8784–9019 | 7.64 | 7.65 | 133.65 ms |
| 156–164 s, standing clear | 9265–9740 | 18.89 | 119.75 | 8.33 ms |

Rates use the first and last complete update in each time window and the
present-return records within its retrace range. The frame logger recorded
zero queue drops in these windows. At 132–140 seconds it recorded 60 updates
and 60 outputs. The longest present interval was 178.67 ms. The nearby control
recorded 151 updates and 959 outputs. The emulated video clock advanced about
59.8 retraces per real second in both windows.

The median main update recorded 3.13 million guest instructions on the
repeated slow pass, versus 1.64 million nearby. The game's video delta stayed
at three even as most updates on that pass took eight retraces. The main-update totals alone could not attribute the work. The camera measurements above do.

The renderer treats gaps longer than six retraces as discontinuous. From
room entry through the owner's completion message, all 243 measured gaps of
seven or more retraces reported no usable source interval. All 566 gaps of
three through six retained one. The 120 FPS target stayed selected. Each of
the 60 outputs in the repeated slow window had one frame per game update.
[Continuity limit](../../../include/jfg/renderer/presentation_cadence.hpp)
and [history check](../../../include/jfg/renderer/interpolation_history.hpp).

The Live Map was open during both sections. This run did not vary map state
or aspect ratio or compare original hardware. The first automated comparisons reproduced high-refresh output under the captured in-game display preference. The camera timing identifies the extra work independently of variations in window shape.

An earlier SS Anubis ledge test recorded an intermittent stutter that did
not recur on its repeat run. Its location relative to the moving platforms
is unknown. [Earlier ledge report](tawfret-lighting-preview-stutter.md).
