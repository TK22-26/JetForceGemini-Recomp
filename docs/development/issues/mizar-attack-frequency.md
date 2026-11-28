# TIMING-MIZAR-ATTACKS: Mizar seems to attack more often (owner check)

- Severity: verification request. No defect has been found.
- Status: **answered on the real N64 (2026-11-28): Mizar's attacks are not sped up on PC.** The owner's SummerCart session with recorder v5 gives the same game speed (59.83 retraces/s), the same attack gaps within one game update and the same attack rate within sampling spread. The develop build, which runs this fight at the console's update rate, reproduces the console's gaps. One small difference remains on the 30-update/s release lanes: the short wait between eye-beam pairs is about 0.1 s shorter (see [Console session](#console-session-2026-11-28-recorded-with-v5)). The earlier v3 recorder froze the console at save selection and is withdrawn.
- Reported (UTC): 2026-11-27, by the owner: "the mizar fight seems fast. Can we get a timing output from the summercart to verify that mizar's attacks are not sped up", then "it feels more like he is attacking more frequently but I could be misremembering - I would just like a double check".
- Affected: the first Mizar fight (arena, room 386), current PC builds. These are the develop build `fix22` in the owner's review folder and the release-lane build `fix24`.
- Related: [PERF-DEVICE-CLOCK](device-clock-play-speed.md), [RENDER-MIZAR-SLAM](mizar-slam-interpolation.md).

## PC evidence (2026-11-27)

The automated first-fight runs record every actor per game update (`JFG_GAMEPLAY_TRACE_ACTORS`). Mizar's attacks spawn named actors: `MizarEyeBeam` for the eye beams, `MizarBall` for the fireballs, `MizarShockSpher` for the slam shockwave and `MizarEyeBeamCra` for the craters. Each attack start was taken as the first appearance of one of these after none was alive. The runs analysed were all 60 s of idle play in the arena:

| Run | Timing | Updates/s | Retraces/s | Eye-beam pair gap | Fireball gap |
|---|---|---|---|---|---|
| `fix24` USA release lane | host time | 29.9 (2 retraces each) | 59.8 | 90 retraces (1.50 s) | 142–143 |
| `fix23` USA develop build | device clock | 15.9 (3–4 each) | 51.2 (busy PC) | 90–92 retraces (1.7 s) | 142–144 |
| `fix23` USA release lane | host time | 26.3 | 59.8 | 89–93 | 142–143 |
| `fix23` PAL release lane | host time | 19.9 | 49.8 | 75–79 (PAL 50 Hz) | 116 |

- **Attack timers count game time, not updates.** The gap within an eye-beam pair is 90 retraces at 16 and at 30 updates per second; in updates it is 26–28 and 45 respectively. The same holds for fireballs (about 142 retraces) and for the short slam gaps (about 34 and 212).
- **Attack rate per unit of game time does not depend on the update rate.** Per 1,000 retraces, the `fix24` lane at 30 updates/s had 2.22 eye-beam sequences, 1.66 fireballs and 1.94 slam sequences. The develop build at 16 updates/s had 2.27, 1.62 and 1.94. The gaps between sequences vary with Mizar's choices (one USA lane run had more fireballs and fewer eye beams), but the totals stay similar: about 5.8 to 6.7 attacks per 1,000 retraces.
  - *Correction (2026-11-28):* these rates were counted per actor event. That splits a slam's flickering shockwave actors into extra sequences, and the per-kind figures above do not all reproduce. The console comparison below recounts every PC trace once per game update, the way the console recorder samples.
- **Frequency in real seconds therefore follows how fast game time runs.** A real NTSC N64 shows 60 retraces per second. The current builds keep this fight at full speed (59.8 retraces/s); earlier develop builds ran 0.87–0.94× here, and the run above ran 0.85× because the PC was busy. Compared with those, attacks now arrive up to 15% more often. That is the correct rate if the console agrees.

Not yet known at the time: the update rate a real N64 reaches in this fight, and whether its attack gaps are the same numbers of retraces. The console session below answers both.

## Real-N64 check (SummerCart64)

The v2 gameplay timing recorder (`summercart-timing-20261117/v2`) is extended as v3 (`v3-mizar`) with the same per-update hook, timestamped by the N64's own COUNT register. Each update now also records how many Mizar attack actors exist and the object count. The recorder walks `globals.objectList` with range and alignment checks.

- **Attempt 1 (step 002a, job `code-audit-20261124-mi-traps`): failed.** The ROM built, but in ares the game never left start-up (mode 2) and spun in one cached loop. v2 in the same harness reaches mode 3 by frame 1,200. v3 also enlarged the hook's stack frame from 80 to 120 bytes and grew the code into memory v2 never showed to be free.
- **Step 002b: harness failure.** The variant builds could not import their assembler tools from the job folder. ares-test also refuses reads at or above `0x80400000` ("invalid cached game RAM read"), and its RDRAM dumps hold only 4 MiB.
- **Step 002c: cause narrowed to the layout.** Variants were built beside the tools and checked with low-RAM reads only. v2 boots: mode 3 at frame 1,170, with 8 MiB RDRAM reported by IPL3. v3a (the first ROM), v3b (v2's 80-byte stack frame with the walk on saved temporaries) and v3c (the walk skipped) all stay in mode 2 through frame 1,500. What the three share, and v2 lacks, is the layout: code past offset `0x420` and the local block moved to `0x5c0`. The game evidently uses Expansion Pak memory inside `0x80680420`–`0x806805ff`. v2 was only ever shown to coexist with its own code (up to `0x420`) and its block at `0x500`–`0x517`.
- **Write map (recorder job, step 001).** The read-only-debugger ares build can read the Expansion Pak. It shows that the game writes nowhere in `0x80680000`–`0x8068ffff` while v2 runs, and that v3a's code is intact while it hangs. So the hang was not memory corruption.
- **Bisection (step 002).** The v2 template built by the v3 builder boots, and so does the same template with only the block moved to `0x5c0`. Adding SC64-path cart stores that never run without an SC64 (payload 1,124 bytes) hangs the game, and so does adding only the list prologue (1,140 bytes). Non-zero payload bytes past offset `0x420` break the game even as unexecuted code, while non-zero data at `0x500` and `0x5c0` do not. The game evidently reads that part of the payload and expects zeros. The mechanism is not known.
- **Remedy (steps 003–003f).** v2's hook, block and init are kept. After its local copies, the frame hook branches to an extension at payload offset `0x800`, which holds the walk, v2's SC64 path and the new stores, then branches back to v2's epilogue. Branches stay PC-relative because the builder rejects relocations. The payload stays zero from `0x420` to `0x800`, the count mirrors sit at `0xbf8`, and the loader copies `0xc00` bytes.
  - The extension boots at `0x800` and at `0x600`, reaching mode 3 at frame 1,170 like v2.
  - In room-125 gameplay the 0x800 build ran 575 frames with the hook advancing 150 updates. The mirrored object count matched the game's within 0–2 on 23 of 24 samples; the first, at the instant gameplay began, trailed a spawn burst. Mizar counts stayed 0 outside his arena.
  - Installed in `summercart-timing-20261117/v3-mizar` (ROM SHA-256 `f6653a06…`), with `Record Mizar timing.cmd`, `HOW TO RECORD.txt` and `analyze_mizar.py`. The analysis script compares a session's arena updates with the PC table above.
- **Owner session procedure.** The owner runs `Record Mizar timing.cmd`, which uploads the ROM and the Mizar seed save over USB and leaves the SD card untouched, then presses Reset, fights Mizar and stops with Ctrl+C. `analyze_mizar.py` then gives the console's attack gaps and rates.

### Console attempt 1 (2026-11-28): froze at save selection

- **Symptom.** On the NTSC N64 with the Expansion Pak, the owner reached the save slots and selected the Mizar save. The game froze ("it froze when I selected a save").
- **Evidence** (`v3-mizar/captures/20261128T010114.249663Z`, read while the receiver was still running; 78 rows, zero USB errors):
  - The first boot (tag `25508103`) published updates 1–14 in mode 0 and was then reset.
  - The second boot (tag `25465167`) ran the opening, room 381 in mode 3 (three retraces per update), to update 660. It reached save selection, mode 24 with one object, at update 661 (retrace 1,617).
  - Updates 661–708 in mode 24 were regular: two retraces each, with hook times of 2,409–2,538 COUNT ticks.
  - The last row is update 708 at retrace 1,711, 29.1 s after boot. After it the console published nothing. The receiver kept reading the same buffer ("waiting for new samples").
  - v3 exports no fault context, so the faulting instruction is unknown.
  - The receiver saw this boot's rows only once, after the freeze: 645–708, exactly one 64-slot ring. Its rows from the earlier part of this boot are missing, for a reason not established.
- **The save is not implicated.** `mizar-start.flash` (SHA-256 `c664e9ba…`) has the same block layout and byte order as the Goldwood and Bog seed saves used in earlier emulator and console work. Its first field is room `0x182` (386). The stock ROM has not been run with this save on the console.
- **Cause: v3 was built on the v2 hooks, which had already failed on this console.** [ORIGINAL-TIMING-20261027](original-mode-simulation-parity.md#physical-v2-capture-stops-when-opening-save-selection) records three earlier console runs:
  - v2 went black when opening the save slots, while stock worked on the same cart and console.
  - The November 18 build then called v3 (a different build from this one) skipped cart writes outside gameplay. It passed the slots, then crashed in the opening cinematic. The fault was a TLB store at `0x80020e24` through a pointer that had been reloaded from the stack and was zero.
  - v4 fixed this route. It leaves start-up untouched and installs from the mode-16 dispatch entry. Its hooks keep the original stack frames and save registers in private memory. It recorded 1,932 consecutive gameplay samples on this console.
  - The Mizar v3 kept v2's boot-time installation and its 80-byte stack frame below the caller's stack pointer. It also keeps a boot-time stage hook, and it runs the object walk and cart writes in every mode. The ares qualification covered only a seeded room-125 route with the cart writer inactive. The same limitation was recorded for v2 before its console failure.
  - Which v2 property freezes the console is still not isolated. Being built on v2 is enough to explain the result.
- **Remedy: recorder v5** (job `code-audit-20261124-sc64-recorder-v4`, owner "Yes, 2 hours (Recommended)", steps 001–002, passed).
  - **Design.** v4's ROM bootstrap is byte-identical, and the ROM equals v4's outside the payload. v4's mode-16 installation, stack-frame handling and slot words are unchanged. The frame hook's PI path moved to an extension at payload offset `0x600`, so v4's main code shrank from `0x438` to `0x2ac` bytes. The extension also runs the object walk (gameplay only, interrupts masked, pointers bounded below `0x80680000`) and writes slot words 48, 52 and 56. Register scratch moved to `0x980`–`0x9ff`, inside the copied `0xa00` bytes.
  - **Qualification.** All runs used ares (read-only-debugger build) with `mizar-start.flash`, the same input script, and save selection into room 386. Three ROMs were run: stock; a fixture with the writer active against a RAM mock, as for v4; and the ROM as shipped.
    - All three passed through identical states (room 381 opening, mode 24 save slots, mode 5 loading) and entered room 386 gameplay at field 1,806. There were no game faults.
    - The shipped ROM copied its payload and left its hooks uninstalled, because ares has no SC64.
    - Over 2,390 arena fields the fixture's hook advanced 887 updates. Its object-count mirror was within 8 of the game's on every sample, and its packed counts equalled an independent walk on 87% of samples (the rest at spawn edges).
    - Ring snapshots gave 899 consecutive rows with no gaps. Eye beams, fireballs, shockwaves and craters each appeared there whenever the independent walk saw them.
  - **Installed** in `summercart-timing-20261117/v5-mizar` (ROM SHA-256 `c6dcde5f…`), with `Record Mizar timing.cmd`, `HOW TO RECORD.txt`, `read_capture.py`, `analyze_mizar.py` and `qualification.json`. v3's command was renamed `Record Mizar timing (WITHDRAWN - froze the N64).cmd.txt`, with a note pointing to v5.
  - **Remaining risk.** v5 adds the walk and three cart words to v4's console-proven gameplay path. The save-selection route on the console no longer runs any recorder code, but v5 itself has not run on the console.
- **Emulated-N64 timing (ares, not hardware).** The fixture's ring rows were analysed with `analyze_mizar.py`. This covers 40.3 s idle in the arena, without infinite health:

  | Measure | ares (emulated N64) | PC (table above) |
  |---|---|---|
  | Retraces/s | 59.83 | 59.8 (`fix24` lane) |
  | Updates/s | 22.3 (297 × 2, 587 × 3, 14 × 4 retraces) | 29.9 / 15.9 |
  | Eye-beam pair gap | 91, 90, 90 retraces (1.50–1.52 s) | 90 |
  | Fireball gap | 142 retraces (2.37 s) | 142–143 |
  | Per 1,000 retraces | eye 1.24, fireball 1.66, slam 0.83 | eye 1.66–2.64, fireball 1.62–2.77, slam 1.32–2.22 |

  The emulated console runs this fight at 22 updates per second, and its timers produce the same gaps in retraces and seconds as the PC. The rates come from 40 s, with 3 eye-beam sequences, 4 fireballs and 2 slams. That is too few to compare rates; Mizar's choice of attack varies. The console session remains the real check.
- **Lesson.** Start every console recorder from the newest hardware-qualified build (v4 and its descendants), not an older template. Also qualify the owner's actual route: save selection with the actual save and the writer active.

### Console session (2026-11-28): recorded with v5

- **Session.** The owner ran `v5-mizar\Record Mizar timing.cmd` on the NTSC N64 with the Expansion Pak. The capture is `v5-mizar/captures/20261128T064002.071120Z`, 06:40:02–06:45:45 UTC.
  - v5 passed save selection on both boots and recorded 4,583 gameplay updates. There were no USB read errors and no missing sequence numbers.
  - Boot 1 recorded 2,488 updates and boot 2 recorded 2,095. Both began in room 386. Boot 1 ended with 200 updates (10 s) in room 395, which the analysis excludes.
  - **v5 is the first Mizar recorder to work on the console.**
- **Quiet stretches.** In boot 1, Mizar attacked for the first 40 s and then not at all for 80 s, with the object count steady at 36. In boot 2 he attacked throughout the first 110 s and not in the last 15 s. The capture does not record the player's state, so the reason is not known; a death or a pause are possibilities. Rates are therefore taken from the first minute of each boot.
- **Game speed.** The console showed 59.83 retraces per second, the same as current PC builds. It ran the fight at 3–4 retraces per update: 17.9 updates/s overall (2,856 updates of 3 retraces, 1,517 of 4 and 8 of 5).
- **Comparison.** `v5-mizar/compare_pc.py` applies one definition to both sides. Each side is sampled once per game update. An attack start is the first update with that actor after an update without it, and starts no more than 100 retraces apart form one sequence. There are 10 PC traces: 2 develop (`fix21`, `fix22`), 6 release lanes, and 2 device-clock traces made on a busy PC. Each is the first 60 s in the arena, standing still with infinite health. Output: `pc-comparison.json` in the capture folder.

  | Measure | Real N64 (v5) | PC develop `fix21`/`fix22` | PC release lanes |
  |---|---|---|---|
  | Retraces/s | 59.83 | 59.83 | 59.78–59.84 |
  | Updates/s | 16.5–18.9 (17.9 overall) | 18.2–18.5 | 29.6–29.9 (26.3 in one run) |
  | Eye-beam pair gap | 88–92 retraces (1.47–1.54 s), 15 pairs | 87–93 | 88–94 |
  | Short wait between eye-beam pairs | 132–134 (2.21–2.24 s) | 131–133 | 126 (2.11 s) |
  | Fireball gap within a volley | 141–144 (2.36–2.41 s) | 142–145 | 141–144 |
  | Attack sequences per 1,000 retraces | 5.0 in each boot (boot 1 over its 40 active seconds) | 5.3–5.6 | 2.8–5.6 |

  The two busy-PC device-clock traces (15.8–17.2 updates/s at 51–55 retraces/s) give the same gaps and 5.3–5.6 sequences per 1,000 retraces.
- **Rate in seconds.** 5.0 per 1,000 retraces at 59.83 retraces/s is about 18 attack sequences per minute on the console, against 19–20 in the develop runs. Each sample holds only 12–20 attacks. Mizar's choice of attack varies, and the owner played while the PC runs stood still, so a difference of about 10% is within the spread.
- **Result.** Mizar's attacks are not sped up on PC.
  - Game time runs at the console's speed.
  - Each attack's internal timing matches the console's within one game update.
  - Attacks arrive at the same rate within sampling spread.
  - The develop build reproduces the console's gaps, including the 132-retrace wait between eye-beam pairs.
  - The fight most likely felt faster because earlier develop builds ran it at 0.87–0.94× speed ([PERF-DEVICE-CLOCK](device-clock-play-speed.md)). Current builds match the console.
- **Remaining difference (release lanes).** At 2 retraces per update, the short wait between eye-beam pairs is 126 retraces, against the console's 132–134. That is about 0.1 s, or 5%. The likely cause is update granularity: the game checks its timers once per update, so at 3–4 retraces per update a timer ends further past its target. This has not been traced in code. It is the game's own behaviour at a higher update rate, not a change in game speed.
- **Analysis corrections.** `analyze_mizar.py` had two faults, both now fixed.
  - It computed attack gaps across the reset between boots, which produced negative gaps. It now keeps gaps within one boot.
  - It compared rates against the per-event PC ranges. Its PC reference now uses the per-update recount.
  - Rerunning it on the ares qualification gives the same values as before.

## Remaining limits

- The automated PC runs stand still with infinite health. Mizar's choice of attack may depend on the player's position and actions. Rates from a played console session are therefore compared as ranges; the gaps within attacks are compared directly.
- The console rates come from two short windows: 40 s with 12 attack sequences and 60 s with 18. They can show that the rate is not markedly higher on PC, but differences under about 20% are within the spread.
- The cause of the release lanes' shorter wait between eye-beam pairs (126 against 132–134 retraces) is inferred from update granularity, not traced in the game code.
- One NTSC console and one save were measured. PAL hardware was not recorded.
