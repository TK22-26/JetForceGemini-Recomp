# GH-048: [Playtest] In high framerates flying enemies move faster

Status: open. On November 20 the owner shot down all three Swamp drones on the local device-clock build in ordinary NTSC-U Play at 120 FPS. All 42 vertical positions and velocities in each fall matched the physical N64 samples exactly. The PC game clock measured 2.761 to 2.763 seconds to contact, within the console range of 2.734 to 2.807 seconds. The older PC build took 63 updates and averaged 2.071 seconds.

The PC took 3.044 to 3.247 seconds of real time during these falls. The owner reported noticeable lag. The recording ended with 40 audio underruns over 119.4 seconds. Real-time pacing, remaining graphics timing differences and release qualification are open. The investigation below retains earlier build results. [Original timing investigation](original-mode-simulation-parity.md)

On November 21, eight paired replays finished with zero audio underruns or overruns. At a 120 FPS target the median Swamp fall took 3.833 seconds on the local launcher and 3.863 on the bounded-worker candidate. Both reproduced the 42 console movement samples. [Paired Swamp and Bog timing](#paired-swamp-and-bog-timing)

The later native graphics and CPU builds matched recorded console movement in Swamp, Bog and Goldwood. Host frame rate, game update rate and real elapsed time are reported separately in the [native execution comparisons](#recompiled-cpu-instruction-fetches).

Source: [[Playtest] In high framerates flying enemies move faster](https://github.com/TK22-26/JetForceGemini-Recomp/issues/48). Evidence snapshot retained privately in D:/JFG-private/remaining-gh-issues-20261027/github-issues.json.

## Goldwood comparison, November 19

On the original US console, room 92 returned from the game’s frame-sync
routine 19.94 times per second during the owner’s 9.58-second traversal.
A normal Play replay from a copied Goldwood checkpoint in the same room
measured 29.90 returns per second in Original and 29.46 at 120 FPS.
The earlier console recording contains no positions or controller input.
These observations extend the update-cadence discrepancy to Goldwood.
The later first-door run below measures Juno’s steady movement. Individual Goldwood enemy trajectories remain unmeasured.

A new USB recording profile samples the primary player, position, stick,
buttons and pause state at each gameplay sync return, alongside cumulative
graphics and audio task ticks, graphics submissions and DP callbacks. An
original-game emulator run loaded the dedicated Goldwood save, recorded
154 intact samples with 81 distinct positions and exercised two stick states.
The separate diagnostic ROM and save passed byte-for-byte SummerCart SD
readback. See the [Original timing investigation](original-mode-simulation-parity.md)
for the four-room comparison and limits. The gameplay fix remains open.

### Live Goldwood first-door capture

The first USB receiver timed out with an unchanged buffer. A later read from
the running cartridge recovered 48 samples with Juno already stationary.
Attaching to that boot captured the owner’s next approach and passage from
room 47 into room 48. All 1,953 player/scheduler rows and 1,953 frame rows
matched the raw USB snapshots. The receiver reported zero missing sequences,
cartridge drops or USB errors after attachment.

Room 47 recorded 1,058 consecutive three-retrace intervals, averaging 19.94
updates per second. Juno held the same stick value (−1, 75) through 37
samples in the open stretch. He travelled 364.49 horizontal world units
in the first 1.5 seconds. In room 48, the primary player remained at the
entrance with neutral controls for 44.91 seconds. This trace supplies player
and scheduler measurements. Individual drone trajectories require actor
telemetry. [Measurement data](../../evidence/goldwood-door-motion-20261119.json)

Replaying the complete room-47 input from the available PC checkpoint
started Juno about 248 horizontal units from the N64 starting position.
Both PC runs stayed in room 47. During the stick hold they travelled only
about 42 units in 1.5 seconds on that different path. The open-stretch
comparison uses steering before the measured hold to line up Juno’s route.

#### Matched steady running

Both PC modes used the same starting save and controller replay. The approach steering aligned Juno with the measured outdoor stretch. The controller held the same raw stick (−1, 75) with all buttons released throughout the comparison window. The table uses horizontal distance travelled over 1.5 seconds of elapsed time.

| Platform | Updates/s during hold | Horizontal units per update | Horizontal distance in 1.5 s |
| --- | ---: | ---: | ---: |
| N64 | 19.94 | 12.185 | 364.49 |
| Recomp Original | 29.91 | 8.125 | 364.49 |
| Recomp 120 FPS | 29.91 | 8.125 | 364.60 |

The two PC paths stayed within 5.97 horizontal units of the console path at the 31 comparison times, sampled 50 ms apart. The largest difference in distance travelled was 0.032%. The game’s video delta was three throughout the console hold and two throughout both PC holds. Juno covered about 4.06 horizontal units per retrace on all three runs. This establishes ordinary steady running for Juno on this stretch. The per-call enemy motion in Swamp remains separately verified.

On this hold, the final graphics completion handler ran a median 42.16 ms after the previous sync return on N64 and 17.96 ms on the Original recomp. These are scheduler callback times, measured with Count on console and the steady host clock on PC. They provide another workload for validating a permanent timing model.

The first PC destination fixture resumed in room 47. The corrected fixture loaded room 48 and reproduced Juno’s neutral entrance position within 0.06 world units. The stationary window averaged 19.88 updates per second on N64 and 29.91 on the recomp. Across 1202 stationary PC intervals, the median time from the previous sync return to the final graphics completion handler was 8.23 ms, compared with 42.27 ms on the console.

## Physical measurement request, November 18

The verified SummerCart v4 run recorded 1,932 consecutive gameplay samples
in rooms 365, 93, 92 and 47. Its CSV includes the N64 Count timestamp, VI
retrace count and game-loop sequence. It contains no enemy identity, position,
velocity or damage/death event. Room 125 appeared in the seeded emulator
qualification. The physical trace does not measure a DragGalaxian in that
encounter. See the [physical capture report](original-mode-simulation-parity.md#physical-v4-gameplay-timing-november-18).

For the Swamp track comparison, match each flyer by spawn and lifetime on
the N64 and recomp. Record the raw clock, retrace and simulation update at
each directly observed event. Pair movement samples with position, velocity
and the timestep supplied to the update. Keep first damage, death entry,
impact and removal distinct. If an event can only be inferred between
samples, report the interval that bounds it. A missing sample or an actor
slot reused after despawn must not produce a spurious duration.

### Instrumented Swamp build and collection

The NTSC-U diagnostic writes a separate row for the SquaddieControl update,
the player's shot callback, the passes-away request, the fall-animation call
from the death branch, the positive collision query on that branch, and each
remove or first free request. A row carries the actor, control pointer, asset,
room, species, raw position and velocity words, signed health when available,
VI and stage counters. Update rows include the original timestep. The targets
are DragGalaxian and Galaxian5. A callback alone cannot identify a lethal shot.
A positive collision query identifies the game's contact decision. The first
observed health decrease and the crossing of zero have sampling bounds.

The cartridge takes the CP0 Count timestamp inside each hook at 46,875,000
ticks per second. It queues rows in Expansion Pak memory and publishes them
at a gameplay frame boundary when PI is idle. Each row has two sequence
markers and a boot tag. The USB reader retains raw snapshots, reports queue
loss and missing sequences, and rejects incomplete or stale rows. The PC
recorder timestamps matching events with the host monotonic clock and records
the modeled guest Count separately. The measurement is of the instrumented
game. In the same 240-field seeded Ares trial, the frame-only build completed
66 gameplay frame returns and the flight build completed 64. The flight
build published 168 actor events with zero queue drops. These are emulator
controls and do not establish the overhead on the console.

The installed private image has SHA-256
`d120ac94b50db6d6e7f267bb052c9b143cf24b5b640769b9517ac901e307a265`.
Both the image and its independent Swamp save were read back from the
SummerCart and verified. The instruction fixture exercised every event,
checked original continuation register values and interrupt masks, and
tested a busy PI, an overfull queue, 4 MiB memory and a missing device.
An early diagnostic build failed 64-bit register preservation. The installed
bridge explicitly saves the full registers across the O32 C call.

For another diagnostic run, arm the USB reader before turning on the console.
Pass the deployer executable, a new private capture directory and a time
limit to `scripts/diagnostics/flight_timing/capture.py`. A file named
`stop` in the capture directory ends the session after its final poll.
Choose **JFG Flight Timing** on the cart, select the first Swamp slot, and
let an enemy fly before shooting it. The PC's US diagnostic executable opens
the private TSV specified by `JFG_FLIGHT_TIMING_TRACE` and writes it when the
game exits normally. The normal release workflow has no tracing enabled.

Run `python scripts/diagnostics/flight_timing/analyze.py --cart CAPTURE_DIR
--native FLIGHT.tsv --output NEW_REPORT.json` on one encounter per source.
The reader reports sequence gaps and splits actor lifetimes at free, room,
identity or continuity changes. For flight speed it measures the distance
along a shared sequence of identical position and velocity samples. It
rejects ambiguous cross-run matches. With the same starting checkpoint and
encounter order, the optional `--same-checkpoint` flag also uses the encounter
number and first-update stage offset. This distinguishes identical flyers
spawned seven game updates apart. A paired duration difference requires
equal position, velocity and health at both endpoints. Durations name both
observed endpoints.
Missing endpoints leave the corresponding timing unmeasured.

The private NTSC-U native build also completed two muted, 100-second normal
Play runs from the same Swamp checkpoint. Original output recorded 3,711
updates and three free requests. At 120 FPS it recorded 4,218 updates and
three free requests. Neither trace has a sequence gap. The three actor slots
were reused after freeing. Those runs verify the PC reader and lifetime
boundaries. Neither contains a recorded shot or fall, and different event
totals during startup cannot measure a flight speed difference.

The streamed Ares control produced 807 consecutive actor records. All three
flyers had identical starting position, velocity, asset and health. Their
first update came at encounter stages 0, 7 and 14. The first 30 update
intervals from each of those starts gave the following elapsed times. The
Ares column is an emulator measurement of the instrumented ROM. The PC
columns use host monotonic time from two separate normal Play sessions.

| First-update stage offset | Ares (s) | PC Original (s) | PC 120 FPS (s) |
| ---: | ---: | ---: | ---: |
| 0 | 1.569735 | 1.000902 | 1.034538 |
| 7 | 1.654930 | 0.995890 | 1.028325 |
| 14 | 1.774018 | 1.000429 | 0.992950 |


The recorded timesteps and subsequent positions diverge between the emulator
and PC. These windows quantify update cadence from a common starting state.
They do not supply a hardware timing correction or a natural shot-to-impact
duration. The comparison output also retains the measured distance and
elapsed units for each trajectory.

The controlled native death-path test used the existing Instant kill mod in
a private profile. The final US bundle recorded 732 consecutive events with
357 fall updates, two positive contact decisions, six removal calls and
six first free requests. Two fall-to-contact spans measured 2.103709 and
2.137199 seconds on this PC. The other four lifetimes ended without that
positive contact event. The sparse collision-overlay actor pointer needed
its own checked lookup in the PC logger. The intact gameplay test exercises
that lookup. These controlled deaths verify event classification. The next
physical observation is a player-fired shot in Swamp.

### Physical Swamp drone run, November 18

The owner completed the NTSC-U SummerCart run. The host retained 6,426 actor events in room(s) 125, with 0 sequence gaps, 0 target-queue drops and 0 USB read errors. The raw CSV and its digest are retained privately. The clocks measure the instrumented game.

Observed event totals were 6,247 update, 24 free request, 14 shot, 126 fall update, 3 contact, 12 remove.

The first encounter used the copied room 125 checkpoint and matching first-update stage offsets. Each row measures equal numbers of update intervals beginning at a common spawn state. Each game subsequently followed its own recorded positions and timesteps.

| First hardware row | Update intervals | N64 Count ticks | N64 seconds | PC Original seconds | PC 120 FPS seconds |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 30 | 94,195,681 | 2.009508 | 1.000902 | 1.034538 |
| 8 | 30 | 93,889,340 | 2.002973 | 0.995890 | 1.028325 |
| 22 | 30 | 94,161,023 | 2.008768 | 1.000429 | 0.992950 |

Last observed shot callback to first fall update was measured for 3 actor lifetime(s), ranging from 0.015082 to 0.020225 seconds.

First fall update to first positive contact was measured for 3 actor lifetime(s), ranging from 2.734189 to 2.807152 seconds.

First fall update to first free request was measured for 3 actor lifetime(s), ranging from 2.782051 to 2.850713 seconds.

A free request is a cleanup event. A shot callback by itself does not establish lethal damage. The automated PC controls contained no natural shot-to-contact pair. The owner also reported a [black lower third on the physical display](summercart-black-lower-third.md).

### Owner's manual 120 FPS comparison, November 18

The owner played the same NTSC-U Swamp checkpoint on the instrumented recomp and shot down three DragGalaxian drones. The game exited normally and saved 3,558 consecutive events in room 125. These included 12 shot callbacks, 189 fall updates and three positive contacts. The trace stayed within its size limit.

| Measurement | Physical N64 | Recomp at 120 FPS |
| --- | ---: | ---: |
| First fall update to positive contact, three observed durations (s), sorted within each run | 2.734189, 2.739053, 2.807152 | 2.069633, 2.070456, 2.073834 |
| Simulation updates elapsed between those events, each fall | 41 | 62 |
| First 30 flight update intervals, three flyers matched by checkpoint and spawn stage (s) | 2.003–2.010 | 1.016–1.035 |

Mean observed fall time was 2.760 s on hardware and 2.071 s on PC, approximately 25% shorter on PC. The flight windows match the initial states of the three flyers. The manual shots came in different actor lifetimes across the two runs. Their recorded falls provide encounter-level measurements without a one-to-one match at the instant of the shot. These results establish a timing target for this encounter. An appropriate change to the simulation remains open. The private PC trace has SHA-256 `c24148ec7726024c55b22d0e564678eb40905dd7afd7dd536b4d7035186e3d1e`.

### Ground ZombieAnt and broader speed impression

During the manual comparison the owner also reported that gameplay more generally felt faster, including ground zombie ants. The flight diagnostic selects DragGalaxian and Galaxian5, so these hardware and PC traces provide no ZombieAnt movement samples. The historical [Swamp bog control](#october-27-investigation-progress) recorded similar ground-enemy movement in the recomp's Original and 120 FPS modes. A physical ZombieAnt baseline remains open.

Room 118 (Swamp bog) is a documented ground-ant encounter for a follow-up. From the same checkpoint on both platforms, record stage cadence alongside a specific ant's movement updates, supplied timestep and positions over the same behavior. This allows a comparison of both how often the game updates the ant and how far it moves per update. The broader speed impression is an owner observation pending that comparison.

The November 18 ground logger samples actual SquaddieControl and controlPlayer
entry, their supplied timestep, position and velocity, stick, buttons, stage
and clock. A private US save was verified through normal Play in room 118 with
Juno and two ZombieAnt actors. Updating the menu room alone had loaded room
125. Updating Juno's packed resume checkpoint and the original slot checksum
reached room 118. A real-game emulator run decoded 260 consecutive actor rows,
while the separate cartridge-instruction test exercised both original entry
continuations. Emulator time is excluded from the physical baseline.

The cartridge received matched actor-logging and frame-only images with
identical copied saves. USB readback verified all four files. The frame-only
run provides a control for the additional actor logger's cost. The broader
speed observation still requires comparable physical and native behavior.
Private evidence: ground-ant-player-20261118-launch2/qualified.json,
wire.json and installed.json.

In the retained stationary PC runs, Original recorded 5,841 actor events and
120 FPS recorded 6,336. Both reached the same two ants at initial positions
(976, -452, 1021) and (730, -483, 5). In the first 30 neutral-stick update
intervals for each ant, the two Original rates were 30.10 and 30.01 per
second, compared with 29.51 and 29.74 at 120 FPS. Juno's horizontal position
held steady in both windows. These rates use the monotonic host clock. They
measure the PC behavior at this checkpoint; the console comparison requires
physical USB events and the frame-only control.

In two further normal Play runs the replay supplied a forward stick for 90
controller polls. In the first 30 consecutive held-input intervals, Juno's
horizontal speed was 171.57 world units per second in Original and 171.70
at 120 FPS. His first neutral window measured zero on both. The first replay
placed the movement beyond the available controller polls and contributed
stationary observations only.

### Swamp bog ground-ant update cause, November 18

The grounded ZombieAnt callback advances the two sampled actors once per
game update. An isolated execution of the original US SquaddieControl
routine started each trial from the same room 118 memory snapshot. Passing
1, 2, 3 or 4 as the timestep produced identical final position and velocity
on each actor. All 19 writes to their position and velocity fields matched
between timestep 2 and timestep 4. Two calls at timestep 2 produced a
different position from one call at timestep 4, despite equal elapsed VIs.
The reached movement helper multiplies velocity by 0.97 and passes the
result to objMoveXYZ each time it runs. The test covers these two initial
actor states. A preliminary full instruction trace interfered with execution
in the fixture and was discarded. The completed trials observed actor
memory writes and required return to the original caller.

In ordinary native Play, disabling the optional frame-recovery shortcut
and flight adapter still gave 160 stage intervals in 5.338 s (319 retraces).
Enabling the diagnostic reference guest clock gave 7.966 s (476 retraces).
The physical frame-only run took 10.714 s over the same number of intervals.
These tests localize the early ground-ant speed error to how often the
simulation runs. The relative contributions of CPU work, device completion
and retrace waiting are under measurement. The existing player and flying
enemy results cover different movement routines. No speed coefficient was
changed. Private evidence is in ground-cadence-cause-20261118,
including timestep-intervention.json and both clock intervention traces.

### Hardware-timed replay of the ants and Juno

When the recomp used the console's recorded final graphics-completion times,
both ground ants reached update 30 in about two seconds of game time in
both Original and 120 FPS modes. The two recomp tracks retained 449 and 479
consecutive bit-identical position and velocity samples from the physical
actor recording. The ordinary host-clock recomp also reproduced four
retraces per update in real time when just this notification was delayed.
This isolates the early bog speed difference to simulation scheduling.

A separate 120 FPS diagnostic replay fed Juno the same stick and button
values at each of 650 consecutive game updates. From the first strong
forward input, the console covered 665.94 horizontal world units in
three seconds and the replay covered 666.57 in emulated time. During
the third second alone the distances were 243.11 and 243.54. The original
Juno movement code supplied both results. The traces support this specific
input and checkpoint. Ordinary Play with the recorded notification alone
covered 666.34 units in three seconds of wall time. On the full input
sequence, Juno's position differed by 12.2 units at sample 650. His
update callbacks fell the same number of retraces apart on 149 of the
first 160 intervals across the two boots. A preliminary replay delivered
each input twice and was excluded from the comparison.

The [scheduler experiment](original-mode-simulation-parity.md#replaying-console-graphics-completion-in-the-recomp)
gives the four-way timing breakdown, the independent drone control and
the remaining device-model discrepancy. A production fix for #48 remains open.

### Physical Swamp bog result, November 18

The owner played the US Swamp bog save on the N64 with Juno and both ground
ZombieAnt actors present. USB captured all 4,160 actor entries. Both frame
streams started at sequence 1 and were consecutive through power-off or
recorder stop. The actor run produced 1,390 frame records and the frame-only
control produced 847. The receiver reported zero USB errors and zero dropped
actor rows.

The first 160 stage intervals took 10.714566 seconds with actor logging and
10.714153 seconds with frame-only logging. Both runs had 159 four-retrace
intervals and one five-retrace interval. The extra logging contributed no
measurable change in retrace cadence in this window. Both images retain the
base frame recorder. Physical elapsed time uses the 46.875 MHz N64 Count
clock. Recomp elapsed time uses the host monotonic clock.

| Ground ant, identified by spawn (x, z) | N64 time for 30 updates | Original time | 120 FPS time | Consecutive matching position and velocity samples from spawn |
|---|---:|---:|---:|---:|
| (976, 1021) | 2.03061 s | 1.00102 s | 1.01502 s | 449 |
| (730, 5) | 2.00588 s | 0.99460 s | 1.01046 s | 479 |

Each matching sample agrees on all six raw position and velocity words across
the N64 and both recomp modes. Juno's stick was neutral throughout the first
90 samples used for the stationary comparison. The same 30 ant updates covered
6.25304 and 8.83576 horizontal world units, respectively, on all three runs.
The caller generally supplied a timestep of four on the N64 and two on the
recomp. The recomp advanced these same early ground-ant trajectories about
twice as fast in wall time, including at Original FPS. This extends the
observed timing difference to ground enemies in this encounter. Its behavior
across other rooms and enemy states remains open.

The owner began the forward run roughly 30 seconds after spawn. Two more
muted PC runs replayed the console's stick values against elapsed time at
30 controller polls per second. The 56 consecutive held-stick samples in the
hardware trace appeared in exactly the same order on both recomp runs, with
each value repeated across two PC updates. All observed buttons were clear.

| Juno's horizontal path after first sustained forward input | Physical N64 | Recomp Original | Recomp 120 FPS |
|---|---:|---:|---:|
| Distance during first second, world units | 182.75 | 139.20 | 165.29 |
| Distance during first three seconds, world units | 665.94 | 591.81 | 633.96 |
| Distance during third second only, world units | 243.11 | 241.38 | 242.15 |

Distances sum the horizontal movement between adjacent entry samples. Each
window starts at the first strong forward sample on that platform. Its end
is interpolated between adjacent clocked samples. The starting positions
differed by approximately 0.44 horizontal world units. Juno covered less
ground early on both PC runs, and his third-second distance was within 1%
of the physical run in both modes. This single traversal measures a different
result from the two ground ants. It does not establish why Juno's early-run
distances differed.

Private evidence in ground-ant-player-20261118-launch2 includes
hardware/result.json, final-ground-ants.json, final-ground-player.json,
actor-and-input-alignment.json and the matching native traces. The [Original-mode timing investigation](original-mode-simulation-parity.md)
tracks the simulation clock.

## Reported symptoms and reproduction

### Problem type

Gameplay or progression

### Launcher and game build

1.4.0 Release build

### Windows version, GPU, and input device

Windows 10, GTX 1080, XBOX Controller

### What happened and how to reproduce it

In high framerates flying enemies move faster which makes them sometimes hard to hit depending on the type, they also crash faster when shot down.

### How often does it happen?

Every attempt

### Support ZIP and additional details

Best example in the second level of the Swamp world at the beginning with the tree platforms and lake.

## Scope and evidence

Local owner-authorized batch: compare simulation speed at Original and high output. Preserve existing approved fixes, user profiles and ROMs. No GitHub posting or issue changes. A reported symptom is not yet a confirmed cause. Attempts, results, final remedy and verification limits will be recorded here.

## October 27 investigation progress

Normal Play at Original and 120 FPS was compared with the same copied profile and input route through Swamp Landing Play (158) to Swamp bog (118). This first route contains ground ZombieAnt actors, not the reported flying encounter. Simulation rates are approximately 29.8 updates/second in both modes. One enemy's travelled path was 4,892.77 versus 4,892.57 world units over comparable 113–114 second intervals. This rules out a global fourfold simulation-rate increase in that control case; it does not resolve the flying-enemy report.

The names and native exit destinations are being used to locate the intended lake/tree-platform encounter. A dead-end trip to room115 (Swamp) also contained only ground enemies. No speculative speed multiplier is applied. Private evidence: tawfret-ground-control-047.json and route captures.

## Actual flying-enemy comparison

The native exit route reached Swamp track (125), with three live DragGalaxian actors. With the same copied profile and input, Original and 120 FPS both simulate approximately 30 updates per second. One flying actor travelled at 108.04 versus 107.92 world units per second over comparable 25-second windows. The other actors also showed no high-refresh speed multiplier; small sampled path differences include spawn-phase and AI timing differences.

A separate paired run used the existing Instant kill mod to set enemy health to zero and let the original death logic run. This is a controlled native death-path comparison, not a recorded weapon hit. All three falling trajectories matched exactly at every corresponding native update (43, 40 and 33 samples). Their observed durations were 1.4042/1.4048, 1.3039/1.3027 and 1.0703/1.0693 seconds, respectively. Output refresh does not alter those motion samples or duration in this case.

Private evidence: flying-speed-057.json, flying-death-063.json, flying-death-summary-063.json and the paired normal-Play route captures. All runs close cleanly. No gameplay speed adjustment is justified by these results, so none was added. The reported v1.4.0/GTX1080 symptom has not been reproduced on the current candidate and this host; exact reporter-route/hardware verification remains open. The evidence does not prove every flying enemy, all performance conditions, or the reporter's exact room.

## Original-ROM comparison in progress

The October 27 follow-up now includes actual EmuHawk/Angrylion with the pinned
US ROM, the same logical copied Flash checkpoint, and its recorded controller
poll path replayed by the candidate. Room 125 and all three DragGalaxian
identities and spawn positions match. This controls the prior route difference.

The original-ROM encounter produces roughly 19 actor updates per guest second,
versus roughly 30 for both recomp output modes. The first enemy crosses from
spawn height to Y > -200 after 60 original-ROM VI retraces versus 44 in recomp
Original (22 versus 21 observed updates). This is new evidence of a difference
from the original emulator baseline; the earlier Original/120 pair alone did
not establish N64 speed parity. Enemy paths, timings and native delta handling
are being separated before assigning a cause or applying a speed change.

No arbitrary enemy multiplier or global simulation change has been introduced.
Private evidence: emuhawk-sanitization-20261027/matched-flight-011.json and its
original-ROM/native captures. Emulator wall speed is not used as game speed.

## Original-ROM death/timestep qualification

The first controlled dead DragGalaxian matches the recomp at all 43 common
position samples, with zero XYZ difference. The same samples span 133 guest VI
retraces in EmuHawk and 84 in both recomp output modes (about 2.22 versus 1.40
guest seconds). This is a difference in simulation cadence, not an interpolation
speed multiplier. The separate original-ROM live encounter passes timestep
arguments of 2, 3 or 4 to controlPlayer, predominantly 3; the matched recomp
probe passes 2 throughout its bounded sample.

Source review agrees with the measured death curve: the native SquaddieControl
death branch at overlay offset 0x11E34 damps horizontal velocity and subtracts
a fixed 1.0 from vertical velocity once per update. That branch does not scale
this acceleration by elapsed retraces. Running this legacy update more often
therefore completes the fall sooner in real/guest time. The original game also
has timestep-scaled paths; a blanket speed factor would change unrelated AI and
movement and is not justified by one encounter. No speed adjustment was added.

This qualifies the first actor's controlled death, not all flight AI, all
performance conditions, physical N64 timing, or a natural weapon hit. The
reporter's broader concern remains open. Prior Original/120 agreement must not
be described as original-ROM timing parity.

Private evidence: flight-timing-conclusion-022.json, native-timestep-021,
emuhawk-death-014 and emuhawk-screenfx-0-018/timesteps.tsv under the follow-up
root. The first timestep probe misspelled its retrace-hash environment variable
and failed setup; the corrected probe completed cleanly. Probe dumps are used
for timestep arguments, not host-performance measurement.

## Owner-approved original-ROM timing rerun

On October 27 the owner approved three additional hours and clarified that
EmuHawk should be rerun. The same production investigation/root/counters are
preserved. New checks repeat neutral flight and controlled deaths, then remove
the execution breakpoint from a flight run to test whether instrumentation
changes guest cadence. Capture guest VI intervals, actual timestep arguments,
actor position and velocity; do not use emulator host wall time as game time.
No speed change is justified merely by a lower original frame rate. Results
pending; private evidence root: flying-timing-rerun-20261027.

## Completed repeatability and full flight comparison

The owner-approved rerun completed five actual original-ROM runs: two neutral
flight repetitions, a third flight run with the execution breakpoint removed
before the first enemy update, and two controlled death repetitions. All three
flight captures have exactly identical per-VI positions, velocities and health
for all three DragGalaxians. Both death captures also match exactly. Removing
the execution probe does not change any observed guest timing or motion.
EmuHawk host wall duration varies; it is not the timing denominator.

Three new native Play runs replay the same original controller-poll route and
logical copied Flash: Original output, 120 FPS, and a repeated Original run.
The warm Original and 120 FPS runs both advance the live enemies at exactly
30 position updates per guest second in the measured steady window. They match
all 2,446 common position/velocity samples. The first Original run includes
extra guest retraces between some updates; its motion sequence still matches.
That one-run delay is recorded, not treated as an output-rate speed multiplier.

Crucially, original-ROM and recomp also match **all 1,410 common live-flight
position and velocity samples** (477, 470 and 463 by actor), with zero numerical
difference. The original encounter spreads them over more guest retraces:

| Actor, spawn order | Common live samples | Original-ROM VI span | Recomp 120 FPS VI span |
| --- | ---: | ---: | ---: |
| First | 477 | 1,511 | 958 |
| Second | 470 | 1,493 | 942 |
| Third | 463 | 1,472 | 927 |

These are spans between corresponding observed samples, not full lifetimes.
Nominally 60 VI retraces equal one guest second. The original steady window is
about 18.6 position updates per guest second. Its controlPlayer timestep counts
over the full capture are 7 calls with 2, 384 with 3, and 86 with 4.
Every observed live position change in the compared windows equals the previous
position plus the current stored velocity, with exact single-precision rounding;
there is no additional elapsed-VI factor at that integration step.

Both new controlled death runs match the prior paired native death captures for
all three actors, with zero XYZ error over 43/38/31 common samples. Their original
VI spans are 133/125/104 versus 84/74/60 in both native output modes. Common
prefixes differ in length because removal/collision observation endpoints differ;
this does not assert identical despawn timing. Health is set to zero once at
spawn, while position, velocity, timers and AI code remain untouched. These are
controlled death-path tests, not newly recorded natural weapon hits.

### Cause, current disposition and compatibility lesson

The measured difference is real relative to this original-ROM emulator
baseline. Legacy flight integration and falling motion advance once per game
update; the recomp executes that unchanged motion sequence more frequently.
The SquaddieControl death acceleration remains a fixed 1.0 per update, and its
movement helper passes actor velocity directly to movement/collision handling.
There is no evidence here of an extra multiplier from selecting 120 FPS, a
different compiled flight curve, or an execution-probe artifact.

No gameplay timing patch was made. A constant 19/30 slowdown would encode this
particular encounter's measured performance into all flying enemies; it would
not establish a correct time-based reference for other rooms, enemy types or
loads. A remedy needs an explicitly justified simulation reference and checks
of collision, firing/AI, death timing and progression across those cases.
This report remains open; the owner's larger batch must not label it fixed.

Earlier Original/120 agreement only established output-mode parity. It did not
establish original-game timing parity. The new full-curve comparison supersedes
the earlier uncertainty about aligning live paths: corresponding motion states
now match exactly by update, while guest-time pacing demonstrably differs.
This remains an original US ROM/EmuHawk 2.11.1 Angrylion/cxd4 comparison, not
physical N64, the reporter's GTX1080 machine, or every flying-enemy class.

Private evidence: flying-timing-rerun-20261027/reference-reruns.json,
original-repeat-analysis.json, live-comparison.json, curve-comparison.json,
warm-native-comparison.json and verification.json. ROM/save/runtime hashes,
original checkpoints, Lua and input routes are retained privately. All eight
new game/emulator runs exit cleanly; original user saves and runtime are
unchanged. No GitHub comments, issue changes, commits, pushes or publication.

## Owner-approved implementation, October 27

The owner approved three hours to implement and validate a shared elapsed-game-
time correction. The same production investigation/root and all counters remain.
Before selecting a reference cadence, compare additional original-ROM encounters
and inspect the shared flight movement, steering, falling and timer consumers.
The initial plan required qualifying the reference before implementation. Preserve grounded enemies,
player controls, collision and existing smooth presentation. All candidate work
and copied-profile replays stay local; evidence root: flying-timing-fix-20261027.

### Implementation and qualification in progress

A second original-ROM encounter (Goldwood room 24, Galaxian5) runs at about
20.05 updates per guest second; the initial Tawfret case is about 19 under
heavier load. The local candidate uses a stable three-VI movement reference
(approximately 20 Hz), independently of output FPS. This is an explicit
compatibility choice, not a claim that every original room always runs at 20 Hz.

The shared movement-5/death-1 squad class receives elapsed-VI acceleration,
turning, flight drag, displacement, death gravity/spin and contact drag.
Velocity keeps its native units for steering and collision decisions.
Animation and existing elapsed-time AI clocks remain native. Ground, player,
special movement classes and instruction-timed oracle runs are excluded.
ROM-free math and actual-adapter checks pass. The full Windows suite passes
117 tests; the corrected GCC fixture also passes the complete available Linux
suite (the pre-existing G2 trap-runtime quarantine remains excluded).

Qualification is not complete: the v2 controlled Tawfret death run stopped at
an unresolved resident target (0x8009BE20), after the observed death curves.
Other initial flight/death runs exit cleanly. Preserve and investigate this
failure before approving a preview. The first full CTest invocation used the
partial native-runtime build tree and found unbuilt executables; the dedicated
portable Windows tree supplies the complete passing suite.
Private evidence: flying-timing-fix-20261027 (reference inventories, component
tests, native-v1/v2 results, and swamp-death-original-v2 trap/capture).

### Scope, reference and preliminary comparison

The implementation is a runtime adapter around the shared squad movement class,
not an output-FPS switch or a global game-clock change. A positive elapsed-VI
argument determines the fractional movement step. Canonical velocities retain
their original units for acceleration solvers, turning, targeting and collisions.
Death gravity and drag use fractional extensions of the original discrete
integrator; one reference tick reproduces the legacy step. Contact stop/bounce
decisions remain native, and their subsequent drag/gravity are time-scaled.

Reference surveys also included Goldwood ground-only rooms and a neighboring
Tawfret ground encounter. Their differing update rates are recorded; they are not
used to claim a universal N64 simulation rate. Movement-5/death-1 is the bounded
supported class. Special movement classes, players, grounded enemies and
instruction-timed oracle runs retain their original path.

The second original flying type is Galaxian5 in Goldwood room 24. In preliminary
v2 traces, its controlled death spans 233 VI ticks versus 231-235 in the original
reference, with about 152.08 versus 152.01 units peak rise. Tawfret peak rise is
about 231.06 versus 230.95. Live trajectories are close in elapsed guest time,
but not bit-identical: adaptive steering, fractional steps, collision sampling,
original load and spawn phase can differ. This deliberately does not recreate
variable hardware slowdown.

A ground-only paired replay records zero flight-time-step events. Actual ground
trajectories are not a bit-exact parity proof because the real-time replay's
player/input timing differs; adapter isolation tests provide the direct check.
No claim is made for all enemy types, physical hardware or the reporter's machine.

The stopped death captures exposed missing static SDK formatting metadata.
See [the separate record](sdk-printf-field-metadata.md). Preserve their failure
evidence; the new generation adds only function metadata and validates all
loaded bytes unchanged. Final gameplay reruns are pending.

Final replay preparation initially used an invalid video configuration: the
harness stored 30 in the remembered custom-FPS field, which the existing parser
requires to remain 60-1000 even in Original mode. Startup correctly rejected
that file before loading a scene. The harness now retains 120 in that field
while explicitly selecting mode=original, matching the prior valid fixtures
and ordinary launcher serializer. The rejected capture is retained; no game
parser rule or frame-rate behavior was changed to admit it.

### Final local qualification

The prepared final runtime builds successfully. Twelve copied-profile native
replays exit cleanly and reach their requested scenes: Tawfret flight and death
at Original/60/120, Goldwood flight at Original/120 and death at Original/60/120,
plus a ground-only control at 120. Every flying encounter exercises the actual
elapsed-time adapter and records finite positions/velocities. The ground-only
control records no flight adapter events. All runs render frames.

The ordinary hosted launcher also starts Play, renders and closes cleanly with
the exact staged executable. The original ROM and source save hashes remain
unchanged. Windows 117/117 and Linux 110/110 enabled CTests pass; the existing
Linux G2 trap-runtime quarantine remains excluded. Generation contract checks,
actual formatter execution, source validation and repository hygiene also pass.

The new preview is local, with copied save/bindings, 120 FPS and the FPS overlay
hidden. Owner visual gameplay review is still required; no release, GitHub
comment or issue closure is claimed. Controlled death tests set health to zero
at spawn; they do not replace a natural-combat review.

The final Goldwood Original/120 comparison shares 2,691 identical live
position/velocity states across three actors. Goldwood controlled falling spans
232-233 VI ticks versus 231-235 in the original-ROM reference; peak rise is
152.082-152.101 versus 152.009 units. Tawfret falling peak rise stays within
0.001 units across output settings, near 231.060 versus 230.949 in the reference.
Other live trajectories are not bit-identical when elapsed update spans and
AI/input phase differ. These captures validate selected output settings and
guest motion; physical-display smoothness still requires owner visual review.

Private evidence IDs: flying-timing-fix-20261027/native-v4-results.json,
final-motion-qualification.json, output-mode-motion-comparison.json,
review-ready.json and span-preparation-qualification.json. Earlier failed builds
and runs remain preserved. The exact stable-reference and enemy-class limits
above still apply; this is not bit-exact emulation of variable hardware slowdown.

## New Original-mode requirement

After the local candidate handoff, the owner required Original FPS to match
original timing 1:1, with timing improvements confined to higher output modes.
The stable three-VI reference does not establish that property. The pre-existing
native Play clock also differs from the measured Mupen64Plus reference, so merely bypassing the
flight adapter in Original is not a complete fix. See
[the Original-mode investigation](original-mode-simulation-parity.md).
Earlier finite candidate checks remain valid within their recorded scope.

October 27 follow-up: the fresh instruction-timed Original/120 comparison
matches all 4,939 tracked motion states and their relative VI timing. That
reference path remains approximately 5-8% slower in matched VI spans than
Mupen64Plus. Neither is established as exact physical N64 timing. The owner
has an N64/NA cartridge; hardware measurement and the exact Original-mode
requirement remain open. See the linked Original-mode record for corrected
interpretation, primary sources and finite evidence. No additional runtime
change, publication or issue closure followed this comparison.

The owner subsequently supplied a confirmed original N64 image capture.
A matched Goldwood room-236 local route activates 14 flying actors and shows
about 14.8 emulator game updates per 60 VIs under load. This further limits the
earlier constant-three-VI candidate: it cannot certify original variable timing.
The diagnostic reference-clock Original/120 pair matches 6,825 common states;
clock differences and transition audio underruns still prevent a default-policy
remedy. See the Original-mode record and its ordinary-Play evidence.

## October 28 workload-clock finding

The follow-up isolates a second limitation in the diagnostic Original clock:
short fixed SP/DP deadlines omit most original graphics/audio device work.
Original-ROM traces actually yield and resume graphics around audio. Controlled
device-only and matched-boot interventions demonstrate its effect on update
cadence. This does not promote the current stable flight adapter or certify
hardware parity. See the [research evidence](../../evidence/original-timing-research-20261028.json)
and [full Original issue](original-mode-simulation-parity.md).


## Regional architecture policy (2026-11-01)

The optional three-VI compatibility reference is now explicitly scoped to the
US revision used by the retained Goldwood/Tawfret comparisons. PAL and Japan
execute their original movement path. Shared code and equal retention constants
do not qualify a regional cadence. New regional reference encounters are required
before enabling this optional correction there; this does not block executing
the original regional game. See [regional support](regional-rom-support.md).

## November 19 device scheduler candidate

The native device path assigned the same 21.33-microsecond deadline to all graphics tasks. Replaying the saved Swamp and Goldwood routes with a command-cost candidate improved the update rate in some scenes and missed the observed console cadence in others. The original-microcode candidate is under validation. The measured timings, failed resume and status are in the [scheduler investigation](original-mode-simulation-parity.md#november-19-scheduler-implementation).


With the same original-microcode backend, the instruction-clock replay returned
in three retraces in the early active bog and two at the stationary Goldwood
room-48 entrance. The physical recordings took four and three respectively.
The Character screen usually returned in two on both. Matching its cadence
alone leaves the earlier graphics callback unexplained. Replays using the host
clock also included time spent computing the prediction. The next physical
recording measured final DP kernel service at 48.849 ms in the active bog
and 26.412 ms on Character. The game handled those events within a median
0.051 ms and 0.017 ms respectively. Device timing remains open.

The identical-task N64 benchmark also reproduced the discrepancy outside
game scheduling. The active Swamp main graphics task took about 40.0 ms to
the SP interrupt. Hardware measurements isolated texture transfer time and
showed that clearing the depth buffer changes later triangle costs. The
input-lifetime fix passed the 120 FPS room-48 route. Timing qualification
continues. [Physical device comparisons](../../evidence/physical-rcp-workloads-20261119.json)

The depth-aware device clock brought the complete Swamp graphics test to 39.911 ms
versus approximately 40.0 ms on the N64. In the game, 80 of 164 early updates reached
the console's four-retrace interval. The remaining 84 used three. The candidate also
runs too slowly in wall time on the reference PC. Drone and ZombieAnt speed remain
open. [Game and device measurements](../../evidence/physical-rcp-workloads-20261119.json)

The Nov 19 Swamp recording matched all 2,560 bytes of the N64's interrupted
graphics state on PC. Reaching that state took 16.063 ms on console and
14.079 ms in the model. Character also showed a gap with console-sourced task
data. The confirmed discrepancy precedes enemy movement and applies outside the
active bog scene. The gameplay fix remains under investigation.

Two complementary initial byte patterns verified the yield comparison. The microcode
rewrote 2,448 bytes independently. The remaining 112 retained their initial contents.

The 36-trial in-game console test isolated video scanout and concurrent CPU memory
access as contributors to graphics timing in Swamp and on the Character screen.
With the CPU held polling, blanking video reduced median graphics time by
3.182 ms and 2.168 ms respectively. A deliberately busy CPU increased it by
9.402 ms and 10.316 ms over polling with the same video settings. These
measurements narrow the shared-device scheduler work. A matching drone fall or
ground-ant replay with a permanent runtime fix is still pending.
[Hardware controls](../../evidence/physical-rcp-workloads-20261119.json)

## Shared-memory timing in the saved routes

The diagnostic PC build now charges RSP DMA and display memory transfers for overlapping VI scanout and CPU cache traffic. In early Swamp, all 164 updates took four retraces. The previous build matched 80 of 164. The median guest interval was 66.860 ms, and the real interval on this PC was 91.025 ms. The N64 took 66.86 ms. Median summed graphics service was 44.846 ms versus 45.510 ms on the N64.

The first-door Goldwood hold took three retraces per update on both systems. In 1.5 seconds of real time, Juno covered 238.217 units on this build and 364.488 on the N64. The median final display callback came at 44.693 ms on the PC guest clock and 42.160 ms on console. The stationary Character screen matched the console’s two retraces, but the build interrupted the graphics task for audio in all 812 examined intervals. The physical graphics task finished uninterrupted in all 812. The earlier graphics and audio scheduling phases, remaining host cost and actual enemy motion still need verification. #48 remains open. [Timing measurements](../../evidence/physical-rcp-workloads-20261119.json)

Two ZombieAnts reproduced 426 and 419 consecutive samples of console position and velocity. Their first 30 callbacks took 2.030 and 2.006 seconds on the recomp guest clock versus 2.031 and 2.006 seconds on N64. On the PC wall clock they took 3.189 and 2.856 seconds. These runs included logging and other investigation activity. Ordinary Play still needs an isolated wall-clock check. In the 120 FPS room-48 replay, 778 of 793 measured updates used three retraces. Median guest time to the last display callback was 41.811 ms, against 42.27 ms in the stationary console capture.

The November 19 counted CPU test completed 124 trials on the N64. Both USB reads matched, with zero USB errors. On identical Swamp graphics input, saturating CPU reads in bank 1 increased median SP time from 39.432 to 44.909 ms. Reads in bank 5 took 42.000 ms and writes to separate scratch in bank 5 took 40.541 ms. The Character task also distinguished read bank and direction. The standalone video settings produced almost identical quiet Swamp times, unlike the earlier in-game control. This leaves the in-game scanout contribution under investigation. [Hardware service measurements](../../evidence/physical-rcp-workloads-20261119.json)

The first 30 recorded updates for three uninjured Swamp flyers followed the
same positions and velocities on console and recomp. The guest time differed
by 0.26–0.53 ms over about two seconds for each flyer. The PC took 3.36–3.79
seconds of wall time in that diagnostic replay. The automated trigger input
at the entrance missed the flyers. The owner’s earlier physical falls remain
the reference for shot-to-contact timing.

The RSP now reuses decoded instruction pairs and straight-line blocks during
local computation. Device accesses, branches, DMA completion, yield requests
and pending interrupts retain their own timing. Against the single-cycle
implementation, 144 requests on 81 captured task images agreed on completion
or failure, counters, reported event frontiers and saved state. Another 72
requests on 24 generated microprograms produced the same 4,096 bytes of DMA
output per request. These checks cover the device optimization. Player-facing
wall time is a separate qualification. [Recorded measurements](../../evidence/physical-rcp-workloads-20261119.json)

The standalone N64 requested eight graphics yields at about 15.83 ms under
controlled memory traffic. The recomp reproduced every recorded 2,560-byte
buffer checksum at a later point. At the actual request time all eight
checksums differed. The matching state was about 0.91 ms late with the CPU
polling, 0.96–0.98 ms late with bank-5 writes and 1.47–1.48 ms late with bank-1
reads. A diagnostic 22-word command-prefetch experiment recovered 0.074 ms in
the quiet command-prefix test and made the full task shorter. The discrepancy
within a task remains open even where complete task duration is close.
[Console yield controls](../../evidence/physical-rcp-workloads-20261119.json)

The next independent control submits the first 13,888 command words from
the Swamp frame directly to the N64 display processor. Ten other prefixes
cover earlier and later portions of that frame and the Character screen.
The SP stays halted. This separates the cost of drawing each prefix from
the time the original graphics microcode took to produce it.
[Control design and predictions](../../evidence/physical-rcp-workloads-20261119.json)

The bank-aware NTSC-U executable compiled and passed the regional build
identity check. The candidate can record ground-actor and scheduler events
in one stream. The guarded run reached its replay reservation before launch,
so the player movement and wall-time figures above remain measurements of
the preceding diagnostic builds. A natural fall remains unverified on this
candidate. [Build and test evidence](../../evidence/physical-rcp-workloads-20261119.json)

### Direct display timing and video interrupts on physical N64

The November 19 Swamp and Character test completed all 48 trials on the
owner's NTSC-U console. The final two USB reads matched byte for byte after
two earlier USB read errors. Each of 11 original drawing-command prefixes
was tested twice with the CPU polling and twice with the CPU reading bank 1.

| Complete drawing list | N64 polling | Recomp estimate | N64 reading bank 1 | Recomp estimate |
| --- | ---: | ---: | ---: | ---: |
| Swamp, 48,238 words | 30.543 ms | 29.780 ms | 37.133 ms | 32.856 ms |
| Character, 13,407 words | 19.373 ms | 18.911 ms | 25.402 ms | 22.272 ms |

These estimates include the runtime's projected video traffic and measured
CPU read rate. The RSP was halted on the console for these direct tests.
The Swamp list took 6.590 ms longer under competing reads. The model
predicted 3.076 ms. The Character list also showed a larger physical delay.
Within Swamp the quiet 13,888-word prefix was 0.572 ms late in the model,
and the complete list was 0.763 ms early. A single speed correction cannot
match both observations. #48 remains open for shared-memory timing and
player-facing wall-time verification.

A separate video test found a reproducible device error. Clearing VI_CONTROL
stopped scanline interrupts for the entire 41.67 ms observation in both
console trials. After re-enabling it, the first interrupt was at line 2,
64.02 to 64.04 microseconds later. With video enabled throughout, both
trials delivered two interrupts. The register-driven VI now stops and
restarts its scanline clock on those writes. The focused VI, RSP and CPU
timing tests pass. The verified gameplay executable predates this last edit.
[Physical measurements and test scope](../../evidence/physical-rcp-workloads-20261119.json)

### Rechecking the player-facing clock

In ordinary NTSC-U Play the same two ZombieAnts reproduced 449 and 479
consecutive position and velocity samples. Their first 30 callbacks took
1.032 and 1.021 seconds of wall time versus 2.031 and 2.006 on console.
Three ordinary 120 FPS flyer tracks also advanced 30 updates in 1.06 to
1.19 seconds compared with about 2.00 on console. Their positions diverged.

The diagnostic build with the VI restart correction retained the three
flyers' initial trajectories for 343, 67 and 60 samples. Their first 30
callbacks took 2.072 to 2.264 seconds of wall time. In Goldwood's first-door
stick hold, Juno traveled 364.973 units in 1.5 seconds versus 364.488 on
console. Both used three retraces throughout that hold. The approach entered
the comparison about 16 units apart. These are instrumented local replays.

The display processor's texture-busy counter isolates texture loading from
the rest of each list. Accounting for the video interval in which the load
runs reduced mean absolute segment error on the Character screen from
0.038 to 0.005 ms with the CPU polling and from 0.032 to 0.010 ms with
competing CPU reads. Total drawing time still diverges. A separate local
candidate projects the next VI interval from its registers and uses a
LoadBlock-specific service estimate. Five focused runtime tests passed.
The next control varies the scanned framebuffer bank, horizontal fetch
window and CPU traffic on isolated commands, drawing and texture transfers,
then repeats both complete workloads. The 126 trials passed emulator
control-flow checks and SummerCart file readback. Physical qualification
and natural falls remain open.
[Gameplay and device evidence](../../evidence/physical-rcp-workloads-20261119.json)

## Standalone bus timing, November 20

The SummerCart retained the finish marker and all 126 rows. Two USB reads were byte-identical. Every row passed the original physical validator, including the video register readback. Each of 63 conditions ran twice on the NTSC-U console. The owner saw blue at the end of this boot. The completion marker gives an independent way to identify a finished run.

The table gives the change in time to the display processor interrupt for complete drawing command lists. The window comparison opened the horizontal video window with the CPU polling. The CPU comparison added bank-1 reads with the window open. The predictions were saved before the console results were read.

| Workload | Change | N64 | Scheduler prediction |
| --- | --- | ---: | ---: |
| Swamp | Open horizontal window | -0.0007 ms | +3.6078 ms |
| Swamp | Add bank-1 CPU reads | +4.0247 ms | +3.2167 ms |
| Character | Open horizontal window | +0.0000 ms | +2.4895 ms |
| Character | Add bank-1 CPU reads | +3.4113 ms | +3.1028 ms |

The model assigns several milliseconds of extra service time to opening the window in this standalone setup. The console showed that scale of change when the CPU issued competing reads. These trials logged the programmed VI registers. Actual scanout traffic and the separate in-game cause still need verification before changing the player clock. Issue #48 remains open. [Hardware evidence](../../evidence/physical-rcp-workloads-20261119.json)

### Ordinary Play with the device scheduler

The November 20 NTSC-U candidate selects the instruction-timed CPU and the original RSP together in ordinary Play when the timing backend is linked and the processor supports it. The first build exited during startup because the command-line entry point still enabled host-clock-only CPU optimizations. The entry point and runtime now select the same clock. The subsequent unmodified Play command reached Swamp with a copied save.

At Original presentation FPS, two ZombieAnts reproduced 449 and 479 consecutive position and velocity samples. The first 30 intervals took 2.123 and 1.959 seconds of PC wall time versus 2.031 and 2.006 seconds on the N64. Across 14 and 15 disjoint 30-update windows, the median absolute wall-time differences were 0.75 and 2.69 ms respectively. The worst window differed by 92.35 ms. The earlier host-clock build took about one second for the first 30 intervals. This verifies the bog correction on this build and machine. Other routes, shot-to-contact timing and device contention are under qualification.

The same ordinary clock at 120 FPS also reproduced the first three Swamp flyer paths for 343, 67 and 60 consecutive positions and velocities. Their first 30 intervals took 2.009, 2.003 and 2.010 seconds of guest time. Console measurements were 2.010, 2.003 and 2.009 seconds. PC wall times were 2.289, 2.120 and 2.113 seconds. These figures cover free flight before a hit.

The RDRAM command reader previously charged zero additional cycles when the CPU contended for the command list. The candidate now accounts for the address of each RDRAM word, preserves fractional clocks across packets and keeps the on-chip DMEM command path local. A synthetic SP program submits the same FullSync stream through both DPC sources and checks that changing CPU bus pressure delays only the RDRAM stream. Isolated console texture and fill tests also distinguish CPU read and write costs. On four held-out complete workloads the median absolute error for the extra time from bank-1 CPU reads fell from 0.598 to 0.495 ms with the video window open. The horizontal-window error remained about 2.9 ms.

Reading CPU traffic every 8,192 RCP clocks retained the ant trajectories and improved their median absolute guest-clock error to 0.09 and 0.97 ms per 30 updates. Waiting for each complete observation before releasing the guest made ordinary 120 FPS playback slower. The same windows took a median 884 and 870 ms too long on the host. In a separate Goldwood recording the guest advanced a median 50.28 ms per update while the host took 67.01 ms. The worker now publishes completed 4,096-clock intervals within the bus observation and retains yield checkpoints separately. This preserves measured bus inputs and lets the CPU and RSP execute concurrently. Five focused tests passed, including comparison with a full cold yield replay. Ordinary Play measurements for this change are in progress.

### Physical VI register controls and display service

A second NTSC-U console test ran 90 trials. It programmed the VI before each trial, ran at a known scanline and captured the DP interrupt and busy counters. Two complete USB reads matched. With ordinary scanout the Swamp command list took 30.425 ms and Character took 19.692 ms. Closing the vertical window gave 26.882 and 17.019 ms. Zero horizontal scale produced the same blank timings. Restoring the game launch scanline reproduced the earlier independent prefix measurements within 0.003 ms in both scenes. The earlier standalone suite sometimes showed blank-like service with the horizontal window open. Its precise retained hardware state is unresolved.

Setting the framebuffer stride to zero still allowed video traffic. Swamp took 29.646 ms and Character took 19.023 ms. The VI model now counts horizontal fetches when rows repeat an address. The isolated RGBA16 fill took 1.511 ms blank and 1.943 ms active. Using its measured video and memory costs predicted 1.556 ms at the held-out game launch line versus 1.576 ms measured, and 1.618 ms in the standard VI configuration versus 1.667 ms measured. Complete gameplay display lists have further residual error, particularly during textured depth-tested triangles.

The display processor can start a drawing command several milliseconds after the RSP submits it. The scheduler retains the original word and source, and charges the drawing work when it reaches the head of the display queue. The complete-list median absolute error in the added cost of bank-1 CPU reads was 0.233 ms with the horizontal window open and 0.275 ms with it closed across four held-out workloads. Work left in the display queue after SP break uses the last observed bus pressure. The Windows x64 NTSC-U build from ROM now selects the pinned RSP dependency. Separate builds and original hardware supply the evidence for other configurations.

The previous manual captures also distinguish shooting physics from the length of a fall. All three console drones registered 42 falling callbacks. Their vertical velocity dropped by 1.0 on the first callback intervals. The earlier manual PC capture registered 63 falling callbacks per drone and velocity dropped by roughly 0.667 per callback. Their starting heights differed. A new normal-Play shot recording is needed to measure this sequence on the revised binary.
[Console registers, repeat spreads and evidence identities](../../evidence/physical-rcp-workloads-20261119.json)

### Owner rerun on the device-clock build

On November 20 the owner shot down three Swamp drones in ordinary NTSC-U Play at 120 FPS. Each took 42 falling callbacks and landed at the same height as the three N64 drones. The initial five vertical displacements and velocity changes matched the physical observations exactly. The earlier manual PC recording took 63 callbacks. From first falling callback to contact, guest time was 2.761–2.763 s on PC and 2.734–2.807 s on N64. The drones had different horizontal positions and headings.

The owner reported that this version felt very laggy. The three falls took 3.044–3.247 s of PC wall time. The recording ended normally with 40 host audio underruns and zero overruns over 119.4 s. A separate ant replay preserved all 449 and 479 consecutive matched position and velocity samples. The median absolute guest error per 30 updates was 0.24 and 0.22 ms, while the median wall error was 97 and 99 ms. Host pacing remains a player-visible open regression. The supplied controller recording permits repeatable testing at different presentation rates. [Per-fall measurements and counts](../../evidence/physical-rcp-workloads-20261119.json)

### Host pacing after the owner's shootdowns

Each of the three drones matched the hardware's vertical position and velocity bit for bit at every one of its 42 falling updates. The owner's input replay reproduced all three impacts and removals on both subsequent binaries. The host-dependent duration varied appreciably across sessions on the same PC. Concurrent applications were active during the follow-up. One four-second sample measured an unrelated process using 3.4 CPU cores. This sample cannot establish how much of any specific fall it delayed.

During a separate device trace of those shots, the game thread spent 1.27 to 1.31 seconds per fall waiting for graphics signal processing and 0.19 to 0.28 seconds waiting for audio signal processing. Those measurements include the original processor simulation and time waiting for its worker. The renderer overlaps some of that work. The instrumentation identifies a substantial cost while preserving the guest clock.

Candidate execution now reuses instruction plans for straight-line arithmetic followed by a branch. The original pipeline still resolves the branch and executes the delay slot. Low instruction-memory addresses use these plans only when outstanding and decoded operations cannot change the fetched words. The full device result and saved yield buffer matched in 22 frozen tests covering Swamp and the Character screen. The CPU-only measurements and the player's real-time experience are evaluated separately. [Measurements](../../evidence/physical-rcp-workloads-20261119.json)

A 32-instruction limit reduced CPU time for the frozen Swamp graphics workload from 46.22 to 40.36 ms and Character from 14.97 to 13.67 ms compared with the 20-instruction candidate. All five Release test targets passed, including the branch and delay-slot regression. The earlier 20-instruction build retained the two bog ant movement sequences and all 35 three-retrace intervals on the Goldwood first-door route. Over 1.5 seconds in Goldwood the hardware moved 364.488 units, the game clock predicted 364.519, and the loaded PC delivered 196.334 in wall time.

The current device model attained each of eight physical preemption states later than the actual console request. The residual ranged from 0.820 ms with video blanked to 2.043 ms with video and CPU reads active. A diagnostic substitution using measured display command costs reduced the residual on four conditions to 0.304 through 1.313 ms. The shared graphics and memory timing remains open.

### Back-to-back replay of the Swamp recording

The console falls took 2.734, 2.739 and 2.807 seconds. Both 120 FPS runs used the same recorded input and checkpoint. Original mode produced two complete falls. The audio counts below cover each full run.

| Build and presentation setting | Real seconds per complete fall | Audio underruns | Total replay seconds |
| --- | --- | ---: | ---: |
| 32-word candidate, Original | 3.454, 3.145 | 74 | 74.3 |
| 32-word candidate, 120 FPS | 6.048, 6.151, 6.530 | 224 | 102.3 |
| Earlier owner-tested build, 120 FPS | 6.123, 5.235, 4.501 | 217 | 93.3 |

Longshot was absent throughout the Original-mode replay and returned during the 120 FPS candidate replay. It was active during the subsequent control. These conditions limit attribution of the elapsed-time difference between builds. Per-fall vertical motion matched the console in every scored run. Original mode still exceeded console time for both complete falls. The next timing comparison should examine the graphics-worker execution and wakeup separately, along with the renderer full-sync waits seen in the fall traces. [Playback evidence](../../evidence/physical-rcp-workloads-20261119.json)

For the first fall on the same candidate, the renderer spent 0.241 seconds submitting work in Original mode and 0.699 seconds at 120 FPS. The renderer’s full-sync stage took 0.146 and 0.449 seconds respectively. That stage also prepares interpolation on the CPU, so these totals do not isolate GPU wait time. These are components of elapsed time on the measured PC, with different background load.

### Audio continuity on the device-clock build

The local NTSC-U playtest supplied 17,560,064 device frames with zero missing
frames, underruns or overruns across six sessions. During slow loading the
host now stretches original PCM while preserving pitch. In the two 120 FPS Swamp
replays the measured falls took 3.412 to 4.657 real seconds on this PC.
The N64 falls took 2.734 to 2.807 seconds. Both 120 FPS captures retained all
42 vertical position and velocity samples for each scored fall. The Bog replay
retained 449 and 479 consecutive ant updates, and first-door movement in
Goldwood remained within 0.04 units of the console over 1.5 guest seconds.
Host throughput and graphics timing remain open.
[Audio investigation and verification](walking-audio-interruptions.md)

### November 20 host throughput investigation

The owner authorized a one-hour comparison on the same Swamp input. The audio-qualified build is the control. The comparison measures elapsed time while checking each drone fall against the physical console.


Fourteen further Swamp replays of the same NTSC-U controller recording retained all 42 vertical position and velocity samples for each of the three falls. All closed with zero device underruns and overruns. In a separate encounter trace the game thread spent 4.127 seconds advancing graphics tasks, including time waiting for their worker. Over that interval the worker spent 0.925 seconds waiting for CPU memory observations. These measurements overlap. A single-thread trial took 4.835–6.016 seconds per fall and was discarded. The cached-dispatch candidate took 3.919–4.773 seconds, with substantial overlap with the control.

The next candidate shares groups of depth and coverage pages across RSP checkpoints and handles qualified SP and MI register accesses directly. It preserved all 22 frozen task outputs. The frozen Swamp workload took 41.07 ms of CPU time versus 43.30 ms for the earlier 32-instruction control, while both took 15.18 ms for Character. Five device and CPU tests, including multi-generation raster snapshot isolation, and three audio tests passed in Release. Live host throughput is under verification.

### November 21 host transfer and gameplay checks

The transfer optimization copies a contiguous, single-row DMEM transfer at the scheduled DMA completion. It preserves byte order, RAM page isolation and the post-transfer register addresses. Instruction memory, page crossings and strided transfers use the pinned core. The frozen Swamp and Character tasks used 34.82 and 13.84 ms of CPU time with bulk transfers, compared with 38.84 and 15.18 ms on the preceding page-sharing fixture. Each estimate is the median of three batches of 35 tasks.



The native release library and the previous implementation agreed on all 144 captured requests, including 25 identical rejections. They also agreed on all 72 generated requests, including each complete 4,096-byte DMA output. A new regression exercises a guest load and modification between a DMA read and write and checks both destination boundaries. Five device and CPU tests and three audio tests passed.



The owner’s recorded input produced three complete falls each time. All 42 vertical position and velocity samples in every fall matched the physical console. Each fall spanned 166 guest retraces. The table reports elapsed seconds measured on the host. The 120 FPS setting is the presentation target.



| Build and run | First fall | Second fall | Third fall |
| --- | ---: | ---: | ---: |
| Physical N64 | 2.734 s | 2.739 s | 2.807 s |
| audio-qualified (baseline-a) | 4.462 s | 4.195 s | 4.258 s |
| audio-qualified (baseline-b) | 4.221 s | 4.280 s | 4.414 s |
| shared-pages (pages-a) | 3.714 s | 3.851 s | 4.174 s |
| shared-pages (pages-b) | 4.204 s | 4.176 s | 4.728 s |
| shared-pages (pages-c) | 3.083 s | 2.999 s | 3.150 s |
| batched-DMA (bulk-a) | 3.924 s | 3.789 s | 3.884 s |
| batched-DMA (bulk-b) | 3.240 s | 3.357 s | 3.742 s |
| page-clears (clear-a) | 4.636 s | 4.641 s | 4.466 s |
| audio-qualified (baseline-c) | 4.585 s | 4.984 s | 4.870 s |

The Bog test retained 449 and 479 consecutive ZombieAnt updates. On the Goldwood first-door route, Juno traveled 364.519 units in 1.5 guest seconds versus 364.488 on the N64. The evidence file identifies the exact build for each route and records the separate host-time result.

A separate Swamp audit compared the complete 4 MiB RAM image after each of 1,928 audio tasks. Applying writes from the timing simulation produced a different memory image from the established audio path on every task. The first difference was at offset 0x9f250 each time. The audio path remains in use. The comparison does not identify an audible difference. [Measurements](../../evidence/physical-rcp-workloads-20261119.json)

Raster clears now obtain a writable page once for each contiguous part of a scanline. A regression checks a fill that crosses a page boundary, alternating high and low halfwords, hidden coverage bits, the original source words and both untouched neighbors. The release archive passed the same 216 differential requests.

Repeated tests also exposed a host-scheduling race in checkpoint retention. A polling loop could simulate far past the CPU and evict the 98,304-cycle checkpoint before a yield at cycle 98,804. The live graphics worker now waits once it is two checkpoint intervals ahead of the start of the CPU's current interval. Advancing the CPU or cancelling the job wakes it. The original test checks the saved prefix and compares the replay with a complete cold result. It passed 100 consecutive times after the change.

The local Swamp playtest launcher selects the batched-DMA build. It reproduced all three falls in two runs and both complete Bog ant tracks with zero audio underruns or overruns. The separately tested page-clear and worker-limit changes remain candidates for live qualification.

### Paired Swamp and Bog timing

The eight NTSC-U replays used the owner's saved input and starting save for each area. Both binaries finished building before timing began. Build order was reversed on the second pass through each area. The 120 FPS presentation target and VSync setting were the same. Other applications were running on this PC.

| Build and pass | Swamp first fall | Second fall | Third fall | Bog ant A extra time | Bog ant B extra time |
| --- | ---: | ---: | ---: | ---: | ---: |
| Current launcher, pass 1 | 3.770 s | 3.766 s | 4.100 s | +0.515 s | +0.544 s |
| Bounded worker, pass 1 | 3.726 s | 3.784 s | 4.104 s | +0.068 s | +0.059 s |
| Current launcher, pass 2 | 3.896 s | 3.757 s | 3.904 s | +0.609 s | +0.616 s |
| Bounded worker, pass 2 | 3.847 s | 3.879 s | 4.142 s | +0.702 s | +0.673 s |

The N64 falls took 2.734, 2.739 and 2.807 seconds. All four Swamp replays reproduced each of the 42 vertical updates per drone. The complete recorded guest flight event sequence through VI 3353 was identical across these four replays when the host timestamp was removed. Bog entries are median excess elapsed seconds across disjoint 30-update windows. Every Bog run retained 449 and 479 consecutive matched ZombieAnt updates. All eight runs ended with zero audio underruns and overruns.

The median Swamp fall took 3.833 seconds on the launcher and 3.863 on the candidate. The initial Bog advantage reversed in the second pair. The local launcher continues to use the batched-DMA build. The worker limit retains its checkpoint regression test. Player-facing wall-time parity remains open.

### Presented frames and elapsed gameplay time

The current launcher ran the same Swamp input four times at 120, 60, 60 and 120 FPS targets with VSync off. The frame logger counted successful swapchain presents and distinct original scene updates during each fall. Its overlay was disabled. All four logs closed with zero dropped entries.

| FPS target and pass | Three falls in elapsed seconds | Presented FPS during each fall | Original scenes per second |
| --- | --- | --- | --- |
| 120 FPS, A | 3.700 / 3.603 / 4.089 | 92.2 / 92.5 / 81.7 | 10.9 / 11.2 / 9.8 |
| 60 FPS, A | 3.095 / 2.961 / 3.245 | 54.1 / 56.4 / 51.7 | 13.0 / 13.6 / 12.3 |
| 60 FPS, B | 3.970 / 3.762 / 4.122 | 44.2 / 44.4 / 40.9 | 10.1 / 10.7 / 9.7 |
| 120 FPS, B | 3.792 / 4.390 / 3.955 | 90.2 / 76.1 / 84.9 | 10.6 / 9.2 / 10.2 |

The six 60-target falls had a median of 3.503 seconds, compared with 3.873 at 120. The two 60-target passes varied substantially. The original game produced 9.7 to 13.6 distinct scenes per second at 60 and 9.2 to 11.2 at 120. Both settings retained all 42 console vertical samples in each fall.

With the 60 FPS target held constant, other host activity used the equivalent of 2.5–4.0 logical CPUs during the first pass and 7.3–8.0 during the slower second pass. This is aggregate Windows CPU activity outside the test job. The comparison does not isolate the contribution of an individual application.

In the separately profiled Swamp replay at 120 FPS, the main thread spent a median 1.070 seconds per fall advancing the original graphics signal processor, including waits for its worker. Renderer submission took 0.461 seconds. At 60 FPS those medians were 1.073 and 0.460 seconds. Both are measured portions of the host workload. The recorded guest RSP task results matched across all three Swamp windows on both builds, and at both targets on the launcher. Both builds also matched across the 29 profiled Bog windows.

| Bog build at 60 FPS | Pass | Ant A median extra time per 30 updates | Ant B median extra time per 30 updates |
| --- | --- | ---: | ---: |
| Batched DMA | A | +0.529 s | +0.545 s |
| Bounded worker | A | +0.549 s | +0.558 s |
| Bounded worker | B | +0.032 s | +0.022 s |
| Batched DMA | B | +0.005 s | +0.002 s |

Each row covers the same 449 and 479 matched position and velocity updates recorded in Bog on the N64.

The 120 FPS replays below used the flight-event recorder to time each fall. The logging column indicates whether the normal playtest progress report and its timing log also ran. All three falls on each listed build still matched the console vertical samples.

| Build | Progress and timing logs | First fall | Second fall | Third fall |
| --- | --- | ---: | ---: | ---: |
| Bounded worker | Disabled | 2.890 s | 2.837 s | 2.978 s |
| Batched DMA | Disabled | 3.157 s | 3.141 s | 3.505 s |
| Batched DMA | Enabled | 3.707 s | 3.756 s | 3.917 s |
| Batched DMA | Disabled | 3.641 s | 3.699 s | 3.936 s |

During the adjacent launcher runs with comparable host activity, turning off the extra diagnostics shortened two falls by 66 and 57 ms. The third took 19 ms longer. Other activity during those falls used 6.7–7.4 logical CPUs with detailed logging and 6.3–7.5 with flight logging alone. The earlier, faster candidate run coincided with only 2.4–2.7 logical CPUs of other activity. The remaining roughly one-second delay persisted in both comparable-load launcher runs.

Eight focused release tests passed, including video timing, RSP timing and audio playback. The graphics-worker checkpoint test passed another 100 consecutive times. The local launcher still selects the batched-DMA build. The measured host delay remains open. The next comparison should isolate CPU execution and wakeup time inside the main thread's graphics RSP advance calls under comparable host load, with the console movement traces retained as the correctness check. [Timing evidence](../../evidence/physical-rcp-workloads-20261119.json)

### Native graphics execution and thread scheduling

The remaining defect concerns elapsed play time on PC. The physical comparison uses three Swamp drone falls and two moving ZombieAnts in Bog on the NTSC-U game. The test harness left other applications under the owner’s control. Recorded host load varied between passes.

RT64 draws the picture natively. The graphics timing worker also runs the original graphics program to determine when interrupts, DMA and display work become visible to the game. The new build compiles straight-line portions of that program into native scalar and SIMD operations using the verified private ROM. It checks the fetched code before entering a compiled block and returns to the timing model at branches and device boundaries. The input recipe and compiler are in the repository. The game program and generated kernels stay in the private build workspace.

A first native executor selected operations at runtime. It matched 7,155 complete RSP states and 216 task cases, but consumed more CPU on the frozen Swamp task. The ahead-of-time compiler replaced it. Its synthetic tests compare registers, vector accumulators, local memory and pending pipeline writes over 3,288 complete machine states, including entry near instruction-memory wrap and stale decoded opcodes. The actual archive linked into ordinary Play then matched the control in 216 task cases. These comprised 119 completed capture cases, 25 cases rejected identically, and 72 generated cases whose complete 4 KiB output also matched. Comparisons include reported event cycles, progress notifications, display state and yield data. This establishes equivalence to the reference implementation for those inputs. Physical console movement and real-time pacing are checked separately.

Windows thread samples in two control Swamp replays put the graphics worker's CPU time at 1.83–2.20 seconds during 3.36–3.59-second falls. Sampled time ready for a core was 16–100 ms per fall. A single-host-thread diagnostic transport let all guest-CPU execution be measured together. The guest consumed 1.91–2.41 CPU seconds and its concurrent graphics worker consumed 1.78–2.14 CPU seconds in those three falls. Switching guest thread transport alone did not consistently speed the ordinary replays. Scheduling samples include measurement uncertainty and do not identify a particular background application as the cause.

The ordinary 120 FPS-target runs used the same copied save and controller recording, with VSync off. No case changed a movement parameter. All 18 falls matched the three console falls at all 42 vertical samples. The recorded PC flight events through retrace 3353 also matched across all six Swamp replays. The three PC guest-clock intervals were 2.763, 2.761 and 2.762 seconds, while the physical falls spanned 2.734–2.807 seconds.

| Swamp build | Pass | First fall | Second fall | Third fall |
| --- | --- | ---: | ---: | ---: |
| Timing control | A | 3.392 s | 3.298 s | 3.528 s |
| Native blocks | A | 3.111 s | 3.063 s | 3.187 s |
| Current launcher | A | 3.381 s | 3.227 s | 3.337 s |
| Current launcher | B | 3.092 s | 3.033 s | 3.354 s |
| Native blocks | B | 3.146 s | 3.018 s | 3.358 s |
| Timing control | B | 3.038 s | 2.948 s | 3.160 s |

Both Bog agents retained their console sequences of 449 and 479 position and velocity samples on all four runs. The table gives median additional host time over the physical console per 30 updates, across 14 and 15 disjoint windows.

| Bog build | Pass | Ant A | Ant B |
| --- | --- | ---: | ---: |
| Native blocks | A | +180.2 ms | +170.2 ms |
| Timing control | A | +216.0 ms | +215.3 ms |
| Timing control | B | +49.5 ms | +57.7 ms |
| Native blocks | B | +22.4 ms | +5.6 ms |

All ten runs ended normally with zero audio device underruns or overruns. The first Swamp pair favored the native build and the reversed pair favored the control. The difference between builds is smaller than the observed variation across passes.

An additional instrumented comparison checked 113,888,172 bytes of output across the 216 frozen cases. It compared the contents, addresses, submission and acceptance cycles of each retired display word, final signal-processor registers, vector state and local memory, all modified main-memory pages, and depth/coverage pages. Both independently built paths produced identical bytes. These are comparisons between PC implementations. The console records cover the movement and timing quantities listed above.

Two ordinary Play runs with interpolation disabled also produced byte-identical 853 × 480 RGB images at source presentations 900 and 1020. Both images contained more than 64,800 distinct colors and the two scene hashes differed. The pixel reference was the previous PC rendering path. The physical capture supplies movement and timing data.

During a separate instrumented Swamp replay, Windows reported 13.5–14.1% average JFG utilization on its active graphics engine in the three fall windows. Other software averaged 9.1–9.7% on another engine. The six named guest CPU threads together used 2.30–2.53 CPU seconds per fall and the graphics worker used 1.84–2.16. Local-symbol samples identified the recompiled CPU's per-instruction cache-timing hooks and the graphics worker's instruction issue, functional pipeline and depth testing. Their execution overlaps.

At lighter host load the control took a median 2.770 seconds across six falls. A candidate that notified the guest thread only when it subscribed to a new progress report took 2.778 seconds. Its 100 checkpoint tests passed, but the timings and CPU use gave no reason to retain it. On the frame-logged passes, RT64 presented 116.7–119.9 FPS on the control and 115.8–119.1 FPS with conditional wakeups. The original game provided 14.0–14.6 distinct scenes per second. During later status checks Valorant was closed. These near-real-time runs establish performance on this PC under the measured lighter load.

### Recompiled CPU instruction fetches

The locally built candidate groups a complete 32-byte instruction-cache line containing eight consecutive non-trapping integer register operations. Every recompiled arithmetic operation still executes. The host charges the exact fetch cost and updates the cache tags, bank counters, Count register and half-cycle remainder together. The per-instruction path handles a pending interrupt, approaching device deadline, unresolved overlay or cache-line crossing. Warm and cold lines on resident and relocated code matched the ordinary timing model in Release tests. The source generator also checks memory, trapping operations and cache-line boundaries.

The game build checked 5,924 normalized files and recompiled the 108 affected source files. An interrupted private build left stale and empty intermediate objects. The final build compared every reused object against the verified original library, restored the differing objects and linked the 108 new objects. The generated-header build and standalone timing fixture then passed with a single selected timing header.

The 24-million-instruction Release measurement took 0.234 CPU seconds with individual hooks and 0.023 with eight-instruction groups. Both produced identical counters. Nine timing and device tests passed, as did ten code-generator tests, the 4,096-input generated-code comparison and the 50,000-case collision reference.

The following Swamp runs used the same controller recording, flash copy, 120 FPS target and VSync setting. Every fall matched all 42 hardware samples for vertical position and velocity. The complete flight-event sequences on the two PC builds were identical through VI 3353.

| Build and pass | First fall | Second fall | Third fall |
| --- | ---: | ---: | ---: |
| Native CPU groups A | 2.758 s | 2.759 s | 2.796 s |
| Individual hooks A | 2.767 s | 2.759 s | 2.794 s |
| Individual hooks B | 2.758 s | 2.770 s | 2.836 s |
| Native CPU groups B | 2.761 s | 2.764 s | 2.867 s |

Median fall time across both passes was 2.762 seconds with the new CPU path and 2.768 with individual hooks. The corresponding median supervisor CPU totals were 4.446 and 4.297 seconds per fall. The new build presented 116.1 to 119.6 FPS and the game supplied 13.9 to 14.5 distinct scenes per second.

The two Bog ants matched 449 and 479 consecutive hardware samples. Over 30 updates their median wall-time differences were +0.9 and -4.3 ms. Over 1.5 seconds of held Goldwood movement the hardware recorded 364.488 units, the PC guest clock 364.519, and PC wall time 362.642. All six normal route comparisons finished with zero device underruns or overruns.

By VI 3200, the new path had processed 3,078,184 instructions in 384,773 complete cache-line groups. All 3,564 completed signal-processor task records agreed on guest timing and device work after excluding the three host scheduling fields. All 7,125 corresponding memory-bus trace records agreed. At source presentations 900 and 1020, the 853 x 480 PC frames were byte-identical to the prior rendering reference.

A separate comparison added four normal-priority CPU-bound processes only around the three falls. Both builds replayed the same recording at a 120 FPS target. These workers simulate CPU competition independently of any specific game.

Current playtest launcher measured 2.820, 2.784, 2.991 seconds for the three falls and presented 109.4 to 118.1 FPS. The competing processes used 54.41 CPU seconds during 13.89 seconds of overlap.

New native build measured 2.913, 2.787, 2.940 seconds for the three falls and presented 111.6 to 116.0 FPS. The competing processes used 55.50 CPU seconds during 14.08 seconds of overlap.

The same launcher, input and frame logger then measured 2.760, 2.764, 2.809 seconds with the added workers stopped, presenting 116.2 to 119.8 FPS. The limited pair measures this CPU workload. It cannot assign the historical slowdown to Valorant.

On the current launcher the largest increase under controlled load was 182 ms on the third drone. Time inside graphics submission rose by 17 ms in that same fall. On the new native build the largest increase was 152 ms on the first drone, with 21 ms more inside submission. In a separate replay with matched executable symbols, 81 of 262 sampled guest-thread instruction pointers inside the executable were in CPU timing hooks. On the graphics worker, 261 of 353 such samples were in native scalar/vector blocks, instruction issue or pipeline dispatch, and 43 were in display or depth work. Of those 261, 105 landed in the shared pipeline, 71 in generated native kernels, 57 in instruction issue and cycle accounting, and 28 in shared arithmetic. The native kernels also call the shared pipeline at block boundaries. The sample counts identify CPU work during the instrumented windows. The paired submission counters measure elapsed time separately.

The measured improvements in isolated timing bookkeeping did not establish a consistent whole-game speedup. The playtest launcher continues to select the previously qualified runtime. The issue remains open for repeatable wall-time parity during competing workloads and for coverage beyond the recorded routes.

### Manual Bog frame pacing and lightning

Open, November 21. The owner reports short, recurring pauses during otherwise smooth movement on the native CPU and graphics build at a 120 FPS target. Lightning in the Bog appears to hold the screen white for an estimated 100 to 200 ms. The playtest used the Juno Bog checkpoint and ended with zero device underruns and overruns. The owner supplied a short local video of original gameplay for a frame-timestamp comparison. This affects playability. The comparable Bog interval spans VI 4450 through 5900. The lightweight swapchain log recorded a median 8.33 ms between presentations, nine gaps over 25 ms, four over 50 ms, and a 76.03 ms maximum. Mean output was 116.8 FPS. In the original clip the broad bright interval starts at 1.892 s and ends at 2.025 s, spanning two distinct game images. The initial PC readback measured a two-scene flash of 133.94 ms. Its mean inner-playfield RGB level was about 213 on a 0 to 255 scale, compared with 186 in the original footage. The backgrounds and capture pipelines differ. Duration and intensity are tracked separately.

The first kernel WPR attempt returned 0xc5585011. The owner then recorded the CPU profile with Windows administrator privileges. The trace contains sampled CPU stacks, context switches and ready-thread events. In the largest presentation gaps, the present thread spent approximately 1.59 of 1.64 seconds waiting for its queue. It spent about 2 ms ready to run. The kernel trace lost 58,882 events and the instrumented replay ran slower than the lightweight reference. The captured switch-in stacks, resolved against the game's matching PDB, were consistent with the renderer's separate timestamp log.

A renderer trace reproduced a queue error. When two VI requests were pending, the first request could mark a new eight-output sequence complete. The second request then displayed only its last image. This skipped seven intermediate poses. A comparison build tests preserving those queued sequences, with normal duplicate and superseded-scene handling. Full gameplay and owner verification are pending.

Across the moving replay from VI 4800 through 6400, the prior renderer had 18 presentation gaps above 25 ms and a 57.27 ms maximum. Preserving pending interpolated scenes reduced that to zero gaps above 25 ms and a 22.46 ms maximum on the first pass. The 99th percentile fell from 14.76 to 8.55 ms. With the stationary ant recording, the first candidate still had a 41.50 ms pause. During that burst, the guest also delivered several consecutive VIs late. Both ant tracks matched the hardware for 449 and 479 consecutive samples.

A separate moving pass with per-output pixel readback during compilation measured a 228.06 ms bright interval at scene VIs 4961 and 4965. The same two authored scenes measured 133.94 ms on the idle camera. Readback and build contention can influence wall time. The performance CSV now carries the displayed scene VI and interpolation phase, allowing repeat measurements without a screenshot fence on each output.

Two back-to-back outputs could also show the same final geometry when the CPU updated the reticle or another framebuffer pixel after that pose. The same Bog walk produced 172 repeated poses at both 60 and 120 FPS over VI 4800–6400. An experimental change carries a retained CPU edit onto the following pose when the requests identify the same surface. Its first 120 FPS pass measured 10 repeated poses, 118.99 FPS, one gap over 25 ms and 26.75 seconds elapsed. The two-scene lightning lasted 133.31 ms. Another pass on the same executable produced 73 repeated poses and a maximum gap of 89.46 ms. This candidate needs pixel and cross-route verification.

Under a busy desktop, three Swamp falls still had 42 callbacks each. Their PC wall durations were 4.38, 4.21 and 4.18 seconds. In Goldwood the held movement covered 364.49 units on the console and 364.52 in the same amount of guest time on PC, but only 270.53 units in 1.5 seconds of PC wall time. Subsequent Windows GPU engine samples showed concurrent CUDA and graphics work. A separate instrumented Bog run from VI 4450 through 5900 spent 4.29 seconds waiting for synchronous framebuffer GPU fences and 2.87 seconds waiting for texture uploads. These counters are from an instrumented replay and describe synchronization cost under these conditions.

A software raster capture of the original USA game and Bog save also shows distinct brightness stages. One broad strike lasted nine video fields (about 150 ms), including a peak of three fields (about 50 ms). Another lasted six fields, again with a three-field peak. The user's video shows a different, two-image 133 ms broad flash. These reference measurements retain both the peak and the full effect when judging a PC strike.

The 172 repeated-pose events in the 120 FPS control held the same geometry for a median of 16.70 ms. The CPU edit arrived 8.37 ms after the last new pose and the next movement pose arrived another 8.32 ms later. Other poses took a median of 8.33 ms. The frame counter included both displays. A candidate that draws the edit on the last pose matched the reference pixel for pixel on all 16 checked 853 by 480 images. A second method that carries the edit forward differed only in the HUD rectangle when normal raster noise was enabled. Holding the raster noise seed constant yielded identical output on all 16 images for that method as well. These comparisons cover the recorded stationary weapon display at the first lightning transition.

A private instrumented software-renderer run of the original ROM recorded the graphics command list, video registers and output during the same Bog strike. The original authored full-screen white opacity bytes were 153, 255 and 153. In the middle of the playfield the measured mean brightness was approximately 42 before the strike, then 168, 248, 168 and 42 again. Each of the three bright images lasted three video fields. Comparisons using the owner's video and this original-ROM run represent separate strikes.


The same original graphics task was also replayed through the native renderer using its captured memory and video registers. The original software framebuffer had mean brightness levels of 43, 173, 255, 173 and 43 in the center of the playfield. The native framebuffer produced 43, 175, 255, 175 and 43 on those inputs. Setting the full-screen white primitive's opacity to zero in the replay removed the flash. This comparison tests the same authored commands and separates rendering intensity from the timing of different strikes. It uses an original-ROM software raster as the pixel reference.

A candidate can apply the next queued reticle edit to the last interpolated pose of the same scene and surface. When an edit arrives after that pose with VSync off, it can repaint the screen immediately. On the moving Bog route this reduced 172 repeated movement poses to one over VI 4800 through 6400. The run delivered 117.78 distinct poses per second at a 120 FPS target. Four intervals exceeded 25 ms and the longest was 33.27 ms. The two-image flash lasted 133.28 ms. In a separate replay with 42 long intervals, 40 coincided with late scene production. Increasing the modeled display buffer by one video field still left 38 long intervals on that trace. The remaining work includes reducing source delays, verifying active aiming and checking visible gameplay.

The native game's command stream distinguishes two different Bog strikes on the moving route. At scene VIs 4961 and 4965 it draws two consecutive white overlays at opacity 204 of 255. Later, at VIs 6451, 6454 and 6457, it draws opacities 153, 255 and 153. The latter pattern matches the three-field stages in the original-ROM reference. The first event stays at 80 percent opacity for two authored scenes. The command data explains why counting all bright frames as full white overstates the time at peak brightness.


With active aiming, all 16 checked 853 by 480 outputs matched the control byte for byte using the owner's Swamp shooting input and a fixed raster noise seed. All three drones still took 42 movement callbacks to land. In the Bog, the later 153, 255, 153 lightning sequence occupied 49.98, 52.11 and 47.89 ms on screen. The original software raster held each stage for approximately 50 ms.

Native framebuffer checks compared 432 color and depth readbacks across 108 workloads. Starting independent texture uploads before the existing framebuffer fence matched all 432 values. Repeating the original ordering also matched all 432. An experiment combining two render passes differed on 108 color readbacks and was removed. Retaining a bounded set of previously decoded textures reduced observed upload requests from 716 to 478 on the same recorded interval.

Vectorizing eight coverage comparisons and recycling an expired checkpoint's machine allocation preserved all 216 recorded device results in the linked Release signal-processor library. An independent single-instruction comparison also matched 113,888,172 bytes of detailed device output. Eight focused timing and presentation tests passed. In a subsequent normal Bog walk the local combined build presented 116.00 distinct poses per second. Six intervals exceeded 50 ms and the worst reached 83.18 ms. This confirms that the long-pause problem can survive the reticle correction.


During the affected desktop runs, the primary display was set to 240 Hz and the second display to 60 Hz. The primary's refresh period divides the 120 FPS presentation target evenly. In one sample an unrelated ComfyUI process held 77.31 GiB of committed memory, with 4.54 GiB of physical memory available across the system. One-second paging samples did not consistently rise during long Bog frame intervals. This observation does not identify a cause for an individual frame delay.


A heavily loaded Bog replay spent 578 ms inside one native framebuffer full sync during a 674 ms gap between distinct poses. A second run of the build that uploads reticle changes on the existing command list ranged from 80.46 distinct poses per second under load to 118.96 on a later pass. That later pass had three intervals above 25 ms and a maximum of 35.45 ms. All 432 native framebuffer readbacks and 16 aiming screenshots matched the original submission order on the joined build.

A Goldwood profile attributed 5.45 seconds of signal-processor worker time to 3,018 audio tasks and 21.77 seconds to 3,987 graphics tasks. The local USA build now also compiles native blocks for the audio program identified at the same ROM offset in 27 captured tasks. The programs retain separate entry alignment and block boundaries. Every runtime lookup still verifies the instructions against the active program. In three frozen audio tasks the median CPU times, in ms before and after compiling their blocks, were 2.50 to 2.09, 1.76 to 1.62, and 1.70 to 1.54. This changes host execution cost while preserving the guest processor's recorded work. The combined Release library matched all 216 reference outcomes, including the same failure returns as the reference on 25 fixture inputs. The separate single-instruction audit matched all 113,888,172 output bytes. Nine native timing, presentation and generator tests passed. Full-game performance is under test.


### Bog controller and rain report, 2026-11-21

The owner rejected the 120 FPS local playtest for microstutter, rain that appeared to step, and an estimated half-second input delay. The ordinary controller run covered 69.59 seconds between the first and last recorded Bog player updates. The game sampled the pad about every 69 ms at the median. At one forward-stick onset the player routine saw the same stick value about 81 ms after the poll's video field began. Windows reported the first scene tagged at or after that update at about 186 ms. These timestamps do not identify physical switch actuation or the first changed pixel. The renderer repeats native CPU framebuffer edits across interpolation phases. Separate testing is required to identify which visible rain pixels follow that path.

All three Swamp falls from the same build had 42 updates and lasted 2.770, 2.758 and 2.802 seconds on the host. The full live frame-pacing issue remains open. Private evidence includes the owner controller recording, Windows display statistics, and the normal three-shot replay.

A repeated playback of the owner's movement isolated one forward-stick input. Leaving that input neutral preserved the preceding 64 sampled images. The first phase with a repeatable visible change occurred eight video fields after the input poll and differed at 28,461 pixels. A timestamp at the actual SDK poll put the delay to the first sampled changed image at 212 ms. This measures software response for one movement. Physical actuation and panel response were outside the capture. Requesting an extra presentation as soon as the world scene finished produced the same changed pixels at 218 ms. That candidate was removed.

The earlier desktop refresh counter reused its timestamp across thousands of submissions. PresentMon display events joined to the game's presentation clock instead showed most submitted frames reaching scanout within two milliseconds during an unsynchronized replay. In a quieter baseline replay eight displayed intervals exceeded 25 ms, including one of 88 ms. Late arrival of rendered content remains under investigation. The owner has not accepted this build for play.

Bog weather tracing identified the CPU rain pass in room 118. Every one of its 125 calls in 500 consecutive video fields changed framebuffer pixels, with up to 1,085 pixels changed per call. The original updates land four fields apart. The enhanced presentation repeats the CPU edits between updates. Particle identity and intermediate motion are under examination.

Four desktop scanout replays isolated the gap at the transition between successive original game scenes. Across those runs there were 45 displayed intervals over 25 ms for which the application also took more than 25 ms between submissions. All 45 occurred as the presenter switched scenes. Allocation of the native depth and color passes to a single submission preserved all 432 native readbacks across 108 workloads, but its two middle runs still had 16 and 18 displayed gaps above 25 ms. It remains an experiment.

A second neutral-input control and a repeat of the same forward-stick input matched all nine preceding native screen samples. The first changed native framebuffer arrived 191 ms after the original SDK poll in that run. The display and native readback measurements were separate runs. Rain capture matched stable particle slots on consecutive game updates, with a median displacement of 21 original pixels. Presentation-only rain motion and consolidation of event-free CPU cache bookkeeping are candidates pending integrated verification.

Ten Bog controller replays measured 203–242 ms from the SDK poll that supplied the first forward stick to Windows displaying the first scene with verified stick-driven movement. Independent neutral and repeated-input image captures establish which scene changed. The controller was injected in software. This measurement excludes the physical pad and panel. On hardware, the first observed in-game stick change preceded the first player position change by four video fields (67.1 ms). The same interval in the recomp was 66.7 ms. The console poll-to-screen interval is still open.

A four-run comparison placed all guest threads on one Windows thread for the two middle Bog replays. All 1,152 compared player and pad observations agreed over video fields 2946–4450. Among the three runs using direct flip, source-boundary gaps above 16.7 ms fell from 29 with the usual thread transport to 11 and 7 with cooperative execution. The two measured poll-to-display times with cooperative execution were 217 and 213 ms. Two scene transitions also showed forward motion throughout the eight presented world poses. Rain uses a separate CPU-drawn effect and requires its own endpoint and intermediate-image checks. The issue remains open for visible stutter, weather motion and input response.

On November 22 the unmodified USA ROM ran with the same Bog save in the software reference renderer. From the same stationary player position, a controlled stick movement reached the first changed displayed image nine video fields after injection (about 150 ms). The comparison used a separate neutral boot and verified the game received X=8 and Y=80. The selected 320×240 framebuffer differed at 698 pixels and the sampled video output differed at 63 locations. A separate repeated movement in the opposite direction matched its own initial, changed and subsequent images on both boots. These software runs updated the player every three fields in this interval. The PC recording used four-field updates and measured from the game's SDK poll. The two measurements establish visible response within each capture. Physical controller-to-panel latency remains open.

The SummerCart recording in this Bog section had four video fields between 159 of 160 consecutive player updates and five fields in the remaining interval. That puts the recorded physical game near 15 player updates per second. The enhanced renderer can present intermediate images between those updates.

A local USA candidate groups bounded CPU instruction and cache bookkeeping while preserving interrupt and device-event boundaries. Its integrated Release build also includes an optional renderer for the original CPU-drawn raindrops. Two build checks caught an extraction failure in the untimed collision bodies and a C linkage mismatch in the generated device-access variants. The corrected collision and shadow includes match the earlier generated bytes exactly. Both direct device-access includes reproduce independently from the candidate's normalized sources. Rain interpolation, frame pacing and controller feel still require gameplay verification.

On the owner's Bog input replay, enhanced rain and stock rain were rendered from the same scene at video field 2958. All seven intermediate images differed. The inspected difference image showed those changes along the visible rain streaks. The number of changed pixels per intermediate frame ranged from 8,954 to 12,504 at 853 × 480. At the final phase all 409,440 pixels were identical. During the full replay the renderer drew 1,477 intermediate rain passes and used the ordinary effect on 42 passes without matching history. This confirms rain motion in the local candidate for the sampled scene. The game still needs a live controller and pacing check.

The combined candidate replayed the three Swamp shootdowns while another build compiled on the same machine. All three falls had 42 updates. Cartridge times to contact were 2.734, 2.739, 2.807 seconds. The corresponding PC guest times were 2.763, 2.761, 2.762 seconds. PC wall times rose to 2.999, 3.099, 3.536 seconds in that order. The third fall took 0.728 seconds longer on the host than on the physical console. This replay reproduces the elapsed-time problem under load; it cannot isolate the cost of the individual candidate changes.

Two identical movement replays and a neutral control traced the image selected by the guest video interface. After the game polled the forward stick, the SDK delivered the packet at 67.9 ms, Juno first returned with changed coordinates at 90.5 ms, and the selected framebuffer sample first differed at 153.2 ms (field 2959). The 29 preceding compared fields matched across all three runs. These measurements end at the guest video interface. Windows scanout and the physical controller add separate stages.

Windows displayed 2999 images in 25.330 seconds during the Bog walk with cooperative guest threads, bounded cache bookkeeping and rain enabled. That is 118.4 FPS at a 120 FPS target. Display intervals reached 14.52 ms at the 99th percentile and 26.71 ms at maximum, with 3 intervals above 25 ms. All 1152 player and pad observations matched the existing control. The SDK poll to the first displayed scene with verified movement took 201.3 ms. The live setting remains experimental. An additional counted-loop candidate reproduced both untimed collision and shadow bodies after a generator correction. Its final executable and gameplay were unverified at the time of this entry.

On the low-overhead display replay the field identified by both pressed/neutral controls began 147.7 ms after the game poll. The first visibly changed scene was submitted at 200.9 ms and reached Windows scanout at 201.3 ms. About 53.7 ms elapsed between those field and display timestamps. In the separate instrumented replay the selected framebuffer sample changed at 152.4 ms, enhanced geometry history was assembled at 195.1–196.7 ms, and the first render pass was logged at 201.4 ms. This isolates the next measurement to production and selection of the enhanced scene. Physical panel delay and the identity of the first changed pixel in an arbitrary manual movement remain open.

The manual window closed normally at the session's CPU reserve with the game still outside controllable gameplay. The companion observer recorded foreground controller activity but no qualifying stationary-to-movement edge. This was an incomplete live check. An early launcher bookkeeping error delayed attaching the external observer. The game recorded its internal counters throughout. A counted-loop build subsequently passed byte-for-byte regeneration of both untimed includes and the relevant generator tests after the shadow extractor correction. A full link and gameplay pass of that additional candidate remain pending.

### Bog scene submission and controller response, 2026-11-22

An instrumented replay retained the immutable draw commands for scene 2958 at 137.1 ms after the forward-stick poll. That scene reached Windows scanout at 217.4 ms on the same run. The native renderer originally submitted those stored commands when the guest display processor completed. A local test build now submits at the original signal-processor launch, retains native framebuffer writes in private memory, and checks and commits those writes at the original display-processor event. It skips duplicate host submissions when a graphics task resumes after an audio yield. Movement, framebuffer bytes, output timing, and ordinary Play remain under test.

The delayed submission and the later display request accounted for separate parts of the wait. Submitting at launch still took 219.6 ms from SDK poll to first displayed movement when presentation waited for the usual video-interface request. Asking for the finished world immediately reduced this to 171.1 ms, but omitted the rain. The CPU had drawn the rain into the other known screen buffer. Selecting its mask by scene tick while separately selecting the new world buffer restored all eight reference images pixel for pixel. The revised replay took 174.5 ms, compared with 216.1 ms on the earlier counted-loop build. The 500 native color and depth readbacks, 501 sampled guest video fields and 1,152 player and pad records all matched their controls.

On the revised USA Bog replay, Windows displayed 3,006 distinct scene/phase pairs at 119.53 per second and 103 additional presentations of an existing phase. Counting the distinct poses, the median interval was 8.33 ms and the 99th percentile was 9.89 ms. Three intervals exceeded 25 ms, all at the start of a new scene, with a maximum of 39.70 ms. Original hardware input-to-panel latency and live acceptance remain open.

In independent neutral-stick and movement replays of the revised renderer, all eight phases of scene 2954 matched across inputs. Scene 2958 first differed at phase zero, with 26,938 changed pixels, and differed at every later phase. This identifies the displayed movement used for the SDK response measurement.

Further logging reproduced the three longest stalls at scenes 3542, 3562 and 3622. At each, the renderer's three most recent VI register updates all described one screen buffer. The other previously displayed buffer held the newly rendered color image. Retaining distinct confirmed scanout surfaces removed those three late dispatches, but five intermediate images in scene 3562 then missed the real VI's later rain mask. That candidate is unsuitable as a general default. A separate test that played each complete interpolation interval showed 119.8 distinct poses per second, a 19.2 ms maximum gap, and no intervals above 25 ms in one replay. Source-buffer ownership, repeatability and the ordinary Play path remain under test.

The ordinary 120 FPS USA Play profile now completes every pose in a measured pair of source scenes, including a five-field interval followed by a three-field interval. It accepts the game's own display requests so the selected color buffer and CPU rain edits stay together. In a 25.14 s Bog route it matched all 1,152 compared records and displayed 119.47 distinct poses/s. Median 8.33 ms, 99th percentile 10.11 ms, worst 34.89 ms. Two intervals exceeded 25 ms. Windows spent 27.82 ms from submission to display during the longest one. The recorded poll to the first changed displayed movement took 211.89 ms. The live controller test and room comparisons remain open.

The owner played Bog with the ordinary 120 FPS profile and reported that gameplay now feels smooth. They still felt substantial input delay. Visual observations on the [character-select nameplate](character-selection-nameplate.md) and [in-game weapon banner](weapon-banner-interpolation.md) have separate records. This is local feedback on the Bog run.

In the completed live session, nine starts from rest had matching foreground Windows stick and game position records. The first changed horizontal player position followed the observed stick threshold crossing by 92.82–162.14 ms (median 137.36 ms). Across 21 matched stick edges, median Windows-to-game poll was 38.21 ms and median Windows-to-SDK packet delivery was 108.51 ms. These timings precede display. In the ordinary build the earliest and final image for each of eight movement phases and twelve rain-transition phases also matched the retained reference. Three Swamp falls had 42 callbacks each and took 2.757, 2.764 and 2.756 s on the PC wall clock.

A paired replay of the first live movement and a neutral-stick control found a ten-pixel change 185 ms after the foreground Windows stick edge and a 16,870-pixel movement 252 ms after it. These are Windows display times. In a candidate that samples at the SDK consumer, 601 of 601 completed controller replies accepted the newer input. All 1,152 actor rows, 384 player returns and 384 decoded packets in the Bog reference interval matched the previous build. The production input path and live responsiveness are still being verified.

The ordinary 120 Hz Play profile now has a candidate for Classic XInput. The original submitted sample remains available to the SDK. The adapter refreshes the successful response bytes at the later consumer, only while the same transaction is current, and records the delivered payload under its original poll. In a 25-second Bog replay Windows showed 119.80 distinct poses per second, with a 9.84 ms 99th-percentile and a 22.80 ms maximum display gap. Sample to first changed player return was 30.95 ms. Sample to first broadly changed displayed pose was 165.36 ms on this replay and was 211.89 ms on the earlier ordinary build. Physical input-to-display measurement on the new build is pending.

In the previously recorded physical session, all nine starts from rest crossed the stick threshold before an earlier SDK read than the one that first delivered their movement. The median difference between those two consumer opportunities was 60.71 ms. This is an offline comparison on the same physical controller timeline. The new interactive session measures the actual delivered and displayed changes independently.

The local Classic XInput change now checks that a new controller DMA completed during the original request and preserves a button pressed at submission and released before readout for one delivered sample. Four transport and renderer tests passed. In a 25.14-second ordinary Bog replay, all 1,152 actor and pad rows matched. Windows displayed 119.54 distinct poses/s. The 99th-percentile interval was 9.97 ms and the maximum was 27.11 ms. The game returned a changed player position 30.37 ms after sampling. The first broadly changed pose reached Windows display in 132.32 ms in this run.

For the first stick tilt in the archived physical run, a same-build replay used the last independently observed Windows packet at each readout. A neutral control matched all eight preceding pictures. At field 2780 the first changed image differed across 16,932 pixels. In the older capture the broad response came at field 2784. The corresponding Windows display times in that older trace were 185.44 and 252.09 ms from the physical threshold. This reconstructs a one-update gain for that event. A fresh interactive test remained at the title with neutral input until it was closed, so it provides no controller-response measurement. Live acceptance remains open.

A full-image regression test reproduced an intermittent rain step at phase five of six in Bog. In a draw trace the first four phases interpolated the same 38 moving drops. By the fifth phase the guest had overwritten the short rain history, and the renderer copied the native endpoint early. This affected rain pixels across the screen. A candidate retains the original pair of rain samples for the duration of each VI display request. The guest continues to publish rain at its normal cadence. The render regression and full-image comparisons are in progress.

In a visible ordinary 120 Hz run using the private video profile alone, Windows displayed 119.68 distinct Bog poses/s. The median interval was 8.33 ms, the 99th percentile was 9.91 ms, and the maximum was 21.55 ms. All 1,152 compared actor and pad samples matched. The first changed player return arrived 29.23 ms after the SDK readout and the first broadly changed displayed scene arrived after 131.08 ms. The log recorded zero audio underruns. A hidden-window control used Windows composed flip, so its display intervals were excluded from the visible profile result.

A private integration build substituted archived Windows controller packets at the host device boundary and used the ordinary mapping, focus, SI and guest SDK code. The controller was neutral when the game started the request at field 2772. At field 2776 the original SDK returned the independently observed stick value (5, 15). A second run through the same executable with the neutral controller returned (0, 0). All eight field-2780 images in both runs matched their respective earlier movement and neutral replays byte for byte. The moving run also matched all eight preceding field-2776 control images. The separate neutral run had a rain difference in that preceding interval. The physical threshold-to-display times are reconstructed from the earlier Windows trace. A new hands-on measurement is still needed.

On the same ordinary build, the three Swamp drones each fell for 42 callbacks on both systems. The recorded NTSC console times were 2.734, 2.739 and 2.807 s, and the PC wall times were 2.764, 2.743 and 2.763 s. On the matched 1.5 s Goldwood lane, the console traveled 364.488 units, the recomp traveled 364.519 on its guest clock, and the host-clock measurement was 363.826. These figures apply to the recorded routes.

The VI presentation now retains the pair of projected rain samples until the last intermediate frame has been drawn. In two separate captures, the 12 images across fields 3562 and 3565 matched their reference images byte for byte, including both native endpoints. The draw trace retained all 39 and 38 moving drops respectively across each scene's five intermediate frames. All eight movement images at field 2958 also matched. Twenty controller, timing and renderer tests passed.

The final visible 25.14-second USA Bog run displayed 119.60 distinct poses/s. The median frame interval was 8.33 ms and the 99th percentile was 10.29 ms. One interval was 28.01 ms between fields 4064 and 4068. The application presented four of eight authored phases for field 4064 in this run. The corresponding stretch in an earlier run presented all eight. The immediate cause of this remaining interval has not been established. The game returned a changed player position 31.53 ms after the sampled stick and Windows displayed the first broadly changed movement after 150.09 ms. All 1,152 compared actor and pad records matched. The ordinary profile had no behavior overrides, and the audio device reported zero underruns.

The final build again produced 42 callbacks for each of the three Swamp falls. Wall times were 2.765, 2.753 and 2.761 s against 2.734, 2.739 and 2.807 s on the console. In the 1.5-second Goldwood lane, the N64 distance was 364.488 units and the recomp guest-clock distance was 364.519. The final host-clock distance was 362.016. The tested routes support guest-time parity. Exact wall timing elsewhere, physical pad-to-panel latency, and owner acceptance of the new controls remain open.

The performance trace confirms that field 4064 requested eight poses but produced only phases zero through three. An earlier run produced all eight at the same point. The render worker can discard remaining poses when a newer workload arrives or when its wall-time estimate expires. A local instrumented comparison records the decision, elapsed rendering time and remaining interval at each discard while the ordinary Bog route runs.

A Bog trace joined 192 rendered scenes to the game's original VI swaps. The buffer named by the latest swap at draw time matched the eventual display choice in 137 scenes. In 132 scenes the CPU also drew a screen edit on that buffer. Seven of those still displayed the other buffer. At field 3559 a later swap changed the VI selection before the new world reached the screen. Guessing the display address when the world finishes would alter some rain and HUD pixels. The ordinary build continues to use the game's selected buffer.

An instrumented ordinary Bog replay identified a premature render-worker discard at field 3038. After producing seven of eight poses, the worker abandoned the last pose because another scene had entered its queue. Only 6.005 ms of the 66.666 ms interval had elapsed. The observed render cost was under 1 ms per pose. A candidate completes the remaining poses when both workloads belong to adjacent measured source intervals and the observed cost fits the available time. The original preemption behavior still handles unknown work, discontinuities and overload. Integrated qualification is in progress.

The trace matched the native screen address and the request order on all 196 original VI requests checked. The median from the enhanced render worker starting a scene to the game requesting its display was 43.08 ms. Median request completion to render-target selection was 6.50 ms. At field 3559 the next original request began 16.99 ms after the expected output slot. The application returned from submitting its first pose another 1.17 ms later. This particular pause has a different cause from the worker discarding queued poses. These numbers come from a traced route and exclude physical panel response.

A second control reproduced the original four missing poses at the same field, 4064. The next workload entered the queue after just 3.652 ms of the 66.666 ms source interval. Discarding phases four through seven left 26.65 ms between distinct displayed poses. Both intervening instrumented comparison runs showed all 3,012 expected poses, with longest distinct intervals of 17.19 and 22.11 ms. A separate release build adds a continuity check for the queued scene and awaits ordinary Play verification.

A separate comparison sampled the register-driven VI at interrupt time. In 115 of 158 checked scenes an earlier field already showed the same sampled framebuffer and image as the later enhanced display request. At field 2958 the matching native image was available about 48 ms before the enhanced request. Fourteen enhanced requests selected a different address from the device at the corresponding interrupt. A private capture now checks the full RGB5551 images and the CPU's actual raindrop edits at both points. This measures the modeled original VI on the PC, independently of the enhanced display buffer.

The previously exact rain screenshots used an earlier PC image as their reference. A full native framebuffer capture exposed a timing error in that reference. At the first original VI scan of scene 3562, all 659 changed rain pixels from guest field 3561 were present in RDRAM. At the first scan of scene 3565, all 734 rain edits from field 3564 were present. The ordinary enhanced endpoints for these scenes instead carried the following rain update. The comparisons identified 349 of 349 high-contrast test pixels from field 3564 in the first endpoint and 270 of 270 from field 3567 in the second. The older original-VI presentation experiment put all 311 tested high-contrast pixels from field 3561 into scene 3562. A private field-driven build now also detects native image changes at an unchanged VI address. Display cadence, input response, intermediate rain, and coverage of native scenes are being checked separately. The new pixel reference is the recomp's independently sampled original-device framebuffer.

Two ordinary Play replays on the corrected render worker displayed all 3,012 poses in each run. The 99th-percentile intervals were 10.10 and 10.17 ms. Maximum intervals were 27.79 and 20.04 ms, with all poses present in both cases. SDK read to first visibly changed movement was 129.32 and 153.45 ms. All 1,152 actor and controller records matched on each run. On the previously reported Bog walk, Windows displayed all 2,902 distinct poses at 120.00 FPS over fields 4450â€“5900. The longest interval was 13.90 ms. The two broad lightning images lasted 65.94 and 66.66 ms, and the later full-white stage lasted 49.93 ms. Twenty focused tests passed. On a separate original-framebuffer control, movement first changed 473 of 76,800 RGB5551 pixels at field 2959. Nine preceding fields matched the neutral input. All 18 compared fields matched in a second movement run. SDK read to native pixels was 89.21 and 89.81 ms. The enhanced presenter returned at 145.85 ms in the first run. Windows input acquisition and panel response require a different measurement.

The three Swamp falls again had 42 callbacks on both platforms. After compilation finished the PC wall times were 2.755, 2.761 and 2.765 seconds. Two preceding captures overlapped private validation work and had one fall at 2.972 and 2.910 seconds respectively. Goldwood measured 364.488 units on the console, 364.519 on the guest clock and 364.449 on the PC wall clock in the matched 1.5-second lane.

The register-driven experiment captured the correct native rain in the first disputed scene. A detailed run also showed that the renderer produced the following six-pose scene, but the present thread discarded its request while another field was queued. The existing rule could coalesce empty requests without checking their workload or screen registers. A candidate requires both to match before coalescing two finite requests. Focused video settings tests passed. A private test harness initially stripped the diagnostic field switch when applying its ordinary profile. Those runs are controls. A separate profile setup failed before the game launched. They are excluded from measurements of the field-driven path.

In the field-driven experiment, the first changed movement reached Windows 88.46 ms after the SDK read. All 1,152 player, ant and controller records were identical. Windows showed all 3,012 expected poses with a 9.49 ms 99th percentile and a 38.26 ms maximum. The 38.26 ms interval crossed from source field 3138 to 3143. The normal custom-FPS Play candidate now samples the selected progressive RGB5551 framebuffer at the original VI interrupt, detects screen and pixel changes, and uses the existing renderer submission and diagnostics. Qualification includes independently captured CPU weather, the earlier reported route, UI and two other rooms.

With the original field driving ordinary Play, both replays showed all 3,012 expected poses and matched 1,152 actor and controller rows. The first had no interval over 12.66 ms, yet the SDK read took 165.44 ms to reach Windows. The correct image was submitted at 88.09 ms. In the second replay the same input reached Windows at 103.11 ms. Across the first room entry the guest briefly ran 87 ms behind its wall clock, then caught up. The renderer continued playing every old interpolation sample and accumulated over 100 ms of display delay. The delay persisted after the guest had caught up. A separate release candidate preserves both ends of every source interval and retires available intermediate samples when a newer original display request has already missed an output slot. Partial producer workloads and capture requests retain their own bounds. The candidate is being compared with both ordinary Play runs.

The candidate which retires expired intermediate samples reduced the identical Bog input to 86.77 and 94.63 ms from the SDK read to Windows. The independently identified original image was submitted at the field interrupt. Windows followed the field by 0.94 and 4.69 ms. All 384 source intervals retained both their first pose and endpoint, and all 1,152 actor and controller records matched. Two and five intermediate samples, respectively, were absent out of 3,012. The longest visible intervals were 28.52 and 32.55 ms. They occurred near changes in authored interval length, where the next field reached the host after the preceding interpolation completed. The new register-write and GPU readiness checks distinguish guest scanout time from the interrupt sample before considering a further change.

The original program wrote VI_ORIGIN on scan line 2 or 4 in the paired neutral capture. The first visible half-line was 51. All 49 selected RGB5551 images already matched the entire 76,800-pixel image at the following interrupt, which was about 16.6 ms later. Sampling only at the interrupt therefore added almost one original field to the reference point. A new host observer forecasts the first visible line from the actual VI registers, reads the selected framebuffer there, and retains the interrupt fallback if the CPU sleeps through that observation. It leaves device interrupt deadlines and Count untouched. The VI unit test verifies the exact first read, blanking and preservation of the interrupt deadline.

Presenting the correct CPU framebuffer at its first visible line without checking the GPU workload was insufficient. The first replay lost 18 source intervals and showed a 93.63 ms pause, even though the selected screen was submitted at 68.70 ms after the input. That build was withheld from manual Play. A new candidate leaves the screen request pending within the same field until the host has decoded its matching world scene. The following interrupt handles CPU-only and unmatched scenes.

Waiting for the decoded scene within the selected field restored both ends of all 384 authored updates in two ordinary 120 FPS Bog replays. The original movement input reached Windows in 91.94 and 78.00 ms. The original screen request preceded those outputs by 22.82 and 2.63 ms. Both runs reproduced all 1,152 guest records. The longest Windows intervals were 32.58 and 28.86 ms. Two other recorded stick changes, withheld individually, first changed the sampled 72 by 44 native color grid at fields 3336 and 3593. All 33 sampled fields per edge matched a repeat. The corresponding enhanced scenes first reached Windows in 77.39/77.69 and 138.84/136.15 ms from the SDK read. Original-mode comparison of the prior finite build against the control reproduced all 594 actor rows and 223 field/address presentation pairs in the compared range. Physical input and the distinct first visible change in each enhanced image require paired controller and image evidence.

The controller-play build now uses the original framebuffer's first active line and the decoded world workload. The longer owner route preserved both ends of all 392 updates and all 1,174 actor rows. Windows displayed 2,899 of 2,902 interpolated poses at 119.66 distinct FPS, with an 11.07 ms 99th percentile. One 43.17 ms interval occurred at field 5174 when the source interval increased from four to six fields. The fully white stage lasted 50.94 ms. All three Swamp falls took 42 callbacks on both platforms. The recorded PC wall times were 2.763, 2.755 and 2.765 seconds. Goldwood matched 364.519 units on the guest clock against 364.488 on the console over the compared 1.5 seconds, with 363.290 on the PC wall clock. Manual controller verification and the long frame remain open.

A timestamp comparison found an additional presentation-clock error. The original VI interrupts programmed by the USA game are 783,520 Count ticks apart in steady Bog gameplay, at 46,875,000 ticks per second. Both runs measured 59.82617 fields/s. Scheduling two poses per field at a 120 FPS target on a nominal 60 Hz clock loses 72.74 ms of output time across the measured route. A candidate passes exact interrupt cycles through the graphics task and immutable scene history to the finite-rate renderer. Its accumulator carries fractional output time across original update-length changes. The exact endpoint is displayed on the final assigned slot. Fixture and ordinary Play qualification are pending. The 43 ms frame also spans an original update whose length increased from four to six fields.

The presentation cadence and scene-history fixtures passed with the original VI clock. A second candidate retains intermediate poses for a bounded time when consecutive original updates have different lengths. It uses the longest source interval in the preceding second, adds one measured field for scanout, and subtracts the incoming interval. A second successor retires the older in-between poses. Cadence, scene history and video settings fixtures all passed. The ordinary profile still needs a Windows display and input comparison on both candidates before either can replace the controller-play build.

On the first ordinary Play replay with measured VI cycles, Windows showed 3,019 distinct poses in the measured route at 119.98 per second. The 99th-percentile interval was 9.28 ms and the longest was 13.44 ms. Both endpoints of all 384 source updates were displayed, and all 1,152 checked actor and pad records matched. The first visible movement took 101.46 ms from the SDK read, including 25.50 ms after the native display request. The preceding physical session recorded 25,533 neutral controller reads on the title screen, so it supplied no hands-on latency sample.

The additional source-interval queue retained all 3,021 expected poses in a 25-second replay and reduced the longest gap on the longer walk from 43.17 to 10.51 ms. The longer walk displayed both ends of all 392 source scenes, reproduced all 1,174 actor records, and gave a 49.92 ms middle lightning interval. It also took longer to show input. The original game requested the three independently identified screens 75.25, 67.91 and 108.21 ms after the SDK reads. Windows displayed them another 39.05, 40.20 and 59.03 ms later. The clock-only candidate had 25.50, 24.81 and 26.49 ms of additional delay on the same inputs. The SummerCart log sampled the stick and position at player entry. During one stationary start the next entry showed the changed position 67.12 ms later. The capture does not timestamp the physical stick edge or the first displayed pixel.

The repeated ordinary-profile comparison used the same saved Bog inputs on both builds. The clock-only repeats measured 119.98 distinct FPS with a 13.44 ms maximum and 119.98 distinct FPS with a 13.57 ms maximum. The source-interval queue repeats measured 120.00 distinct FPS with a 11.88 ms maximum and 120.00 distinct FPS with a 10.54 ms maximum. On the second run, the three SDK-read-to-display intervals were 97.37, 90.46, 138.62 ms with the video clock alone and 121.91, 107.97, 172.95 ms with the queue. The longer walk measured 119.86 distinct FPS with a 29.36 ms maximum and 120.00 distinct FPS with a 10.51 ms maximum respectively. Windows displayed the first and final pose of every checked source interval on all six runs. A physical stick-to-display measurement and owner play verification remain open.

In paired image runs on the source-interval queue build, withholding only the second recorded stick change preserved 6 compared phases of the preceding scene. Field 3335 phase 0 changed 149337 pixels, including 507 with a channel difference above 40. These image runs establish the visible change independently of the separately timed Windows replays.

The afternoon input-lag follow-up recovered the final clock-only trace by ignoring an incomplete CSV row written during shutdown beyond the measured fields. Both repeats now have all three controller edges scored. In the buffered replay the original controller read preceded the first changed player return by 24.49 ms, the screen request by 75.25 ms, and Windows display by 114.30 ms. A candidate will keep the real VI clock and both ends of each original scene, stretching the time between remaining poses only while the next original screen is unavailable. A newly available screen can wake that wait. Host wait estimates and actual Windows display times are graded separately.

Stretching the remaining presentation slots until the next native screen arrived preserved both ends of all 392 source updates on the longer Bog walk, but Windows showed a 36.69 ms gap at the same four-to-six-field transition. Only 2,846 distinct poses reached Windows in the measured segment. This version is retained privately as a comparison. In the two stable-queue runs, the median remaining duration of the active render sequence at the SDK read was 36.68 and 42.71 ms. The game requested the next screen a median of 9.16 and 9.40 ms after the read. The next candidate keeps the smooth queue and samples the controller later when already rendered poses cover the wait, reserving an original scanout field to produce the next screen. A host-only wait preserves the guest event sequence.

The local controller candidate reads Classic XInput at the SDK consumer after observing how many poses the renderer has already finished. In two ordinary Bog replays, the three recorded SDK reads reached their first changed scene in 91.54/91.23, 90.75/90.40 and 124.01/124.56 ms. The longer walk displayed all 2,911 expected poses and all 392 source endpoints, matched all 1,174 actor records and held the middle lightning stage for 49.93 ms. Its longest frame was 10.17 ms. One 25-second repeat reached 120.00 distinct FPS with a 9.81 ms maximum. The other fell to 113.40 with a 49.44 ms maximum while a separate release link was active. During the slowest two 90-field windows the input wait had a median of zero. A repeat with the build tools idle and separately timed stick edges are pending. Replaying a poll-indexed stick measures time after sampling and cannot establish whether a later physical input reaches an earlier picture.

The initial virtual-stick test used the guest clock's target wall time for its edge. At some reads that target had already passed before the test scheduled the input. Those raw-edge timings do not qualify a physical response. The replacement schedules against the actual host time when the video field is delivered. The private probe is excluded from ordinary Play.

On the same Classic input build, all three Swamp falls still took 42 callbacks. Console times from first fall update to contact were 2.734, 2.739, 2.807 s. PC wall times were 2.770, 2.770, 2.770 s. Goldwood held movement over 1.5 s covered 364.488 units on the console, 364.519 on the guest clock and 363.973 on the PC wall clock. Nine controller, SI and renderer tests passed. Returning to Bog with the linker idle produced 120.00 distinct FPS, a 9.88 ms longest frame and all 1,152 original records. The clean longer walk's maximum was 10.14 ms. The same 3331 stick change shows why response has more than one timestamp. Of the movement versus withheld image differences at scene 3335, 507 pixels crossed 40 color levels at the first interpolated pose and 2,385 at the original endpoint. The first pose reached Windows about 91 ms after the SDK read on this build. The endpoint followed about 58 ms later.

At offsets of 6, 12, 16 and 32 ms after the actual delivery of the same host video field, a private probe scheduled a stick transition independently of the SDK. Both neutral controls matched on all 41 sampled original fields. With the one-field production reserve, Windows displayed the first changed scene after 100.53, 95.63, 157.64 and 141.25 ms. With the same executable and the late wait disabled, the times were 160.04, 160.65, 159.06 and 147.11 ms. The first two inputs reached the game one original update earlier. The latter two reached the same original update. These are four sampled arrival times on one route. The observer measures Windows presentation in software. All three clean ordinary replays delivered 120.00 distinct FPS with maxima of 9.88, 10.14 and 9.85 ms. Each displayed pose advanced the native timeline by about 8.36 ms throughout the qualified ranges.

For each controller read on the two clean short runs, the guest submitted the next original screen in a median of 9.38 and 9.50 ms. Across the short and long routes the maximum was 13.51 ms, within the 16.72 ms field that the first candidate reserves. A second local candidate retains the largest measured read-to-submission time from the last second of original video, with at least one output slot reserved. A discontinuous or initially unmeasured source starts with the native-field reserve. Seven controller and renderer tests passed, including reset, minimum-slot and peak-retention cases. Timed input and smoothness checks remain in progress.

A separate Bog replay withheld only the five polls of the weapon-selector button from the same recording. The SDK received the press at field 2994. The sampled native framebuffers matched through field 3002. Windows displayed the first phase of source scene 3002, whose following native field had changed, 157.47 ms after the SDK read. A paired high-resolution comparison will check where that first difference appears on the HUD.

The enhanced weapon banner already differed in scene 2998 phase zero. Withholding the button changed 5,669 pixels inside the banner region, including 3,338 whose largest channel changed by more than 16 levels. The 157.47 ms figure above times a later native framebuffer observation and overstates how long the enhanced banner took to respond. An earlier pair of images is being compared to locate the first enhanced change.

All 11 shared captured phases in scenes 2990 and 2994 were identical across the press and withheld runs, including both endpoints of each scene. Scene 2998 phase zero was the first captured changed banner image and reached Windows 90.84 ms after the SDK read. Its 3,338 high-contrast changed pixels in the banner distinguish the button response from rain or a tiny pixel difference. The final phase of that scene reached Windows after 149.15 ms.

On the measured-reserve build, both short ordinary Bog replays displayed all 3,021 poses and reproduced all 1,152 original records. The longer walk displayed all 2,911 poses and reproduced all 1,174 records. The three runs measured 120.00 distinct FPS, with longest intervals of 10.17, 10.55 and 10.28 ms respectively. The central lightning interval lasted 50.05 ms. Across the two short runs, the first sampled stick input reached Windows after 85.54 and 86.53 ms. Relative to the first displayed phase of the preceding original scene, all 1,160 matched SDK reads occurred later than with the fixed one-field reserve. The median extensions were 4.89, 4.60 and 6.40 ms across the three routes. In independent timed-stick runs, offsets of 6 and 12 ms reached the earlier original update and displayed the changed movement in 94.60 and 89.11 ms. Offsets of 16, 24 and 32 ms reached the following update in 152.06, 143.09 and 134.13 ms. In the same binary the 16 ms control took 150.35 ms with the wait disabled. The improvement depends on when the input arrives.

The three Swamp falls still took 42 callbacks each. PC wall times were 2.770, 2.771, 2.771 s. Goldwood covered 363.168 units in 1.5 s of PC wall time and 364.519 units in guest time, compared with 364.488 on the console. Ten controller, SI, PIF and renderer tests passed. The private Play selector now points to the ordinary executable with SHA-256 c12e3cae74bdf4901fc14718870f615ac68dd448245f7592a8d5567eb5245c86. The Bog window opened with a copied save and the player's controller and audio settings. Physical input-to-display measurement and owner acceptance remain pending.

On November 23 the owner played the measured-reserve USA Bog build with a controller and reported that input felt good. Remaining visual reports concern the [aiming outline](reticle-outline-interpolation.md) and the [weapon selector](weapon-banner-interpolation.md).

The live Bog recording matched 30 stick starts to game reads. Three starts from a stationary ground pose moved the player 41.839, 65.259 and 62.189 ms after Windows first observed the stick threshold crossing. These observations measure game-state response. PresentMon produced no display CSV for this run. The application separately recorded Windows present identifiers and frame statistics.

The new local HUD build also replayed the same recorded USA Bog controller input via Play at 120 FPS. Between VI fields 2000 and 7240, all 1,353 player entries, 1,353 player returns and 2,708 ant entries matched the input-approved build on the same game fields. The compared values include player and ant positions, velocities and control values on entry, plus player position on return. This comparison checks for a gameplay regression from the two presentation changes. [Aiming outline](reticle-outline-interpolation.md), [weapon banner](weapon-banner-interpolation.md).
