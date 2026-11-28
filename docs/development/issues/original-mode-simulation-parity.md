# Original FPS simulation parity

Status: open. A local Windows x64 NTSC-U normal-Play build runs the instruction-timed CPU and original RSP together. The owner's three Swamp drone falls and two bog-ant tracks now reproduce the recorded hardware movement in game time. The PC still runs behind real time in these encounters. Graphics preemption and full drawing-list timings retain measured residual errors. The following sections preserve prior builds, control runs and historical failure evidence. [Swamp hardware and player recording](github-flying-enemy-speed.md)

See the [sanitized research results](../../evidence/original-timing-research-20261028.json)
and [backend review](../../upstream/timing-backend-review-2026-10-28.md).

The owner requires Original FPS to preserve original-ROM behavior; higher
output modes may use qualified improvements. The original N64 image capture
uses a North American cartridge and Expansion Pak. The October 28 five-hour
research renewal retains the same production guard, investigation root and counters.

On November 18, the physical Swamp bog run and a frame-only control both
measured 14.93 stage updates per second over the first 160 intervals.
Two ground enemies reached the same sequence of position and velocity states
in about half the time on the Original and 120 FPS recomp. The
[issue 48 comparison](github-flying-enemy-speed.md#physical-swamp-bog-result-november-18)
records the checkpoint, clocks and per-actor measurements.

### Physical Swamp bog timing breakdown, November 18

A second US console recording produced 1,144 consecutive scheduler records
with zero drops or USB errors. The original OS graphics and audio task starts,
RSP and RDP completion handlers, display-processor wait and VI sync were timed.
The same callbacks were logged in two native runs from the same save.
The table gives means over the first 160 complete update intervals in each run.
Elapsed values use Count. Native wall time agreed with its guest-clock interval
mean within 0.01 ms in these runs.

| Milliseconds per update | Physical N64 | Recomp host clock | Recomp diagnostic guest clock |
|---|---:|---:|---:|
| Whole update interval | 66.86 | 33.42 | 49.62 |
| Previous sync return to graphics wait entry | 34.17 | 11.73 | 32.20 |
| Inside graphics wait | 16.21 | 1.69 | 3.29 |
| Graphics wait exit to VI sync entry | 6.19 | 0.46 | 3.57 |
| Inside VI sync | 10.29 | 19.54 | 10.56 |
| Graphics start to RSP handler, summed | 45.50 | 7.16 | 0.11 |

The four consecutive phases above the last row partition elapsed time.
The last row overlaps those phases and includes scheduler notification time.
On hardware there were 801 RSP callbacks and 320 RDP callbacks in 160
intervals. Native host-clock Play had 480 and 320 respectively. At the
graphics wait entry, all 161 hardware boundary samples had an empty
completion queue. In the last 160 intervals of the same hardware session
the graphics wait averaged 2.74 ms while updates still took four retraces.
A fixed delay would misrepresent this workload change. The reference guest
clock recovers most of the time before the graphics wait, but its wait is
12.92 ms short of the hardware mean in the first window. Its graphics
device completion uses fixed deadlines in guest_execution.cpp.

The private evidence set ground-cadence-cause-20261118 contains the
hardware CSVs, physical-workload.json, work-stock-phases.json and
work-reference-phases.json. The cause of the per-callback ant movement
is documented in the [actor record](github-flying-enemy-speed.md#swamp-bog-ground-ant-update-cause-november-18).
Original simulation parity remains open.

### A second cadence in the same console boot

A later USB sample of the still-running console captured 489 consecutive
scheduler records in room 118 with game mode 16. All 488 intervals took
two retraces, averaging 33.43 ms. The same room and mode had taken four
retraces over all 160 initial intervals. The final graphics descriptor
size was 346 throughout the later sample and 27 throughout the initial
sample. The CPU reached its graphics wait after 4.91 ms in the later
sample and 34.17 ms in the initial one. The later sample included two
retried USB reads, zero missing records and zero reported drops.
The PC reader stopped between samples, so the console transition and
screen contents were unobserved. A controlled PC replay pressed Start in
the bog. The Character pause screen then produced the same descriptor size
of 346 for 1,234 consecutive stages, with one RDP completion per update.
The console also produced one completion per update in that later state
and two per update during the ant encounter. This identifies a matching
pause-screen workload on PC. A contemporaneous console image would be
needed to confirm the precise screen on the N64.

Ordinary Play averaged 33.43 ms per pause-screen update. In a matched
160-interval window the console spent 20.99 ms in the graphics wait and
7.41 ms in VI sync. Stock PC spent less than 0.01 ms in the graphics wait
and 29.58 ms in VI sync. A matching update rate can therefore conceal
large timing errors within the frame. An independent second attachment
to the same physical boot collected all 364 newly published scheduler
and frame records with zero USB errors and zero dropped or missing records.
All 363 intervals again took two retraces.

The extra 160-interval comparison below starts eight updates into each
stable descriptor sequence. Graphics segment time is the sum of SP task
start-to-handler intervals. It includes CPU handler latency and excludes
time in intervening audio tasks. A submitted graphics task may yield and
resume, so its segments can outnumber RDP callbacks.

| Mean graphics segment time per update | Ant encounter | Later console state / PC Character pause screen |
|---|---:|---:|
| Physical console | 45.53 ms | 22.90 ms |
| Ordinary Play | 6.76 ms | 2.70 ms |
| Original microcode with the fast RSP implementation | 32.00 ms | 8.47 ms |
| Original microcode with modeled raster work, texture transfers and command buffers | 37.19 ms | 13.36 ms |

In 160 later updates the console had 320 graphics submissions, 160 audio
submissions and 160 final graphics completions. The workload model had
160 of each. In the console trace the final DP handler ran 25.82 ms after
the previous sync return. The graphics wait ended only 0.086 ms after
that handler. In the ant encounter the corresponding times were 49.03 ms
and 1.31 ms. Neither native model received recorded console timings in
this two-screen comparison. Both selected the two-retrace pause cadence.
The raster model selected four retraces in only three of the 160 active
intervals in this comparison window. Across five sampled pause tasks and
12 active main tasks, the mean emitted triangle counts were 574 and
2,075 respectively. These workloads give independent targets for a
correction to the graphics scheduler.

### Replaying console graphics completion in the recomp

The game’s scheduler waits for the RDP to report that the final graphics
task has finished. Advancing that notification early can let the next game
update run one or more video retraces early. We tested this upstream of
movement by changing when the device reported completion. The original
game code still chose when to return from VI sync and when to update actors.

| Swamp bog, first 160 intervals | Retraces per update | Mean emulated interval | Wall time per update |
|---|---:|---:|---:|
| Physical console, scheduler recording | 4 in 160/160 | 66.86 ms | 66.86 ms on console |
| Instruction-timed CPU + original graphics and audio microcode | 3 in 160/160 | 50.15 ms | 146.89 ms |
| Above + final RDP notification from the console recording, Original output | 4 in 160/160 | 66.86 ms | 174.65 ms |
| Same intervention, 120 FPS output | 4 in 160/160 | 66.86 ms | 177.35 ms |
| Ordinary host clock + recorded final RDP notification alone | 4 in 160/160 | 66.85 ms | 66.85 ms |
| Faster original microcode implementation + recorded final notification, 120 FPS output | 4 in 160/160 | 66.86 ms | 67.43 ms |

The recording supplies the elapsed time from the preceding sync return
to the final DP **scheduler callback**. As a diagnostic intervention,
the replay uses this as the earliest completion time for the small second
graphics task. This measurement includes CPU interrupt handling. It does
not directly measure the moment of the hardware interrupt. The physical
actor comparison came from a separate boot at the same checkpoint.
Both output modes reproduced the first 30 moves in 120 retraces, compared
with 121 and 120 respectively on the console. The original-microcode replay produced 90.
The 120 FPS setting describes presentation configuration. It is not the
measured wall-clock frame rate of the offline test.

The real-time host-clock intervention identifies the final notification as
a sufficient control point for the early bog cadence. Its graphics wait was
38.89 ms, compared with 16.21 ms on hardware, because the host reached it
earlier. Matching the actor rate alone would hide this scheduling error.
A production correction needs to predict completion from the submitted work
and preserve overlap with the emulated CPU, graphics and audio tasks.
Feeding back the measured timeline is a checkpoint-specific control.

The private co-simulation ran the game’s own RSP microcode against the
translated memory actually submitted to the native renderer. It replayed
24 original-ROM task launches, including three yield requests, against a
full-machine emulator reference. All observed completion PCs and status
signals agreed. The maximum time difference was six ticks of the emulator’s
187.5 MHz scheduler. The comparison validates the replay against that
emulator. Hardware timing remains a separate measurement. In an independent
Swamp drone encounter, 30 matching moves still took 90–91 modeled retraces
versus 120 on the console when only the original microcode supplied the timing.

A separate FIFO model charged clipped drawing work using rates measured on
real hardware for large rectangles and allowed pending commands to stall the
RSP. A variant grouped horizontal memory accesses into eight-pixel spans.
The span variant produced three retraces in 158 of 160 bog intervals and four
in two. Neither rectangle timings nor this simplified implementation
establish the cost of JFG's triangles, texture loads or shared RDRAM access.
Varying isolated RSP DMA costs separately changed mean main-task duration
from 31.26 to 31.38 ms using the measured transfer-length slope and to
32.04 ms when the entire published intercept was applied to each transfer.
Raw task counters on the console would distinguish time spent in the RDP
pipeline and command buffer from time spent waiting for the CPU to service
the interrupt. The main tasks of 12 native snapshots averaged 233 texture
block loads and 530 KB of texture data. Charging these loads at one 64-bit
word per RCP cycle and retaining a pending command-buffer pointer until
its previous transfer was accepted produced 155 three-retrace and five
four-retrace intervals. The texture cost is a peak-bandwidth scenario.
The console counters are needed to measure the cost under contention.
[Nintendo texture transfer description](https://ultra64.ca/files/documentation/online-manuals/man/pro-man/pro13/13-09.html).
[SGI command-buffer specification](https://ultra64.ca/files/documentation/silicon-graphics/SGI_Nintendo_64_RSP_Programmers_Guide.pdf).
[RDP hardware measurements](https://github.com/Thar0/RDP-Timing-Tests/blob/a81ced93b28d51b920b5f9470d0bcc5f03726ae4/README.md).
[SP DMA measurements](https://www.hcs64.com/dma.html).
[Nintendo on short triangle spans](https://ultra64.ca/files/documentation/online-manuals/man/pro-man/pro12/12-01.html).

On 38 graphics-task inputs from the native renderer and original-ROM
emulator, an independent CEN64 scalar/vector pipeline produced the same
command lengths and leading geometry words as the first implementation.
On 12 native main tasks it averaged 28.29 ms with immediate SP DMA and
28.54–29.40 ms in the three queued DMA controls. Both cores leave a
substantial gap to the console scheduler observation. They cannot determine
the raw hardware RDP time. A faster Ares recompiler trial preserved all
24 break PCs and status results with up to 0.58% task-duration difference
from the full-machine benchmark. In the bog this ran at 50.73 ms wall
per 50.15 ms modeled update and reproduced the three-retrace result.
With the recorded final notification, the faster implementation ran
at 67.43 ms wall per 66.86 ms modeled update. Its four mean modeled
phases were 32.75 ms before the graphics wait, 18.22 ms in the wait,
6.46 ms until VI sync and 9.43 ms in VI sync. The corresponding console
phases were 34.17, 16.21, 6.19 and 10.29 ms. There were 800 RSP and
320 RDP handlers in the 160 intervals, versus 801 and 320 on the N64.
The first 30 ant updates took 2.098 and 2.039 seconds of wall time,
including host execution overhead.
[Independent pipeline source](https://github.com/n64dev/cen64/blob/e0641c8452a3ae8edcd2bf4e46794bb4eaafc076/rsp/pipeline.c).
[Sanitized measurements](../../evidence/swamp-scheduler-timing-20261118.json).

**Reproducing the observations.** In scripts/diagnostics/flight_timing,
use the same profile flag with build_cart.py and capture.py. Use
`--workload` for one row per update, or `--task-counters` for individual
graphics and audio task segments and RDP callbacks. The builder requires
the verified private US v4 image. By default, arm the reader before
powering on the console. To start another window in an already running
instrumented game, use `--current-boot` with the same capture profile.
The receipt records the starting sequence and any losses since attachment.
In the US native diagnostic build, set `JFG_GROUND_TIMING_TRACE`
to a private TSV path and `JFG_GROUND_WORKLOAD_TRACE=1` to record scheduler
events. Run workload_analysis.py on the physical workload events.csv to reproduce
the first 160 intervals, or select another window with --first-seq and --intervals.
The task-counter image and decoder were verified against 986
consecutive original-ROM emulator events. The complete sample paired all
318 DP callbacks, including graphics tasks split by audio. The fixture
reported zero texture-busy counts and 112 implausible pipeline deltas.
On an identical neutral-input emulator route the v4 frame-only,
per-update workload and individual-task recorders all produced the
same 159 consecutive three-retrace intervals. Their means ranged from
50.1442 to 50.1463 ms per update. This tests recorder overhead in that emulator.
Task counter magnitudes and overhead on the N64 still need a physical
task recording. The workload decoder also
recovered all 1,144 records from the physical USB snapshots. Keep games,
saves and per-frame data private. [Nintendo counter definitions](https://ultra64.ca/files/documentation/online-manuals/man-v5-2/allman52/n64man/os/osDpGetCounters.htm).

## Symptoms, cause established so far and scope

The existing Original output setting does not select original simulation timing.
Native Play uses the host clock in both Original and higher output modes.
Measured flying motion previously advanced around 30 updates/second in both,
versus approximately 19-20 in two original-ROM EmuHawk encounters. This mismatch
predates the new elapsed-flight adapter.

The new adapter stabilizes the shared flight/death class around a three-VI
reference in all Native Play modes. Its twelve copied-profile replays and
component checks passed, but that is not a claim of 1:1 original behavior.
Original currently also receives the adapter. Removing it alone restores the
old speed-up; it does not satisfy the owner's requirement.

Investigate mode selection, CPU/OS/device clocks and the available instruction-
timed reference path. Compare original ROM and Original output on matched input
and state. Do not substitute a constant 20 FPS cap or reference speed multiplier
for original timing. Preserve unrelated approved work, original ROMs/saves and
the same production investigation/counters. All work stays local.

## Evidence and validation limits

Prior evidence: [flying-enemy timing](github-flying-enemy-speed.md), including
original live-motion equivalence by update, different elapsed-VI pacing, and
the stable-reference candidate's finite checks. The original-ROM emulator is
EmuHawk 2.11.1 with Angrylion/cxd4, not a physical-hardware measurement.

New private evidence root: original-mode-parity-20261027.
Runtime, phase/cadence comparisons, attempted remedies and failures will be
recorded below. Exact game-wide or physical-hardware parity is not yet established.

## Fresh Original / high-refresh clock comparison

The initial probe phase changed no runtime source or clock policy. Five
instruction-timed native probes completed at 4,500 retraces, and two new
original-ROM EmuHawk captures completed with 600 post-entry retraces.
The first native run reused an earlier input export; the following four use
the new per-poll exports in matched Original/custom-120 pairs.

All 4,939 compared live flight position/velocity states and their relative VI
timings agree exactly between Original and custom 120 when both use the same
instruction-timed reference clock. No elapsed-flight adapter event occurs.
This supports separating presentation rate from simulation; it does not
qualify normal Play, real display smoothness, all actors or audio behavior.

Against Mupen64Plus, all 1,153 common movement states agree exactly by update.
Their elapsed-VI spans do not:

| Scene / actor | Mupen64Plus VI span | Native reference-clock VI span |
| --- | ---: | ---: |
| Tawfret / 801c2d40 | 612 | 653 |
| Tawfret / 801c34a0 | 594 | 637 |
| Tawfret / 801c3c00 | 573 | 616 |
| Goldwood / 801c4710 | 601 | 632 |
| Goldwood / 801c49c0 | 581 | 613 |
| Goldwood / 801c4c70 | 564 | 592 |

Spans cover each actor's common movement sequence, not necessarily the exact
600-VI entry window. The fresh-input rerun reproduces the Tawfret differences;
stale input export alone does not explain them. The native reference spans
are approximately 5-8% longer. There is no justified scalar/cycle retuning from
this comparison alone.

Machine-readable summary:
[clock comparison](../../evidence/original-mode-clock-comparison-20261027.json).
Private evidence: fresh-clock-comparison.json, fresh-clock-results.json,
initial-clock-comparison.json, fixture-alignment.json and original/native
logs under original-mode-parity-20261027. Earlier failed or superseded trials
remain preserved.

## Emulator accuracy and corrected interpretation

Earlier conversational wording called the difference a confirmed original-N64
timing bug. That was too strong: these tests establish a discrepancy with the
specific emulator configuration, not which clock reproduces physical hardware.

EmuHawk is a frontend with multiple N64 cores. Our measured reference uses
Mupen64Plus, not Ares64. The selected accurate graphics/RSP plugins do not
establish cycle-exact CPU, memory, RDP or interrupt scheduling. Mupen's
instruction-cycle model and N64 console-verification history justify treating
it as a repeatable emulator reference with an unmeasured hardware error bound.
Do not label it arbitrary or useless; retain its detailed logical-state
evidence and explicitly identify its core/configuration.

Our instruction-timed path also uses a modeled cost system, including
ares-derived CPU/cache costs in original_timing_fast.h. Its name and passing
selected-state tests do not certify physical hardware timing. Differences
between it and Mupen64Plus are not by themselves a reason to tune either.

Primary references:
- [BizHawk 2.11.1 core selection](https://github.com/TASEmulators/BizHawk/blob/2.11.1/README.md#cores)
- [Mupen64Plus dynarec cycle accounting](https://github.com/mupen64plus/mupen64plus-core/blob/master/doc/new_dynarec.mediawiki#cycle-counting)
- [TASVideos console verification and N64 timing limits](https://tasvideos.org/ConsoleVerification/Legacy/Guide)

The dynarec document describes that implementation's model; its historical
constants are not a measured claim about our installed BizHawk fork.
The TASVideos guide describes verification constraints, not a quantitative
error bound for our JFG captures.

## Hardware follow-up and compatibility decision

The owner has an N64 and North American cartridge, without capture hardware
or a flashcart. Begin with repeatable stock-cartridge footage, optionally
filming the TV at high camera frame rate. This can test the large reported
speed difference; it cannot establish small per-VI or internal cycle equality.
Match scene, character, aspect, enemy starting state and controller activity.
Preserve the original video and real capture rate; repeat the encounter.

If internal timing remains necessary, a USB development flashcart could run
an instrumented local ROM without motherboard probing. Log compact VI/update
counters and selected actor state into a bounded RAM buffer, then retrieve it
after the interval. Measure instrumentation overhead against an unmodified
baseline before drawing conclusions. USB debug capability is documented by
[SummerCart64](https://github.com/Polprzewodnikowy/SummerCart64); no device
purchase, ROM modification, schematic build or hardware test has occurred.

Controller-port capture measures input polls, which are not automatically
physics updates. Direct RDRAM/cartridge bus probing is not a prerequisite for
this gameplay-speed question. Any future electrical schematic must identify
the actual board/device and signal levels before use.

The existing local elapsed-flight candidate remains available with its prior
finite qualification. It is not a solution to the newly stated exact Original
requirement. Neither a default switch to the reference clock nor removal of the adapter
was implemented: the former still lacks hardware/performance/audio qualification,
and the latter restores the earlier emulator mismatch.
Original parity remains open, with no release, closure or hardware-match claim.

Transferable lesson: distinguish logical update equivalence, elapsed guest
retrace timing, displayed frame cadence and physical-hardware timing. A result
in any one category cannot silently certify the others. High-refresh output
can share a simulation clock; separately test its rendered interpolation and
normal Play behavior before changing the default policy.

## SummerCart64 gameplay capture, November 17

The owner received the SummerCart64 for the NTSC console. Firmware 2.20.2
responds over USB. The host read back the menu, stock USA image and the separate
private capture image from the card and verified their hashes. Hardware
gameplay verification is pending.

The candidate records one sample on return from the game's frame-sync routine.
It reads the VR4300 Count register, libultra's retrace counter, the main-loop
call counter, scene and mode, the game's returned update rate and selected
video policy, and VI scanline and origin registers. A sequence number, boot tag
and final commit word let the host detect missing or partially written records.
The PC saves raw snapshots and CSV events privately. Timing uses adjacent
on-console samples within the same scene and mode. The scanline and VI origin
describe register state at sampling time. The sampled main loop and frame-sync
events alone cannot identify individual enemy updates or distinct images shown
on the TV.

The first capture build reserved 1,536 bytes at the beginning of the main
heap. Its copied-profile emulator route stalled at the title screen after
493 frame-sync returns. The guest fault context recorded a floating-point
exception in the collision-height routine. The cause of the invalid operand
is unresolved. That build was withdrawn from the card.

The replacement uses Expansion Pak memory above both game heap limits and
installs the two hooks in resident code during boot. The original game and
capture builds use the same heap layout. The copied-profile stock and v2
emulator runs both reached room 125 in gameplay at field 1806 and completed
the next 120 retraces. This qualifies that route with the cartridge output
inactive in the emulator. The N64 writer skips publication when the PI bus
is busy. Timing conclusions still require a live trace, checks for gaps and
a matched control for observer overhead.

USB preflight read 4,352 bytes from the cart. The PC decoder checks covered
partial records, sequence gaps and Count wraparound. The v2 image on the card
matched the build byte for byte.
An instruction-level fixture also ran the assembled boot loader and both
hooks against a mock cartridge buffer. The reader recovered coherent records
across a ring wrap and detected a deliberately skipped busy-PI sample.

Private evidence and tools are under
`D:/JFG-private/summercart-timing-20261117`.

### Physical v2 capture stops when opening save selection

The owner booted the private USA v2 recording image on the NTSC N64,
reached the opening screen and chose Play to open the save slots. The display
went black at that transition. This blocks gameplay timing capture on the
reported route. The earlier emulator run used a copied save fixture and had
the cartridge writer inactive, so it did not exercise the same conditions.

The PC received 558 consecutive frame-sync samples over 19.724 seconds.
Samples 493 through 558 were in mode 3, room 349. Each of the last 30
intervals spanned two retrace callbacks, with a median of 33.430 ms.
The last received sample was at retrace 1202. The recorder reported zero
USB errors when samples stopped. The cart subsequently answered a status
query and reported firmware 2.20.2 and FlashRAM 1M. The trace contains
neither an exception context nor a gameplay sample.

The owner repeated the Play transition with the stock USA image on the same
SummerCart and N64. Save selection worked. Only the capture image failed
in this comparison. The two 128 KiB save files read from the card after the
tests matched byte for byte. The cause remains open.

The v3 candidate uses a separate copy of that same save. It keeps the boot
initialization and RAM counters, and skips the per-frame cart writes and
interrupt masking outside gameplay mode 16. The MIPS fixture checked that
five menu/loading modes left the cartridge buffer unchanged, then decoded
gameplay records and a skipped busy-PI sample across ring wrap. The v3 ROM
and its private test save both matched their SD readbacks.
Using private copies of the save read from the cart, stock, v2 and v3 entered
opening room 349 and then mode 24 at the same sampled emulator fields
(1170 and 1302). Mode 24 persisted through field 1362 for all three.

A RAM-backed mock of a responding cart with one extra initialization
instruction produced repeatable guest exceptions in a v2 fixture. When the
mock retained the deployed instruction layout, both an active v2 writer and
a v3 writer reached mode 24. These emulator fixtures lack physical cart and
PI transfer timing. The hardware run supplied no exception context, so the
fixture fault cannot identify the hardware cause. Private results are in
`save-transition-1h/writer-controls.json`.
On November 18 the owner tried v3 on the same N64. Play opened the slots and
the owner selected a save. During the opening cinematic, the game crashed
as Juno took a sip of his coffee. The owner never reached playable movement
and kept the console powered on with USB connected. This confirms that v3
passes the previous failure point and still prevents gameplay capture.
The stock comparison covered save selection. Stock playback through the
coffee scene under the same conditions has not been checked in this run.

The PC reader had already stopped when the guarded job exited at 00:28
Eastern. Its v3 events file contains only the CSV header, and the raw
snapshot file is empty. This run provides no exception context, last
recorded cinematic event or gameplay timing. The v3 writer's gameplay
filter also means that silence before playable movement is ambiguous.
The coffee-sip scene is the reproduction landmark for the next capture.

At 00:42 Eastern the owner-approved read of the still-powered cart recovered
all 4,352 bytes of its timing buffer on the first USB attempt. The recorder
header was valid, with boot tag `018017d9` and published sequence zero.
The four coherent slots bearing another boot tag were excluded. No committed
record belonged to this boot. The snapshot confirms boot initialization and
provides no timing for the cinematic or location of the fault. V3 does not
export fault context. The next diagnostic target is the CPU fault location
if the same cinematic freeze triggers the game's exception handler. The
private raw snapshot and decoded report are in
`summercart-timing-20261117/frozen-intro-20261118`.
The owner approved one replay with `JFG Fault Diagnostic.z64`. The ROM and
separate save matched their SD readbacks before the N64 was powered on for
the replay. The PC reader saved the pre-launch buffer and was listening
before the launch instruction. This build can capture the saved CPU thread
context if the kernel processes a fault while the cartridge interface is idle.
Private evidence is in `summercart-timing-20261117/diagnostic-replay-20261118`.

The owner repeated the intro and reported the freeze at the same coffee sip.
At 00:49 Eastern the reader captured a committed `JFGF` fault record for
the new boot. Thread 3 had saved EPC `0x80020e20`, Cause `0x8000000c`
and return address `0x80020e1c`. Live BadVAddr was `0x0000006c`. The
Cause indicates a TLB store exception in the branch delay slot, placing the
faulting instruction at `0x80020e24`. The upstream cause of that address
remains open. See the [NEC VR4300 manual, chapter 4](https://bitsavers.computerhistory.org/components/nec/mips/1995_NEC_VR4300_MIPS_RISC_Microprocessor_Users_Manual.pdf).

The PC saved the 4,352-byte fault snapshot before power-off. There were
150 successful USB reads, zero read errors and zero gameplay timing rows.
The raw bytes and decoded thread context are in `fault-ring.bin` and
`fault.json` in the private diagnostic replay directory above.

The faulting instruction stores the result of `trackLightAdd` into offset
`0x6c` of an object-light structure. The retail instructions save the pointer
at `sp + 0x28` before the call and reload it after the call. A store to
`0x6c` implies that this base register was zero. The capture does not
identify which write or instruction caused that value.

The v4 candidate leaves the stock startup, lighting routine and executable
code for the intro intact. It starts the recorder when the game initializes
mode 16. Its two timing hooks use the original stack frames. With the cart
save, the previous emulator fixture faulted in intro room 322 at field 2236.
The v4 fixture reached rooms 324 and 323 at fields 2596 and 3316, matching
the stock replay. The emulator's earlier fault PC differed from the console
fault PC. A seeded Goldwood fixture reached mode 16 in room 125. Tests of
the actual v4 machine instructions verified the 4 MiB and missing-device
paths, register and stack preservation, and decoding across ring wrap with
one busy-PI sample skipped. The seeded emulator replay decoded 43 mode-16
records in room 125. The v4 ROM and separate save matched their SD readbacks.

### Physical v4 gameplay timing, November 18

The owner passed the coffee-sip scene and played on the NTSC N64 with the
Expansion Pak and USB-connected SummerCart. This verifies the capture fix
on the reported route. Both the timing of hook installation and their stack
usage changed in v4, so this run alone cannot isolate which change prevented
the earlier fault.

The receiver saved 1,932 consecutive mode-16 samples over 108.497 seconds
of console time. All CSV rows matched the raw snapshots from this boot.
There were zero missing sequence numbers and zero USB read errors.
The three intervals spanning room-ID changes took 4.145 seconds combined.
The table uses the remaining 104.351 seconds of adjacent, same-room samples.

| Room ID | Same-room seconds | Frame-sync returns/s | Median interval (ms) | 95th percentile (ms) |
| --- | ---: | ---: | ---: | ---: |
| 365 | 5.416 | 18.28 | 50.289 | 66.873 |
| 93 | 27.279 | 14.92 | 66.860 | 83.689 |
| 92 | 9.578 | 19.94 | 50.066 | 50.288 |
| 47 | 62.079 | 19.83 | 50.253 | 50.283 |

Retrace callbacks averaged 59.827/s. Room 93 most often returned after four
retraces. Rooms 92 and 47 most often returned after three. The counted stage
calls tracked the frame-sync returns in each same-room sample group. These
rates describe game-loop cadence on this route. A distinct displayed-frame
count or a comparison against the recomp requires separate evidence.

Private evidence is in `summercart-timing-20261117/v4-validation-20261118`.
`events.csv` and `snapshots.gz` contain the decoded samples and raw readbacks.
`metrics.json` holds the room summaries. `physical-verification.json` records
the cross-check, hashes and room-boundary intervals. The v4 build and the
reusable manual recorder are in the adjacent `coffee-repair-20261118/v4` directory.

Private capture `v2/captures/20261118T045355.737260Z` holds the events and
raw snapshots under the evidence directory above.

## Goldwood scope comparison, November 19

The NTSC-U measurements sample return from the same game routine on both systems. The console rates use elapsed CP0 Count. The recomp rates use elapsed host time in normal Play. Each cell uses adjacent returns within one contiguous mode-16 room. It excludes the interval that crosses a loading boundary.

| Room | N64 updates/s | Recomp Original | Recomp 120 FPS | Recomp starting point |
| --- | ---: | ---: | ---: | --- |
| 365 | 18.28 | 29.92 | 29.81 | New file, confirmed Goldwood destination |
| 93 | 14.92 | 29.91 | 29.78 | New file, confirmed Goldwood destination |
| 92 | 19.94 | 29.90 | 29.46 | Copied checkpoint, scripted stick |
| 47 | 19.83 | 29.90 | 29.14 | Copied checkpoint, scripted stick |

The original console route passed through the two travel scenes and then both playable rooms. The copied-checkpoint comparisons establish room-level cadence. The earlier console trace lacks stick, camera and player position, so those rows cannot establish matching player speed. Native 120 FPS is the presentation setting. Some checkpoint runs overlapped diagnostic build or emulator qualification. The independent native room windows and retrace distributions are retained in the [measurement data](../../evidence/goldwood-scheduler-timing-20261119.json).

The first neutral new-file attempt completed the opening movie and waited at the planet selection screen. It contributed no Goldwood timing samples. A subsequent replay supplies the destination confirmation. The permanent simulation policy remains open.

The later physical first-door run captured both Juno and graphics completion. In room 47 the console updated 19.94 times per second during the held-stick window. Normal Play in Original updated 29.91 times per second, with shorter movement steps and nearly identical steady running distance. The final graphics callback came 42.16 ms after the previous sync return on N64 and 17.96 ms on the Original recomp. The observed callbacks are a reference for the pending workload model. [Goldwood player and scheduler measurements](../../evidence/goldwood-door-motion-20261119.json)

## Original N64 image capture, 21:27:49

The owner confirmed that this roughly 71-second, 1280x720 Goldwood-combat
capture is from their physical N64 with the North American cartridge and is
timed correctly. It is an original N64 image capture and can be used for
elapsed-event comparison. No new phone capture is required to begin that
analysis. Two further hours were approved for this work.

The file is encoded at 120 FPS; sequential decoding yielded 8,545 images
through timestamp 71.208 seconds. Its recording frame rate does not establish
the game's simulation or rendering rate. After suppressing small compression
changes, whole-image differences yielded approximately 13-20 substantial
changes/second in ten-second windows. This remains an image-change estimate,
not an internal physics-update or VI count.

Use visible flight/death events and elapsed durations, with start/end
uncertainty and matched starting conditions recorded. Camera activity, effects,
frame conversion and repeated images limit exact per-frame conclusions.
The original capture's hardware provenance and correct playback timing are
owner-confirmed; exact runtime timing parity still needs a valid event comparison.

Private evidence: original-mode-parity-20261027/video-review, including the
input hash, timestamped extracts, frame-difference table and updated source
confirmation. Further comparison evidence is under n64-flight-comparison-20261027.
The original image capture is unchanged.

The initial extractor lacked OpenCV; a first isolated installation encountered
the user's pip user-install default. A private D-drive tool directory with pip
isolated/no-user resolved that tooling issue. Both failed receipts are retained;
no product dependency or game installation changed.

## Diagnostic ordinary-Play qualification

A private, explicit JFG_DIAGNOSTIC_REFERENCE_PLAY_CLOCK opt-in now allows
testing the existing instruction-timed CPU/OS/device model through ordinary
Play. Unlike the earlier finite probes, this can exercise live input, ordinary
closing and real audio delivery. It leaves the default clock selection
unchanged and rejects a conflicting host-clock override or use outside Play.
The Release build and bounded ordinary-Play checks below pass. This remains
instrumentation for choosing a proper policy, not a hardware-timing remedy or
a release change.

The first ordinary-Play reference attempts were rejected at startup (exit 3).
Normal Play's entry point independently enables native cache/shadow CPU
shortcuts, which correctly require the native clock. The explicit reference
comparison now omits those default CPU shortcuts, including direct SP access,
while retaining independent presentation upload optimizations. Explicit
conflicting native-cache/shadow overrides still fail validation. Failed runs
are preserved.

### Completed ordinary-Play checks and compatibility limits

The second Release build completed seven bounded copied-profile Play sessions:
five diagnostic-reference runs and two unchanged-default clock controls.
All reached their requested room, rendered, delivered real audio through a
muted device, closed normally and exited zero. These are automated finite
runs, not an owner listening or physical-display smoothness signoff.

For room 24, the reference-clock Original/120 pair matched every one of
1,761 common live flight position/velocity states and relative VI timestamps.
The one-sample length differences arose from closing after a wall-time bound.
The flight adapter was inactive in the reference runs. The native-clock
control still exercised it. This extends the earlier probe result to ordinary
Play without establishing a hardware match.

In room 236, both reference-clock output modes recorded two audio underruns
around the level transition and no further increases during the following
30 seconds. The native-clock control recorded zero. The earlier Tawfret
reference run ended with nine underruns; it did not have time-series audio
logging, so their location is not established. This is a measured reason to
retain the opt-in as diagnostic only. Do not change audio providers or hide
underruns merely to declare the clock qualified.

The opt-in rejects malformed zero/long values, a simultaneous host-clock
request, and non-Play use. The first non-Play negative test used the wrong
CLI spelling and only proved CLI rejection; a corrected test reaches the
runtime validator and exits 3 as expected. Default Play continues using the
existing policy. No owner preview, release executable or package was replaced.

Private evidence: n64-flight-comparison-20261027/runtime-reference-play-v2,
normal-play-v2-results.json, normal-play-qualification.json,
room236-play-results.json, room236-audio-comparison.json, and
reference-flag-validation. Three first-build reference attempts were rejected
before gameplay because of the independently enabled native CPU defaults;
their failures remain preserved.

### Matching the physical capture

The original N64 image capture shows the Goldwood room 236 encounter. Its
vine, crates and terrain match the retained original-ROM scene fixture.
Earlier flying-enemy timing tests used room 24, not this encounter. A fresh
neutral room-236 entry contains ground enemies but does not activate the
flying wave at the starting point. A subsequent ordinary-controller route from
copied-save entrance 1 reached
the vine area and activated 14 Galaxian5 actors. The earlier camera-position
fixture remains visual identification evidence only, not a timing reference.

A visible smoking/tumbling enemy around 40.6-43.0 seconds provides a candidate
event for a bounded elapsed-time comparison. The later fine image review bounds onset and impact below; starting
altitude/velocity and camera motion still need to be accounted for. No exact duration or hardware speed ratio is certified.

The earlier automated death case set health to zero at spawn and the tracked
actor fell about 1,681 world units before removal. It is not equivalent to the
physical capture's airborne-to-floor death. Its roughly 3.9-second lifetime
must not be used as a direct timing match for that image sequence.

The instruction model also uses a corrected-Mupen HLE device profile:
reference_device_timing.hpp explicitly disclaims hardware timing and uses
effective RSP task delays. Ares-derived CPU costs plus that profile do not
form a validated physical-N64 clock. Do not retune costs or impose a 20 Hz
cap to fit the capture. The proper Original-policy gate remains matched
hardware events, guest timing coverage, ordinary-Play audio/performance, and
separate high-refresh presentation validation.

### Matched room-236 encounter and final result

The successful controller route starts from entrance 1 and walks through the
clearing to the vine area. It changes no runtime positions, health, velocities
or instructions. All three ordinary-Play replays used its exported input-poll
sequence and the same copied logical Flash. They reached the scene and exited
zero. Original and custom-120 on the diagnostic reference clock agree in all
6,825 common motion states and their relative VI timestamps across 14 flyers.

The original-ROM run took about 15.57 game updates per 60 VIs while the wave
was active, and 14.80 in the final 600-VI window. That last window contains
140 updates with delta 4 and eight with delta 5. These are emulator-observed
game updates, not a measurement inferred from the physical capture's pictures.
They demonstrate load-dependent pacing in the reference encounter and rule
out a constant 20 Hz correction as proof of universal Original behavior.

After matching spawn name, position/velocity and order, 2,332 initial movement
states agree with the native reference path. Selected sequence lengths differ
in elapsed VIs, and some actor state prefixes diverge later. This is not an
all-state equivalence claim. The source comparison is an equivalent local
fixture and controller route, not a replay of physical-controller inputs.

All eleven second-build Play sessions exited normally: the original seven,
three matched-route runs and one further audio observation. The matched-route
reference pair each reported two transition underruns; the native control
reported zero. Additional PCM/scheduler logging reported four, with source
audio present around the gaps, including one louder interval. The measured
pause/resume gaps in that instrumented run were about 83-268 ms. Extra logging
changed the count, so these timings cannot quantify uninstrumented severity.
The capture records queued PCM before muting, not device-loopback audio.
Audio qualification remains open and the default playback path is unchanged.

The physical image sequence conservatively bounds the first sustained visible
tumble at 40.5-40.8 seconds and impact disappearance at 42.8-42.85 seconds.
Those are image-event bounds, not an exact health-zero/death-initializer time.
The controlled local spawn-kill test remains unsuitable for direct duration
comparison. No scalar was fitted to these images.

Private harness failures are retained: invalid/reused checkpoint tags and a
planner command timeout ended initial navigation attempts; the initial walking
route also stopped at scenery. Those are fixture failures, not established
game crashes. The successful alternate entrance removes those blockers.

Machine-readable finite results:
[ordinary-Play comparison](../../evidence/original-mode-play-comparison-20261027.json).
Private data include matched-route-comparison.json, reference-transition-audio-
analysis.json, the unchanged original image capture, and controller/actor traces.

### Actual reference CPU/device source review

The fixture's Core=1 selects the cached interpreter in
[BizHawk 2.11.1 settings](https://github.com/TASEmulators/BizHawk/blob/2.11.1/src/BizHawk.Emulation.Cores/Consoles/Nintendo/N64/N64SyncSettings.cs).
Its common counter update uses executed PC distance, whereas our reference
path uses ares-derived instruction/cache costs.
[Tagged CPU source](https://github.com/TASEmulators/BizHawk/blob/2.11.1/libmupen64plus/mupen64plus-core/src/r4300/r4300.c#L687).

The tagged device code schedules fixed graphics/audio completion delays after
plugin execution.
[Tagged device source](https://github.com/TASEmulators/BizHawk/blob/2.11.1/libmupen64plus/mupen64plus-core/src/memory/memory.c#L1103).
This explains why selecting a detailed rendering/RSP plugin does not certify
cycle-exact timing. It also establishes that the two clock models differ;
it does not assign every observed VI discrepancy to one causal instruction.
No emulator code was copied into the product or timing constant changed.

The owner-facing summary is retained under the private review artifact
JFG-N64-timing-comparison-2026-10-27.txt. Next acceptance work is a matched
physical event/starting-state comparison and reference-clock normal-Play
performance/audio qualification before any Original-mode policy change.
A new phone capture is optional; the existing original N64 image capture is
usable evidence. Exact hardware parity and issue #48 remain open.

### Loading-performance follow-up

Existing baseline tick timestamps narrow the diagnostic audio problem to a
real-time execution deficit during loading: VIs 1750-1800 take 1.250 seconds
at Original output and 1.296 at 120, compared with about 0.836 seconds at the
otherwise sustained VI pacing. After loading, VIs 2000-2600 take 10.029 seconds
in both. These are measured host durations, separate from the earlier
guest-state/VI comparisons; they do not identify all audio causes or quantify
uninstrumented release performance. The native-clock control's transition is
at different VIs and must not be compared using those numeric windows.

An existing direct-SP device-access optimization was tested explicitly, with
all instruction probes retained and no source/default change. Both output
modes exited normally, and each matched all 6,825 common motion states with
absolute VI timestamps against its baseline. The observed final counters
were 26,000 reads and 43,332 writes. The loading window shortened to 1.194
and 1.186 seconds respectively, but both still reported two underruns.
This is an informative failure to solve audio, not a promoted correction.

One additional bounded function-profile run exited normally and captured a
long loading update from VI 1688 to 1809. The profile is valid with no overflow.
Its largest measured self-CPU costs include original thread dispatch/yield
and asset inflate/Huffman-table work. This identifies concrete optimization
targets, not permission to skip guest instructions or assign guessed timing.
Its roughly 2.545-second wall duration includes waits and observer overhead.
It reported three underruns, so it is not an uninstrumented performance sample.

The earlier direct-MI context-mask optimization had a recorded timing-boundary
rejection in [the village investigation](opening-village-and-cutscene-aspect.md).
It was not enabled or modified here. Its existing rejection must be resolved
with original state/event checks before considering it as a shortcut.

The total is now fourteen normally exited second-build sessions, including
the separate PCM and function-profile observations. Exact Original timing and
diagnostic-clock audio remain open. No new gameplay/default-clock fix or
release qualification is claimed. Private receipts:
reference-clock-wall-pacing.json, direct-sp-clock-comparison.json,
reference-loading-cost-analysis.json and the per-run result/request files.

## October 28 exact-cause continuation

The owner approved eight hours to identify the causal timing mismatch, use
additional decompilation and online tools as needed, and review current
VibinToast work under strict original-matching criteria. The production guard,
investigation root and every prior counter are retained. A fresh source pin
and causal CPU/device/scheduler comparisons are in progress. A visually working
upstream enhancement is not accepted as original timing evidence.

Private evidence root: original-timing-cause-20261028. The preceding finite
results and all informative failures remain preserved. No new fix is yet
claimed, and the prior owner preview and original files remain unchanged.

### Recovery, clock and flight-correction isolation

The owner confirmed an Expansion Pak. New isolated Ares64 interpreter and
Mupen runs use 8 MB; both read osMemSize=0x800000, mmExtendedRam=0 and
mmEndRam=0x80400000 in the target scene. The game retains its 4 MB allocator.
The earlier 4 MB fixture is preserved; memory size is no longer an uncontrolled
difference in the new emulator comparison.

Five ordinary-Play runs used the same copied room-125 save and Mupen input-poll
sequence. Each entered the room and exited zero. Private diagnostic switches
independently disable native_frame_recovery_counter and FlyingMotionScope;
absent switches retain the existing default. The adapter integration test now
also verifies that its explicit diagnostic bypass preserves legacy forces and
displacements. No public launcher/profile setting or default clock changed.

In the final 600-VI window, native default, stock recovery, stock flight and
both stock paths each completed 300 viFrameSync returns. The instruction-model
control completed 192: 168 returned delta 3 and 24 returned delta 4. Restoring
the original recovery rule alone therefore does not restore the original load
cadence in this scene. The host-clock path's faster game-update rate remains
the larger cause of the legacy per-call flight speed change. Changing output
presentation FPS does not select the instruction-model policy.

Ares's raw RDRAM samples are not equivalent to function-entry observations:
dirty cache lines can publish different actor fields on separate VIs. The
new private instruction debugger will read cache-consistent state at original
function boundaries. No precise Ares physics rate is inferred from hybrid
raw actor snapshots, and no scalar or device deadline has been fitted.

Private receipts: original-timing-cause-20261028/causal-first-analysis.json,
causal-motion-prefixes.json, the five run requests/results, and the Ares/Mupen
scope and snapshots. The new debugger is pinned separately; its newer core
must not be mislabeled as the existing BizHawk Ares core. The first debugger
configure failed because Windows backslashes were passed as CMake cache paths.
The corrected separate build uses forward slashes; the failure is retained.

### Instruction-level reference tool qualification

The private headless ares-64 debugger is pinned to
HailToDodongo/ares-64 b4ead632f6a983d2e86546a6bba2b7a5c2ccb6c0.
Its unmodified Angrylion bridge did not boot this original ROM: the first
graphics task reached its completion command, but the bridge consumed RSP
DMEM with the wrong byte order. RSP DMEM is byte-big-endian; Angrylion expects
host-order 32-bit words. E9000000 (SyncFull) was seen as 000000E9, so no DP
interrupt completed the task. Interpreter and JIT boot controls reproduced
the same failure. This was a reference-tool defect, not a game/recomp result.

A private 4 KiB word-order mirror now feeds Angrylion at command submission.
Read-only command scanners use the concrete RSP memory reader instead of a
base-class cast that discarded its byte order. Guest RAM, game instructions
and emulated CPU/device timing are unchanged by that adapter correction.
Both observed and unobserved interpreter runs now enter room 125 and complete
900 further VIs. Their entry/final cache-consistent 4 MiB RAM dumps, entry/final VI
counts and final image hash agree exactly. This qualifies probe neutrality
for that fixture, not the newer core's absolute accuracy against hardware.

The original-ROM scheduler, task starts/completions and cache-consistent actor
states can now be observed at instruction boundaries. Earlier boot failures,
the initially incorrect isolated save destination, and probe-build failures
are retained as non-qualifying attempts. No emulator defect was worked around
by forcing a game interrupt or changing a game timer. The RAM comparison covers
addresses 0x00000000 through 0x003FFFFF; it does not compare all 8 MiB, every
intermediate state, or the entire emulated machine.

Private receipts: original-timing-cause-20261028/debugger-dmem-bridge.json,
headless-observer-dmem-check.json, headless-scheduler-first-analysis.json,
mupen-scheduler-first-analysis.json and headless-motion-prefixes.json.

### Causal graphics-work control and cross-core limits

The cache-consistent original-ROM reference and unadapted native runs share
675 initial enemy position/velocity states across three actors in room 125.
The original Ares model takes 890/869/848 VIs for the three observed prefixes;
native Play takes 462/448/434. The instruction-clock diagnostic takes
798/782/761. This directly separates matching movement math from update
frequency. These are finite prefixes, not whole-game equivalence.

The final 600-VI windows contain 151 updates in the original Ares model,
180 in Mupen, 192 in our instruction-clock diagnostic, and 300 in unadapted
native Play. The independent Mupen scheduler observer preserves entry/final
RAM, actor traces and timestep traces exactly against its unobserved control.

A private causal intervention divides only graphics RSP interpreter clock
charges by three. It changes graphics task durations substantially but gives
152 updates versus 151 in the unmodified control. Graphics work alone is
therefore not the principal cadence limiter in this fixture. This modified
emulator is neither an original reference nor a proposed correction. The
default-after-instrumentation control still matches the prior qualified
entry RAM, final RAM and final image exactly.

The native scheduler's fixed graphics/audio SP completion delays are also
different from the Ares model, but that source difference must not be promoted
to the sole cause after this negative intervention. CPU/workload and scheduler
phase differences remain under investigation. Ares CPU profile units are
93.75 MHz cycles; RSP profile units are 187.5 MHz scheduler clocks, divided
by three for physical RSP pipeline ticks. The corrected private unit receipt
preserves the original raw analysis.

The normal-clock original-ROM room-236 route also completed successfully with
the Expansion Pak setting. Its state-aware controller route reaches the same
encounter waypoints, but analog normalization differs between frontends; it
must not be described as identical recorded input. No game-state writes,
fixed 20 Hz substitution, public clock policy change or hardware-exact claim
was made.

Private receipts: headless-motion-prefixes.json, graphics-clock-isolation.json,
mupen-scheduler-observer-check.json, headless-default-after-causal-gate-check.json,
headless-scheduler-analysis-units.json, frame-phase-analysis.json and the
headless236-entry1-route scope/route/trace/snapshots.

### Cause isolated in ordinary Play

The control variable is the simulation clock, not interpolation output FPS.
With the experimental native-Play build enabled, startup sets
native_preview_play = state.play_mode && !reference_play_clock, independent
of the selected presentation frame rate. HostCountClock advances Count from
host elapsed time and deliberately charges no emulated instruction/cache work.
The original viFrameSync still decides when to return from retrace messages,
but its workload now completes on the PC's timescale. Some original flying
motion, death gravity, damping and spin advance per callback. Executing more
callbacks therefore advances the same motion states in less elapsed time.

Local history identifies commit 5c7df1bdee61778590fb3b7baa281958a9167870
(October 12, 2026) as the verified introduction of native ordinary-Play clock
selection in this checkout. This is not a claim about the first project build.
The subsequent elapsed-flight correction addresses speed stability with a
three-VI compatibility reference; it cannot restore the original variable
load cadence. The five-run clock/recovery/adapter isolation above establishes
why removing either that correction or the recovery override is insufficient.

Relevant implementation:
[native Play policy](../../../src/boot/native_boot.cpp),
[host Count clock](../../../include/jfg/boot/host_count_clock.hpp),
[flight adapter](../../../src/boot/flying_motion.inl), and the pinned decomp's
src/gameVi.c::viFrameSync. The per-update instruction result agrees over
the measured motion prefixes; the time between those results does not.

### CPU-cost observation and frame-boundary sensitivity

A private read-only observer applies our existing instruction/cache cost model
to the exact original-ROM interpreter stream. The final observed window has
943,115,734 actual modeled CPU cycles and 939,162,381 parallel-model cycles,
a ratio of 0.9958082. Entry RAM, final RAM and final image match the unobserved
control exactly. This bounds the cost-formula difference in this workload;
it neither proves physical VR4300 accuracy nor supports arbitrarily retuning
CPU costs to one encounter.

The diagnostic native cache observer also preserves 1,635 common actor
samples, their guest values and absolute VI/update timestamps. An initial
comparison incorrectly included host wall timestamps in the state dictionary;
the corrected qualification excludes those observer-dependent timestamps.
A separate heap comparison initially interpreted one logical big-endian dump
as little endian; the room value failed validation. The corrected reader
verifies room 125 and matching principal overlay/actor-list locations.
Both failed analyses and their corrections are retained.

For 232 matching initial movement states of one actor, elapsed guest time
between sync calls has median 4,874,057 original-model CPU cycles versus 4,669,924 in
the native instruction diagnostic (excluding the first sample). Three NTSC
video intervals are near 4.69 million CPU cycles. A modest work or scheduling
difference can therefore change a three-VI update into four. Matching this
one actor does not imply that all other actors, elapsed timers, random state
or rendering work are identical. The numbers are not a fitted timing rule.

The original-ROM references themselves differ: the final room-125 window has
151 updates in the pinned newer Ares interpreter and 180 in Mupen64Plus, versus
192 in the native instruction diagnostic and 300 in unadapted native Play.
A loaded room-236 route in Ares has 128 updates over 600 VIs, while the earlier
Mupen route has 148. The routes use the same encounter waypoints but different
frontend analog normalization. No core is declared hardware-exact solely
because its output is closer to the recomp.

The native device model currently schedules graphics/audio SP completion at
fixed 1,000/4,000 Count ticks. The original-ROM Ares interpreter executes the
microcode. Private causal task-duration experiments distinguish this source
difference from its measured effect; an early audio intervention failed to
accelerate most audio work because microcode overwrote the DMEM task header.
That negative result is inconclusive and is retained. The corrected experiment
latches task type when the CPU starts it and activates it when SP halt clears.
No experimental emulator timing is a candidate product correction.

Private receipts: instruction-cost-differences.json,
headless-cost-observer-check.json, native-cache-observer-qualification.json,
reference-heap-layouts-corrected.json, matched-motion-work-analysis.json,
rsp-work-causal-analysis.json and the corrected latched-RSP controls under
original-timing-cause-20261028.

### Corrected device intervention and non-idle stage results

The corrected task-type latch materially changes the intended work. Mean audio
task duration falls to 37.17% of control in the audio-only run. Graphics and
combined controls also materially shorten their target tasks. The final
600-VI update counts are 151 unchanged, 150 audio-only, 152 graphics-only,
and 156 combined. Fixed native SP delays remain an approximation, but shortening
RSP work by itself does not account for the diagnostic native clock's 192
updates. These causal emulator modifications are not fixes or timing presets.

The detailed stage observer separates the known CPU idle loop from active
guest work. In the matched first-actor prefix (samples 1 through 199), mean
inclusive non-idle main-update cost is 4,772,164 CPU cycles in Ares and 4,543,451
in the native instruction diagnostic. Idle time is about 1,261,062 versus
759,822 cycles per update. Both active work and scheduling phase therefore
differ; the larger full-update duration is not all active CPU work.

Selected-stage results do not identify a large missing shadow calculation.
Shadow generation is about 143,175 versus 148,154 cycles and its filter about
141,808 versus 144,371. Object-update and track-draw work are higher in the
original-ROM trace, while native graphics submission is higher. Nested
inclusive rows cannot be added together. The compared actor's movement states
and the sampled number of flight/animation-matrix calls match, but other
game state and returned elapsed-VI values differ; this is not a full-world
same-input CPU replay or proof of one missing instruction.

The original observer again preserves the complete captured 4 MiB RAM range
at entry and exit, plus the final image.
The native observer again preserves all 1,635 common actor samples and their
absolute VI/update timestamps. Raw instruction-count distributions from the
earlier stage report must not be compared directly: the native idle optimizer
advances the modeled loop without individually executing every idle instruction.
A parser initially consumed the TSV header as an event; filtering event kinds
before numeric decoding corrected it. No rerun was needed for that analysis
error, and the failed script/log remain preserved.

Private receipts: latched-rsp-causal-analysis.json,
latched-control-qualification.json, stage-detail-analysis.json,
detail-observer-qualification.json and native-detail-observer-qualification.json.
The compact [public evidence summary](../../evidence/original-timing-cause-20261028.json)
contains counts, hashes and qualification limits, without ROM/game assets.

### Compatibility conclusion and remaining acceptance

Original simulation and output presentation need separate explicit policies.
Original must preserve the original update path and a qualified virtual
CPU/device/scheduler clock. Higher presentation rates can interpolate those
same states without changing their VI schedule, as the existing paired
Original/120 probes demonstrate. This conclusion does not require increasing
game simulation to 60 Hz or imposing a universal 20 Hz cap.

The available diagnostic clock is not ready to become the default: it still
differs between reference cores and has measured loading-time audio underruns.
A proper follow-up must qualify its scheduling and host execution performance,
retain original per-call math in Original mode, and compare matched low/high
load routes and transitions. Any high-refresh compatibility timing improvement
must be identified separately from Original fidelity. Matching another
recomp's stable rate is insufficient; see the
[immutable Toast source review](../../upstream/toast-timing-review-2026-10-28.md).
No production clock switch, arbitrary device delay, public preview replacement,
commit, issue reply or release is part of this causal investigation.

### Validation and disposition

The native diagnostic build succeeds. Existing host-clock, reference-event,
original-timing-runtime, original-timing-fast, flight-math and adapter checks
pass after rebuilding their targets. The explicit adapter-bypass integration
check and invalid private-clock option checks also pass. Profile arithmetic
receives its existing focused check after the added diagnostic stage fields.
These are bounded implementation/observer checks, not a final hardware-parity
or release verdict.

The primary ordinary-Play speed-up is explained and reproducible. The separate
instruction-clock approximation still needs qualification and loading-audio
work; it has not been silently selected for the public Original setting.
All earlier results and limitations are retained. Artifacts and copied saves
remain on D:, source changes are local, and no GitHub actions were taken.

## October 28 five-hour research renewal

The owner explicitly renewed research for five hours after the preceding
guarded run closed. The same production investigation, root, accumulated
charges and counters are preserved; one additional bounded job is admitted.
The initial source hashes match the preceding handoff. Existing source,
captures and original saves remain intact, with fresh evidence under
original-timing-research-20261028.

The next phase checks conservation between modeled CPU costs and virtual Count,
then separates equal-input function work from elapsed-VI-dependent world state.
The prior stage averages compare equal selected actor motion, not an identical
whole-machine execution. Neither those averages nor a closer reference rate
justifies a global CPU multiplier. Instruction-clock loading-audio qualification
also remains open. No GitHub posting or default Original-clock switch is
authorized by a successful diagnostic alone.

### Renewed research: conserved clock, causal costs and hardware expectations

The bounded native capture conserves its modeled clock: every observed interval
has twice the Count delta within one CPU cycle of its cost-counter delta, the
expected half-tick rounding. No unknown modeled cache operations appear.
This rules out lost accumulated time in that capture, not missing hardware work.

Applying the native cost formula to the actual original-ROM Ares interpreter
changes the final 600-VI count from 151 to 152 when enabled from boot, and leaves
it at 151 when activated in room 125. The latter preserves 675 initial enemy
motion states, with their spans differing by one VI. Count-flushing instructions
keep their original cost. The unchanged control again matches the captured
4 MiB entry/final RAM and final image. This small formula difference does not
explain the native instruction run's 192 updates.

A separate synthetic conformance probe finds a real accuracy limitation shared
with the Ares-derived model: isolated warm-cache loads/stores are charged two
CPU cycles, whereas the published hardware tests expect one; an independent
instruction after a load is also overcharged. A dependent load/use pair can
agree coincidentally because the model applies the extra charge to every load.
Operand-sensitive floating-point early completion is likewise absent. These
are source-derived hardware expectations, not a new local console measurement
or execution of the complete test ROM. Integer multiply/divide controls agree.
No global timing multiplier or default clock switch follows from this finding.

Reference: [nemu64-test timing tests at the pinned revision](
https://github.com/thelemmy/nemu64-test/blob/9a8b9f7d94ee2f6f57d7feed70c98c22cdc30e6c/src/tests/timing/mod.rs).
Private receipts: clock-cost-conservation.json, cpu-cost-causal-analysis.json,
and timing-model-hardware-cases.json under original-timing-research-20261028.

The first standalone conformance compile lacked the standard declaration for
abort; adding the missing C library include corrected that harness failure.
The failed compile and corrected build are both retained; runtime source and
timing formulas were unchanged by the harness correction.

### Renewed research: guest-thread attribution and RSP saturation

Per-function elapsed measurements included audio and scheduler work that ran
while the game thread was suspended. A read-only owner tracker changes
at original ERET boundaries; after removing other owners, mean main-update
cost over matched enemy states 1–199 is 3,918,692 original-core CPU cycles
versus 3,865,993 native modeled cycles, a 1.35% difference rather than the
earlier inclusive 4.8%. Kernel work preceding ERET is still attributed to
the previous owner in this first measurement. Nested functions are not
additive, and matching one enemy does not assert identical whole-machine
state. The original 4 MiB entry/final RAM and final image remain identical;
1,635 common native actor samples retain state and absolute VI timing.

A stronger private intervention divides RSP compute charge by 64, retaining
fractional remainders, actual microcode execution, CPU timing, and DMA delay
formulas. It changes neither the ROM nor runtime defaults. Graphics-task
mean observed launch-to-SP-interrupt duration falls to 4.34% of control.
Dividing both task classes reduces audio duration to 7.50% and graphics
to 4.36%. Control still has 151 updates in the final 600 VIs; graphics-only
has 160 and both have 162, compared with 192 in the native instruction-clock
diagnostic. Thus RSP work contributes, but even this extreme intervention
does not reproduce the native cadence. This is a causal experiment, not
a proposed hardware model or a fitted task delay. Startup task type zero
is outside the classified steady-state comparisons.

The analysis originally wrote valid measurements and then failed an obsolete
divisor-three assertion key. A separate corrected validation uses the actual
graphics/both cases and preserves that failure. The default private core's
4 MiB entry/final RAM and final image are unchanged.

Private receipts under original-timing-research-20261028:
stage-thread-analysis.json, native-stage-thread-qualification.json,
stage-thread-observer-qualification.json, rsp64-causal-analysis.json,
rsp64-analysis-validation.json, rsp64-default-qualification.json.

### Aligned windows, complete CPU accounting and loading transport

A further observer separates exception entry through ERET as a kernel owner.
All 920 original and 1,266 native frame-sync snapshots conserve the cumulative
CPU clock exactly across the owners. The selected game thread's own mean
main-update cost is 3,882,981 versus 3,837,491 cycles (about 1.17%); audio,
scheduler, other OS threads and idle waiting account for the rest. The
unchanged original 4 MiB RAM/image and 1,635 common native state/VI samples
qualify the observer, not the timing model.

**Comparison-window correction:** the earlier 151-versus-192 final-600-VI
numbers describe each run's own endpoint window. The native capture was longer,
so those are not the same elapsed portion of gameplay and must not be quoted
as a controlled speed ratio. With both anchored to the first matching enemy
state, the complete elapsed-VI window 300-800 contains 125 original-core
updates and 140 native instruction-clock updates. The earlier nominal
300-900 comparison included seven VIs beyond the original capture and is
superseded. The same first 232 motion states take 890 versus 798 VIs;
that matched-state observation is unaffected. Earlier
RSP and CPU interventions remain within-run comparisons with equal duration.

The existing optional fiber transport preserves 4,011 common actor states
and absolute VI timings against OS-thread transport in the copied room-236
loading route; the 120-FPS comparison preserves 3,997 common samples.
Loading VIs 1750–1800 improve from 1.272 seconds to 0.929 (Original) and
0.952 (120 FPS), compared with approximately 0.836 seconds of guest time.
Audio underruns fall from two to one, with no overruns. Adding the existing
direct-SP access option still leaves one underrun in Original and 120.
A separate run with the gameplay trace completely absent also has one
underrun. Logging is not the sole cause. These are finite diagnostic
comparisons, not release performance guarantees or authorization to change
defaults.

The original audio-frame CPU calls are being measured next to distinguish
different sample work from different interrupt/cache scheduling. No arbitrary
CPU multiplier, fixed-rate replacement or default clock/transport change
has been made.

Private receipts: thread-total-analysis.json, stage-kernel-analysis.json,
thread-total-observer-qualification.json, native-thread-total-qualification.json,
aligned-timing-windows.json, loading-transport-analysis.json,
loading-combined-analysis.json, loading-combined-runs.json.

### Equal audio work and causal device-time result

In the fully covered elapsed-VI window 300-800, both the original-ROM core
and native diagnostic call the audio-frame generator 250 times with 736
samples each (184,000 samples), next-frame count two, and DAC rate 2210.
Mean own CPU cost is 348,723 versus 340,805 cycles. Different sample
production is not the cause in this capture. Cache/writeback and interrupt
ordering still differ; these are not sample-for-sample audio-output hashes.

The original-ROM core with the native CPU formula and RSP compute divided
by 64 produces 135 updates in the same window. Also dividing SP-DMA delay
by 64 produces 137. Dividing both compute and DMA delay by 2048 produces
141, compared with control 125 and native 140. Original microcode and DMA
contents still execute. This is a private causal intervention, not a proposed
clock, fitted multiplier or hardware reference. The native runtime currently
completes graphics tasks after 1,000 Count ticks and audio after 4,000, with
DP at the graphics deadline. Omitting most original device execution time
therefore explains a substantial part of the diagnostic cadence discrepancy.
A separate device-only run checks independence from CPU-cost substitution.

The unchanged control again has matching captured 4 MiB entry/final RAM and
final image. The first combined runner omitted the mandatory CPU-cost trace
and correctly aborted before gameplay; its failed files are preserved.
The corrected runner supplies that observer and uses separate directories.

The loading profile with both fiber transport and direct SP access still
contains 80,964,518 guest instructions across main-update VIs 1688-1809.
The observed host duration is 2.131 seconds with instrumentation, compared
with 2.545 in the earlier instrumented OS-thread profile. These are profiling
runs, not release benchmarks; an uninstrumented diagnostic still had one
loading audio underrun. The largest remaining self host-cost entries include
decompression and guest scheduling. No default transport switch is qualified.

### Hardware and upstream implementation limits

The NEC VR4300 manual describes a one-cycle load-use interlock and separate
store/cache-busy interlocks (printed pages 41-42). Thus replacing every
cache-hit charge with zero would be another approximation, not the proper
general repair. The independently published nemu64-test cases above expose
this distinction. Attempts to download the manufacturer's PDF mirrors failed;
the manufacturer's manual text was read through a mirror:
[NEC VR4300 manual, June 1995](https://manuals.plus/m/c715b005609cb524eac30be04209da9e3d2a168bee77d6662b81dc5561e014ce).

The pinned N64Recomp RSP generator intentionally reports DMA as completed
and ignores yielding in its generated COP0 handling:
[RSPRecomp at ffb39cdad1da](https://github.com/N64Recomp/N64Recomp/blob/ffb39cdad1da5de07eaaa48bd1db4a89a7986771/RSPRecomp/src/rsp_recomp.cpp).
Its functional execution facilities do not supply original task timing by
themselves. A proper Original clock must account for actual workload,
DMA/status transitions, yielding, and the original CPU scheduler; importing
that tool alone or assigning one delay per task type would not establish
native parity. No upstream implementation has been copied in this phase.

Private receipts: audio-frame-work-analysis.json,
device-saturation-analysis.json, device-saturation-default-qualification.json,
device-saturation-correction.json, fiber-loading-cost-analysis.json,
rsp-task-workload-analysis.json. Production timing formulas and default
behavior remain unchanged; Original parity remains open.

### Device-only and matched-boot confirmation

With the CPU model unchanged, the near-instant RSP/DMA intervention produces
136 updates versus 125 in the complete elapsed-VI 300-800 window. A second
intervention preserves normal boot and early gameplay, then activates after
absolute VI 2100. Its entry RAM/image match control and every captured enemy
state and absolute VI before that boundary agrees. Its complete 300-800
window has 134 updates (including some pre-intervention time) versus 125.
These controls demonstrate a device-time effect independent of CPU-cost
substitution and changed startup timing; they do not qualify a release fix.

Observed graphics launch-to-SP intervals vary widely: across the bounded
room-125 trace they range from about 20 microseconds to 31.4 milliseconds;
the room-236 route reaches 23.0 milliseconds. Audio duration also varies.
These ranges include distinct tasks, startup/route phases and synchronization,
so they must not become one fitted delay per task type. The private RSP
profile's raw cycle counter uses 187.5 MHz scheduler ticks (three per physical
RSP cycle); the corrected analysis labels this unit and preserves old rows.

The remaining diagnostic loading underrun is actual host-queue starvation:
the fiber/direct-SP capture observes an empty playing queue near VI 1783.
Loading submissions can be about 58 ms apart after earlier work drains the
cushion; a prior queue snapshot can contain only about 33 ms of audio.
This is separate from the equal guest sample production verified above.
It is not evidence of missing music or a new public audio regression.
Default audio behavior is unchanged.

Private receipts: device-only-analysis.json,
delayed-device-boundary-proof.json, delayed-device-qualification.json,
rsp-task-workload-analysis-units-corrected.json,
loading-audio-starvation-analysis.json.

A lifecycle observer edit stopped on a checked ambiguous SP_STATUS anchor:
both read and write handlers matched. No build ran from that partial edit.
The correction targets the unique write-command handler; failure and
correction are retained in task-lifecycle-observer-correction.json.

### Graphics quality and virtual workload boundary under investigation

Source review found that Actor LOD High temporarily changes the native draw
selection and restores its operands afterward. That preserves the surrounding
actor state, but a future instruction/device clock can still count different
rendering work. A bounded copied-profile Original-clock comparison is checking
whether this is observable before any clock-policy promotion. This is a
compatibility qualification of the diagnostic path, not a newly claimed
regression in the approved LOD feature. Production settings remain unchanged.

## October 28 completed causal research and qualification

### Task yielding and actual workload

The unchanged original-ROM reference records 229 successful yield queries in
room 125 and 162 in room 236. This is actual scheduler behavior, not merely
a source-code possibility. Joining the segments by task/command identity and
observed SP signals gives 232 completed main graphics tasks in room 125:
228 resume after audio; four complete in one segment; one further task remains
unfinished at capture end. The median completed task spans 36.440 ms, including
the pause for audio, with 33.432 ms across its running segments.

Room 236 has 425 completed main graphics tasks, 152 with a resumption. Median
wall time is 18.973 ms; running time is 16.926 ms. Ten Clone-pass segments also
yield. These are emulator observations across captured workloads, not universal
per-frame constants or physical-console measurements. Earlier segment durations
must not be mistaken for full task duration.

The native diagnostic schedules graphics SP completion after 1,000 Count ticks
(about 21.3 microseconds) and audio after 4,000 (about 85.3 microseconds), with
DP completion at the graphics deadline. The complete 300-800 elapsed-VI
comparison is 125 original-reference updates versus 140 native diagnostic
updates. Making device execution nearly immediate in the original-ROM core
produces 136 with its CPU model unchanged, or 141 with the native CPU-cost
formula. The matched-boot intervention agrees on all 267 captured actor
states and absolute VIs before VI 2100, then changes subsequent cadence.
This independently isolates missing device time; those experimental divisors
are not a repair proposal.

The old analysis label command_bytes was incorrect for graphics OSTask.data_size:
the game uses non-byte units for some graphics descriptors. Corrected analysis
retains that field raw. RSP profile counts are 187.5 MHz scheduler ticks; physical
RSP cycle equivalents divide by three. Original rows and informative failed
attempts remain preserved.

### Reference accuracy and tool failures

Published synthetic ROMs from the exact reviewed nemu64-test revision complete
on the pinned newer Ares core with all 4,637 functional base tests passing,
but 924/1,604 timing and 9/13 cycle cases failing. Four limited RSP clock/SLL
tests pass. Neither result establishes full hardware timing. The native
instruction-cost component also misses nine of fifteen selected published
expectations despite accounting consistently for its modeled costs.

Both EmuHawk Mupen interpreter modes remain in the public synthetic IPL3's
PI_STATUS busy loop at all sampled frames; the full attempts time out. Its
older Ares64 core exits C0000005 before suite completion. No pass/fail score
is inferred for either unsuccessful attempt, and no synthetic ROM or state
was patched to obtain a score. This does not invalidate the separate successful
JFG state comparisons. Pinned sources, actual run receipts and implementation
limits are linked in the backend review above.

### Graphics-quality control, audio and acceptance

The Actor LOD Original/High copied-profile pair matches all 1,635 common
flying-actor states and every corresponding absolute VI. The repeated Original
control also matches its earlier capture. Both main-thread cycle means are
identical. Exit snapshots show those three flying actors each have only one
model and a zero detail threshold, so this is a negative control, not validation
of real LOD switching under a future workload clock. No LOD regression is claimed.

Normal guest audio production matches across the complete comparison window:
250 tasks of 736 samples each, with the same frame count and DAC rate. The
remaining diagnostic transition underrun instead occurs when host loading
work drains the playback queue before the next submission. Fiber transport
and direct SP access improve the measured host duration but do not eliminate
that underrun. Normal audio defaults are unchanged.

All seven focused component suites pass: host clock, event commitment, Original
runtime/fast timing, flight motion, flight adapter and function profiling.
The new observer controls preserve captured original 4 MiB RAM/images and
native actor states/VI schedules. These checks qualify the observations, not
a release fix.

The proper next implementation is a qualified guest workload clock and timed,
resumable device execution, with explicit Original simulation policy separate
from output FPS. It must preserve original per-call motion and scheduler waits,
keep graphics enhancements from changing canonical timing, and avoid loading
audio starvation. No constant 20 Hz cap, fitted device delay, emulator-specific
speed multiplier or unqualified clock switch was added.

Private receipts: task-lifecycle-analysis-units-corrected.json,
task-resume-analysis.json, hardware-test-roms/ares-test-classification.json,
hardware-test-roms/emuhawk-qualification-limits.json,
lod-clock-analysis-qualified.json and focused-validation.json, alongside the
earlier causal-window, task-observer and audio-starvation records.

## November 19 scheduler implementation

Ordinary Play assigned every graphics task the same 1,000 CP0 Count ticks and raised SP and DP completion together. At 46,875,000 ticks/s that is 21.33 microseconds. The implementation investigation compares task work with the retained physical Swamp and Goldwood captures, including the Character screen and the room-48 door entrance. The hardware timestamps identify guest callback entry. They include scheduler latency. A build alone does not verify the remedy.

The first private scheduler used measured F3DDKR command costs, separate completion events and original per-call movement. Against retained NTSC-U routes, the median last-DP callback after the previous sync was 43.44 ms in the active Swamp and 29.58 ms at the Goldwood door entrance. The physical recordings were about 49 and 42 ms respectively. Most active Swamp updates still took three retraces and most room-48 updates two. Matching the Character screen's two-retrace cadence also hid about 10 ms of callback error. These results reject using the command-cost estimate as the ordinary Play clock.

A second build executed the original graphics and audio microcode on a pinned RSP pipeline. Restarting the display processor on an audio switch lost the XBUS source on a resumed graphics task. The game stopped issuing frames before gameplay in a copied-profile replay. The next implementation preserves the display command pointer, source, partially consumed packet, pending data and raster state through SP breaks and intervening audio. Synthetic source/pointer continuity and repeated yield requests are checked separately from scene timing. The original task fixtures now reach FullSync after yields injected at three different points.

A 120 FPS private instruction-clock replay from the room-48 save exited during loading with a native access violation at the last reported guest target 0x80098030. It produced no eligible gameplay sample. The same-profile Original-FPS reference previously reached gameplay. The failing instruction belonged outside the native executable's image range. Its module and cause were unresolved at first observation. A repeat is scheduled with private fault context. This candidate remains outside ordinary Play.

### Reproducing the original-microcode candidate

Use an x64 MSVC build and a clean CEN64 checkout at commit
`e0641c8452a3ae8edcd2bf4e46794bb4eaafc076`. Configure the project with
`-DJFG_CEN64_SOURCE_DIR=<path-to-CEN64>`. The private native build identity
includes the linked library's digest. The independent tests need no game
image. Build the Release targets `jfg_original_rsp_clock_tests` and
`jfg_sp_status_tests`, then run
`ctest --test-dir <build> -C Release -R "jfg[.](original_rsp_clock|sp_status)"`.
The backend uses SSSE3 and SSE4.1. Its notice is in [the third-party index](../../../THIRD_PARTY_NOTICES.md).

In a private native Play build, `JFG_DIAGNOSTIC_ORIGINAL_RSP=1` selects
the scheduler and runs the game's original per-update flight code. Adding
`JFG_DIAGNOSTIC_REFERENCE_PLAY_CLOCK=1` and `JFG_ORIGINAL_TIMING=1` selects
the separate instruction-clock control. A muted copied profile is used for
automated qualification. `JFG_SCENE_TIMING_TRACE` records guest VI and Count,
RSP launch, BREAK, FullSync, workload, CPU wait and callback observations.
The RT64 output and presentation rate are separate from the device clock.
Ordinary Play retains its existing policy while hardware comparison is open.

The RSP executes the submitted microcode, interleaves DMA with instructions
and carries the display processor's command stream across audio preemption.
A 62.5 MHz device deadline is rounded up onto the 46.875 MHz Count clock.
A worker uses immutable launch data and private copy-on-write pages. If the
CPU requests a yield, it can resume prediction from a saved pipeline state.
Four injected yields in a captured task, including a request exactly on a
checkpoint, reproduced cold execution including completion timers, counters,
signals and yield data. The revised memory path also matched all 130
retained task/mode fixture evaluations. RT64 still renders the image.

The raster model decodes actual emitted packets. Its short-span and mixed
memory-access timings still need a physical reference. The current throughput
inputs come from RGBA16 rectangle measurements. The SP DMA slope comes from
an isolated hardware test. Neither experiment measured these game scenes.
[Rectangle measurements](https://github.com/Thar0/RDP-Timing-Tests/tree/a81ced93b28d51b920b5f9470d0bcc5f03726ae4)
and [SP DMA measurements](https://www.hcs64.com/dma.html).

### Paired hardware measurement

The original NTSC-U paired recorder samples CP0 Count at the SDK task-start
routine, the kernel's SP/DP event posting sites, and the game's task handlers.
It stores the pause flag, task identity, RDP counters and a per-source generation.
A zero kernel timestamp marks an ambiguous pairing. All three event classes were
seen on both the active Swamp and Character screen in an original-game emulator
fixture. Of 1,549 continuous records, 1,548 had unambiguous kernel timestamps.
No game fault or sequence loss was observed. These fixture times do not measure
physical device timing.

Select the exclusive `--task-irqs` profile in the existing cartridge builder
and USB receiver. Use `python scripts/diagnostics/flight_timing/task_irq_analysis.py <events.csv>`
for wrap-aware counts and per-scene medians. The SP counter fields are modular
deltas across the SDK-start-to-handler interval. DP rows store absolute counters.
Measure launch-to-kernel and kernel-to-game individually. The recorded kernel
instruction follows interrupt acceptance and acknowledgement. An electrical
interrupt edge would require a different observation.

The physical NTSC-U run produced 6,131 events and 1,558 frame records from
1,041 USB reads. The receiver reported zero errors and zero missing or dropped
events. Every CSV row was decoded again from the raw archive. For each
complete update, the last DP kernel timestamp fell between consecutive game
sync returns. The table gives medians in milliseconds. Graphics time sums
the original task segments around audio preemption.

| Scene and stage range | Updates | Period | Graphics start to SP kernel | Previous sync to final DP kernel | DP kernel to game callback |
| --- | ---: | ---: | ---: | ---: | ---: |
| Active Swamp, 12–175 | 164 | 66.860 | 45.510 | 48.849 | 0.051 |
| Character screen, 700–1511 | 812 | 33.430 | 22.991 | 26.412 | 0.017 |

The late graphics completion is already present at kernel service in both
scenes. The physical main graphics tasks accumulated median DP command-buffer
busy counts of 1,966,042 and 1,262,775 clocks and texture-load busy counts of
292,269 and 69,936 clocks, respectively. The separated interrupt measurements
bound callback dispatch latency. They do not identify the cost of individual
display commands or verify a replacement scheduler. [Physical interrupt evidence](../../evidence/physical-rcp-irqs-20261119.json)

The Goldwood room-47 held-stick comparison uses a controller-only approach
from the copied checkpoint. Replaying the physical stick samples from the
entrance put Juno 861.64 units from the recorded start of the steady run.
The physical recording started farther inside the room. Sampling the
previously matched approach by elapsed video retraces put Juno 2.42 units
from the physical start. With the stick held at (-1, 75) and no buttons,
both the console and the original-microcode checkpoint build completed 36
successive intervals in three retraces each. Juno covered 364.488 units on
the console and 364.548 on the PC in 1.5 seconds of wall time. The median
final DP callback was still early at 30.421 ms on the PC against 42.160 ms
on the console. The matching movement and the device error are separate
acceptance observations for this route.

### Replaying identical tasks on the physical N64

The cartridge completed 180 device workloads with zero USB errors. A full
Swamp graphics task took 39.988–40.011 ms to the signal-processor interrupt.
The Character task took 19.860–19.864 ms. Submitting the identical drawing
commands directly to the display processor took 27.981–27.990 ms and
18.051–18.058 ms respectively. These are isolated tasks. The in-game
measurements above also include audio preemption and the surrounding frame.

The scanline-corrected candidate reached the signal-processor break in
34.232 ms and 13.891 ms on those same inputs. Synthetic RGBA16 texture
loads took one TMEM-busy clock per 64-bit beat over the first eight beats.
Longer transfers approached 3.42 clocks per beat. Removing only the
LoadBlock commands from four original streams isolated an additional
34.7–36.5 command-buffer clocks per load above the TMEM count.

Rectangle-only timing missed several milliseconds in both original drawing
streams. In a functional replay, the repeated synthetic depth-test rectangles
performed no depth writes. The active and Character streams issued writes to
18,106 and 20,868 groups of four 16-bit depth samples. Removing rectangles,
including the depth clear, reduced those counts to 2,173 and 4,443. Removing
a clear changes the work performed by later triangles. A sum based only on
the list of drawing opcodes cannot represent that dependency.
[Physical workload evidence](../../evidence/physical-rcp-workloads-20261119.json)

### Graphics resume after early display completion

The 120 FPS Goldwood room-48 loading crash reproduced in the baseline build.
The private fault snapshot identified a write inside `VCRUNTIME140.dll` from
the graphics resume copy. The guest descriptor named yield address
`0x800ffe40` and length `0xa00`. The failing destination was `0xffe60`,
32 bytes into that copy with a null base. The matching source address was
inside guest RAM. A completed display submission can release its renderer
snapshot while the signal processor still has a suspended task.

The scheduler now retains the original signal-processor launch image at
yield, keeps it through audio, and overlays the guest yield area when that
graphics task resumes. A regression test checks the lifetime across an
intervening audio task and verifies the two bytes patched on resume.
The identical 120 FPS route that crashed during loading ran for 145.8 seconds,
entered room 48, and exited normally. There were 1,740 paired gameplay
intervals. The median final DP callback was 27.601 ms. The physical entrance
reference is about 42 ms. The loading crash is verified on this route.
Device timing remains open.

The scanline correction and paired-interrupt analysis passed the two native
CTest targets and the Python diagnostic suite (371 discovered, two skipped).
The native tests also passed after the resume change. Under the scanline
correction alone the active Swamp returned every three retraces in 164/164
updates (physical four). The median final DP kernel post was 39.154 ms
(physical 48.849). On Character, 3,125 updates with original descriptor
size 346 took two retraces. The median kernel post was 14.221 ms (physical
26.412). Ordinary Play still uses the existing scheduler.

### Scalar/vector issue and depth-dependent completion

The NTSC-U diagnostic clock now issues eligible scalar and vector instructions together.
It delays dependent reads, models the refill after a taken branch and carries its
pipeline stages through a speculative yield. The ten transfer lengths in a separate
N64 read/write/no-transfer sweep supplied the single-row DMA rates. Five sizes were
reserved for validation. Multi-row DMA still uses the earlier estimate.
The instruction rules are described in the [SGI RSP Programmer's Guide](https://ultra64.ca/files/documentation/silicon-graphics/SGI_Nintendo_64_RSP_Programmers_Guide.pdf).

A second SummerCart benchmark returned all 135 interrupt and counter summaries on two
independent reads. The board reported 259 intermediate samples. Only the first 85 were
inside the confirmed readable range. They include the first 31.57 ms of the Swamp task.
A replacement collector now fits rows and samples inside the 8192-byte mailbox. It has
built successfully and awaits a hardware run if another timeline is needed.

The device clock tracks the original RDP edges, quarter-line coverage, interpolated Z,
Z comparison and resulting 64-bit write groups. A speculative task forks its raster
pages and publishes them only at the accepted SP break. A regression checks independent
draws after the same depth clear. The qualified pricing path covers 16-bit color
surfaces. Alpha-tested draws and interpenetrating Z still use the previous estimate.
Initial hidden RDRAM bits and some framebuffer aliasing behavior remain unverified.

Across all 5,455 draws in four complete graphics lists, the candidate matched the
independent renderer's depth write counts for every draw. It also matched all 24,196
draws in the separate bus experiment. Standalone Swamp main took 39.911 ms on the
candidate and 39.988–40.011 ms on the console. Character main took 19.704 ms on the
candidate and 19.860–19.864 ms on the console. The direct raster lists still finish
early. The new processor clock without the depth model left all 164 early Swamp
updates at three retraces, versus four on hardware. End-to-end qualification remains
open. [Device measurements](../../evidence/physical-rcp-workloads-20261119.json)

The complete native Play replay with depth tracking recorded 80 four-retrace and 84
three-retrace updates in early Swamp. Hardware recorded 164 four-retrace updates.
The final display interrupt arrived at 44.953 ms on PC and 48.849 ms on hardware.
All 1,281 static Character updates used two retraces, with final display interrupts
at 22.979 ms and 26.412 ms respectively. Goldwood's comparable 36-update run used
three retraces on both platforms and its final display callback improved to 38.995 ms
versus 42.160 ms on hardware. Host throughput regressed. Juno covered 205.069 units
in the first 1.5 wall seconds versus 364.488 on hardware. Median early Swamp wall
time was 105.608 ms per update. This local clock cannot be enabled for normal Play.

Of 101 saved task inputs, 76 completed on both implementations with matching emitted
work and signals. Both rejected the same 25 inputs. Sixteen yield requests reproduced
the complete cold measurement from a saved checkpoint. A live-console capture of SP
memory and RDRAM can distinguish original task contents from contention during game
execution. This distinction matters even on the static Character screen.

The Nov 19 console capture preserves the actual graphics inputs from Swamp and
the Character screen. In Swamp the SDK had already loaded a resumed task. Using
the original task descriptor from RDRAM and replaying to the same interruption
reproduced all 2,560 bytes saved by the N64. The first 912 display commands took
14.079 ms in the model. The N64 kernel timestamp for that same prefix was
16.063 ms. The timestamp came from the observer queue in the captured RDRAM before
the copy disturbed execution. Both saved states emitted the same 3,753 remaining
commands when resumed with matching display state. Character's console input
took 19.714 ms in the model, while 15 ordinary uninterrupted tasks of the same
size took a median 22.769 ms on the N64. The live copy occupied 1.673 seconds
and its frame is excluded from ordinary measurements. This isolates a timing
difference with verified matching work. The cause of the remaining service
delay and a realtime implementation are open.

The diagnostic timing worker also exhausted its checkpoint storage early in long
graphics tasks. It retained the first few checkpoints and replayed most of a
later interruption on the game thread's critical path. It now increases the
spacing as the same 8 MiB history fills. Twelve yield positions matched cold
execution. At a late Swamp yield, replay from the partially computed task took
2.04 ms on the host compared with 27.91 ms previously (median of seven). If the
worker had already finished, replay took 7.12 ms versus 27.94 ms. These times
measure the replay portion only. A complete live Play performance retest remains
pending. The two focused Release tests passed.

Two complementary initial byte patterns verified the yield comparison. The microcode
rewrote 2,448 bytes independently. The remaining 112 retained their initial contents.

### In-game memory contention on original hardware

All 36 in-game controls completed on the N64. Two USB reads matched. Each cell
below is the median main graphics-task time in milliseconds over three interleaved
trials. The Character task size stayed at 346 throughout. Swamp task sizes varied
between 1,517 and 1,698.

| Console condition | Swamp | Character |
| --- | ---: | ---: |
| Ordinary game execution | 44.484 | 22.900 |
| CPU held polling, game video | 41.711 | 21.390 |
| CPU held polling, video dither filter disabled | 41.804 | 21.359 |
| CPU held polling, benchmark video control and Y scale | 39.715 | 20.893 |
| CPU held polling, video output blanked | 38.529 | 19.222 |
| Repeated uncached CPU reads, game video | 51.113 | 31.706 |

With the CPU held in the same loop, enabling ordinary scanout increased service
by 3.182 ms in Swamp and 2.168 ms in Character compared with blanking. With the
same video configuration, adding uncached CPU reads increased service by 9.402 ms
and 10.316 ms. The display processor's command-buffer busy counter rose in both
scenes. On Character, ordinary CPU execution added 1.510 ms over the polling
control. Normal Swamp includes a graphics yield and resume around audio, so its
2.773 ms difference also includes preemption effects. The individual repeat
ranges overlap for the dither-only comparison. These observations establish
contention and its direction in both scenes. They do not supply a universal
per-transfer delay or demonstrate parity across levels.

The diagnostic PC trace now samples the active video window, visible scanline
starts and cumulative CPU cache counters at each RSP launch and delivered SP
interrupt. Each resumed segment has its own launch Count. Uncached CPU
accesses include MMIO. Scanline starts describe active video output and require
a fetch model to translate them into memory traffic. The scan-window tests pass
for enabled output, blanking and a closed horizontal window. No claim of a
gameplay-speed correction follows from these measurements.
[Per-trial timings and counter values](../../evidence/physical-rcp-workloads-20261119.json)

Use the [recomp bus trace decoder](../../../scripts/diagnostics/flight_timing/rsp_bus_analysis.py)
on a single scene TSV to pair each launch with its interrupt. The normal native
Release translation unit compiled with the trace, three focused Release tests
passed, and the diagnostic Python suite ran 372 tests with two skips and no
failures. The native build has not yet been relinked and replayed with this logger.
The next PC comparison is to align CPU and scanout observations with the original
task's texture, color, depth and SP DMA work. The exact Swamp prefix has 55,808
modeled texture bytes, 14,851 depth-read beats and 10,890 depth-write beats.
A shared-memory scheduler must charge competing requests while they overlap,
then recover the observed hardware ordering and timings on held-out runs.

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

With VI_CONTROL cleared during a task, VI_CURRENT read zero on the N64
in all 26 standalone cases and all six in-game cases, including graphics,
audio and short post-processing tasks. The prior recomp continued to expose
its advancing scanline. The register read now returns zero in this state.
Interrupt delivery during blanking was not separately measured.

The standalone N64 requested eight graphics yields at about 15.83 ms under
controlled memory traffic. The recomp reproduced every recorded 2,560-byte
buffer checksum at a later point. At the actual request time all eight
checksums differed. The matching state was about 0.91 ms late with the CPU
polling, 0.96–0.98 ms late with bank-5 writes and 1.47–1.48 ms late with bank-1
reads. A diagnostic 22-word command-prefetch experiment recovered 0.074 ms in
the quiet command-prefix test and made the full task shorter. The discrepancy
within a task remains open even where complete task duration is close.
[Console yield controls](../../evidence/physical-rcp-workloads-20261119.json)

### Windows line endings in generated native helpers

The November 19 NTSC-U build finished compiling the generated game code,
then stopped on the cache-writeback helper. The regional manifest pinned the
on-disk bytes. The extractor translated CRLF to LF before checking that digest.
Consequently it rejected a valid regenerated file. This blocks packaging on
affected Windows checkouts.

The extractor now authenticates the original bytes and uses normalized text
for parsing. The regression test accepts the CRLF input with its own digest,
produces the same helper body as LF, and rejects LF with the CRLF digest.
All six extractor tests passed. The cache, collision and shadow helpers also
extracted successfully from the locally regenerated corpus.

### NTSC-U video restart and direct drawing measurements

The separate console control confirmed that clearing VI_CONTROL suppresses
coincidence interrupts. Both blank trials counted zero in 41.67 ms. The
enabled controls counted two each. Re-enabling produced the line-2 interrupt
after 64.02 to 64.04 microseconds. The register-driven VI now restarts from
line zero and passes a regression covering both the enabled and blank traces.

The same recording isolated the display processor from graphics microcode.
The windowed model underestimated the complete Swamp list with competing
CPU reads by 4.276 ms and the Character list by 3.130 ms. On the older
coupled Swamp workload, the projection instead took 41.20 ms to the SP
interrupt with video enabled, against 39.43 ms on console. Both endpoints
are needed to qualify further scheduler changes. The console request-time
checksums still diverge. A full gameplay replay following the VI repair
remains outstanding. [Hardware measurements](../../evidence/physical-rcp-workloads-20261119.json)

The first 1,986 Swamp command words provide a check on the onset of CPU
traffic. Bank-1 reads added 0.879 ms on console. The model predicted 0.363 ms
with its usual start and 0.931 ms when supplied the measured average read rate
from the first clock. Extending the same write cost to fill-cycle draws then
raised the prediction to 2.037 ms. Even with the known starting rate, the
complete Swamp list predicted 3.567 ms of extra service against 6.590 ms on
console. These experiments remain outside gameplay. A model of demand during
a draw must account for both the start of CPU traffic and the later portions
of the command stream.

On a fresh post-VI NTSC-U replay the Goldwood first-door hold differed by
0.485 units over 1.5 seconds of real time. The original simulation cadence
still depends on the clock selected by Play. The same two ants took about
one second for 30 updates in ordinary Play and about two seconds on N64.
A texture-specific correction improved the independently observed TMEM
counter in both captured scenes. It did not resolve total drawing time.
The paired bank and horizontal-blank control preserves the scan clock
while removing or relocating framebuffer reads.
[Measurements and qualification](github-flying-enemy-speed.md#rechecking-the-player-facing-clock)

## Standalone bus timing, November 20

All 126 console trials passed physical validation. Opening the horizontal video window changed the median completion time of the direct Swamp and Character drawing lists by less than 0.001 ms each. The model predicted an increase of 3.608 ms and 2.489 ms respectively. Competing CPU reads extended both lists on console. The distinction matters when estimating memory contention in a gameplay task. Ordinary Play wall-time parity remains open. [Console comparison](github-flying-enemy-speed.md#standalone-bus-timing-november-20)

### Ordinary NTSC-U Play and CPU/display contention on November 20

The ordinary native Play entry point can now select the paired instruction and original RSP clocks when the NTSC-U timing backend is present. This reproduced the saved ground and flying trajectories without adjusting an actor, a room or the presentation rate. A subsequent timing iteration exposed a measurable cost of serializing the host CPU and RSP threads. More accurate guest timing alone did not restore the wall-clock duration of the same movements. See the [paired N64 and PC measurements](github-flying-enemy-speed.md#ordinary-play-with-the-device-scheduler) and [hashed runtime evidence](../../evidence/physical-rcp-workloads-20261119.json).

Ninety further physical trials measured how changing the horizontal scale, vertical window, row stride and launch scanline affects device completion. The earlier full drawing times were reproduced by restoring the game launch phase. The scheduler now accounts for the separate times at which the RSP submits and the display processor executes work. [Console qualification](github-flying-enemy-speed.md#physical-vi-register-controls-and-display-service)

### November 20 follow-up on real-time playback

The NTSC-U Swamp shot recording and the Goldwood first-door route distinguish guest movement from real elapsed time. In Goldwood, hardware traveled 364.488 units in 1.5 seconds and the candidate reproduced 364.519 units in 1.5 guest seconds. Under host load the replay traveled 196.334 units in 1.5 real seconds. Frozen graphics workloads also reproduce eight hardware preemption states late by 0.820 to 2.043 ms. Host throughput and device scheduling remain open. [Measurements and build details](github-flying-enemy-speed.md)
