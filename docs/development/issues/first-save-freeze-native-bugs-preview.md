# First save freezes in the S.S. Anubis Brig

The fixes in this record shipped in [v1.5.1 for Windows x64](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.1). [Publication checks and regional scope](../../releases/qualification-1.5.1.md#published-windows-package)

**Fixed and verified in the local November 28 USA preview with Fix native N64 bugs On.** The November 27 preview could stop accepting input after the first save loaded and Juno started moving in room 241. This blocked further play until restart. The owner reported it in ordinary launcher Play at 120 FPS. Selecting the slot alone did not trigger it consistently. The Flash save matched the staged checkpoint byte for byte.

## Evidence and cause

In the owner's frozen session, Juno had moved from approximately (-1464, 0, -65) to (-233, 0, -74). Over 59 seconds, the video retrace count advanced from 6502 to 10036 while controller polls stayed at 789. The main guest thread was parked in the clone-shadow overlay, called by `rcpWaitDP`, waiting on an empty `cloneDoneMsgQueue`. The last clone task had no outstanding processor work and retained only the yield-request flag (0x10). D3D12 had presented successfully.

The original scheduler can lose a task completion. When the display processor finishes first, its callback leaves completion to the signal processor. If the scheduler has requested a yield and the signal processor finishes the task before yielding, the signal-processor callback clears its pending bit and skips the game's completion routine. The scheduler releases the finished task, but the game thread waits indefinitely for its message. The same branch is present in the USA, PAL and Japanese ROMs. The frequency on physical N64 hardware is unknown. [Original scheduler source](../../../tools/upstream/Jet-Force-Gemini/src/sched.c).

## Repair

With **Fix native N64 bugs** On, that one late-yield path rejoins the original completion branch. The game sends its own message, including its usual last-frame deferral when applicable. Genuine yields still requeue for resumption. Off selects the original handler. Each regional build checks every original instruction in the target handler against a known digest. [Regional handler generator](../../../scripts/build/prepare_scheduler_completion.py) and [runtime dispatch](../../../src/boot/native/guest_execution.cpp).

## Validation

Loading and walking from untouched copies of the save succeeded on the old build in ordinary timings. To exercise the captured race reliably, a private debugger staged the outstanding yield request on a real Brig clone task after the game's display-processor callback had run. It left the game's signal-processor result and completion handlers in control. Each row below is a separate USA play session from the same save copy.

| Build and setting | Game updates over 720 video retraces (12 seconds) | Controller polls | Result |
| --- | ---: | --- | --- |
| November 27 preview, On | 0 | 1598 to 1598 | Juno froze on the same empty queue and guest receive instruction as the owner's capture. |
| November 28 preview, On | 240 | 1600 to 1840 | The completion fired once and Juno continued moving. |
| November 28 preview, Off | 0 | 2873 to 2873 | The original freeze returned. |

The [scheduler regression](../../../tests/build/test_scheduler_completion.py) also ran 48 permutations per revision using each game's generated SP, DP and completion routines. Coverage includes both interrupt orders, genuine and missed yields, normal messages, and last-frame deferral. Separately, the installed USA launcher started the first-slot copy without the debugger and recorded movement in playable room 241. An initial launcher test with a ROM reference into another profile failed region discovery. The verified preview has its own private ROM import and save copy.

The verified local USA runtime SHA-256 is `a99bac3bc8d56ac7473eaa568c89bf25225787263495131465e142984edccb01`. The November 27 runtime SHA-256 was `91395503ac511b90ed6a8d9dfed8068b99f39558568392bad713858fe7cb03ca`. The private incident folder `first-save-freeze-20261128-065557` retains the freeze capture, replay evidence and binary identity. Live gameplay acceptance here covers the USA Brig route. PAL and Japan were checked at the scheduler level. This change is available in the local preview. The [room 39 slowdown](ss-anubis-moving-platform-slowdown.md) has its own measurements.
