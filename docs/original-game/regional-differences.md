# Regional differences

## Leaving Walkway: departure music

| ROM / platform | Observation | Evidence limit |
|---|---|---|
| NTSC / physical N64 | Music is absent when leaving Walkway | Owner rechecked this exact departure; other proposed routes were not individually rechecked |
| PAL / original ROM in EmuHawk | Music is present | Owner confirmed the PAL session after loading Juno in Walkway; not a PAL hardware test |
| Japanese version | Music is present, per owner November 9 clarification | Test setup not supplied; no separate hardware or automated verification claimed |

Recorded 2026-10-31. The owner corrected an earlier mistaken request to restore this music as US
fidelity. On 2026-11-08 the owner classified #45 as a native NTSC bug and deferred a different
correction to a separate general native-bug-fixes update. On November 9 the owner reported
PAL/JP music present and USA absent, distinguishing that original regional difference from
the suspected USA bug. The hardware evidence remains scoped
to the reviewed Walkway departure.

The November 27 ROM comparison found a concrete selection difference in all three departures. Walkway, Sekhmet and Goldwood Lodge have header tunes 2, 21 and 23 in USA, and tune 7 in PAL and JP. The USA candidate uses the default-on **Fix native N64 bugs** preference to select tune 7 and keep it through the original handoff. Off restores each US choice. The Vela evidence comes from the ROMs and US Play traces. Individual hardware listening for those departures remains open.

[Music investigation](../development/issues/flight-transition-missing-music.md) retains the correction
and earlier attempts. [Regional runtime support](../development/issues/regional-rom-support.md)
now covers USA, PAL and JP; supporting a region does not establish its untested music behavior.
Private ROMs, copied saves and emulator state are not repository assets.
