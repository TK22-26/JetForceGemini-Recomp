# Live frame-rate settings

**Verified in the Windows checkout.** The desktop Video dialog applies a
draft when the player chooses Apply. The Start + Back menu applies each
change immediately. Both retain the current game when switching graphics
devices. This change has not been released.

## November 26 review of GitHub #63

The owner requests that every Video setting take effect during the same game
session. The November 11 report gives no build, graphics API or hardware.
The known impact is an interruption to play when changing rendering options.
The report requested live changes during Play. [GitHub issue #63](https://github.com/TK22-26/JetForceGemini-Recomp/issues/63)

The earlier Windows test made the symptom measurable. In a session targeting
360 FPS with VSync enabled on a 240 Hz display, saving VSync off left the
effective target at 240 until the next game launch. Saving 144 in the next
session likewise left its target at 360 until relaunch. These were effective
targets, not measured delivered frame rates. The November 26 review traced
the current code. It did not include a new gameplay run. [Prior three-session verification](../../features/high-refresh-rendering.md#rmlui-window-and-restart-verification-2026-10-11)

| Video setting | Behavior before the implementation |
| --- | --- |
| Window mode, window size, pause when inactive | The launcher applies the change to the active window or its pause policy. |
| Fog strength, actor detail, shadows, controller weapon shortcuts | The launcher sends each value to the running game. Its window handler updates the corresponding runtime preference. |
| Motion blur | The renderer reads a runtime preference while drawing. Initialization sets it from the profile. Apply saves the selection but sends no blur update. |
| VSync | The renderer initializes the presentation policy and sets VSync on the swap chain before its presentation loop. A live toggle needs to update both. |
| Original, Custom, Unlimited and the custom cap | Renderer creation sets the RT64 refresh target, buffering mode and interpolation configuration. The game also chooses when to present and whether to track object identities. |
| Graphics API | RT64 selects the graphics device during setup. JFG currently allows one active renderer capture context. Switching between D3D12 and Vulkan needs an explicit handoff of renderer ownership. |

Both the desktop dialog and the Start + Back menu reach the same launcher
Apply handler. The desktop dialog keeps edits pending until Apply. The
controller menu sends each adjustment and displays the same next-launch
notice even for fog. The settings UI tests check that values were saved.
Effective renderer state and frame output are the acceptance criteria here.
[Launcher Apply](../../../launcher/native/frontend_win32.cpp), [game window handlers](../../../src/boot/native/live_window.cpp), [renderer setup](../../../src/boot/native/live_tasks.cpp), [RT64 shell](../../../src/renderer/rt64_shell.cpp), [presentation thread patch](../../../cmake/renderer/rt64_video_settings.cmake)

### Original implementation plan

1. Send blur and VSync through the existing live settings path. Apply VSync
   on the presentation thread. The pinned D3D12 backend reads a flag at
   present. The Vulkan backend requests a new swap-chain present mode on its
   resize path, with immediate presentation dependent on device support.
   Verify both backends. For FPS changes, publish the RT64 queue
   configuration and update JFG's presentation and interpolation settings
   together at a frame boundary. Reset interpolation history when crossing
   between Original and interpolated output.
2. For an API change that requires a different device, keep the running game
   and guest memory, drain outstanding GPU work and reinitialize rendering.
   Restore the previous working API on setup failure and report the active
   choice. The renderer owns framebuffers and capture hooks that must survive
   or be restored through this transition.
3. Exercise both menus in the same level. Keep desktop Apply/Cancel semantics.
   Use the first frames after resume to check Original → Custom 120 → Custom
   60 → Unlimited → Original, both VSync states, and a scene with visible
   motion blur. Record the active target, actual presentation cadence, guest
   timing and reticle/HUD continuity. For an API switch, also verify the
   selected backend, unchanged process and game progress, and recovery from
   an unavailable backend. Update the restart notices to reflect each
   confirmed result.

## Implementation in the working checkout

The desktop Video dialog sends its draft on Apply. The controller menu sends
each edit. Both use a versioned message to the hosted renderer. A sequence
number identifies each complete request so a later slider edit can supersede
an earlier one. The game consumes it on the graphics submission thread,
including while the launcher has paused gameplay.

Frame mode and cap changes update RT64's workload and presentation queues.
Crossing between Original and interpolated rendering starts a fresh pose
history. The swap-chain owner applies VSync before checking whether Vulkan
needs to replace the chain. Motion blur uses the same preference at startup
and at subsequent draws.

A backend change waits for guest graphics writeback. The game copies the
renderer's completed RAM image, releases its device and creates the requested
device on the existing window. Game memory, save bindings and VI registers
remain owned by the running guest. If setup fails, the game reopens the last
working API and tells the launcher which preference to display. The launcher
persists the new API only after acknowledgement. Older runtime bundles still
use their startup preferences.

The following runs exposed additional device-lifetime and test-fixture problems.

The first hosted gameplay run retained its process across D3D12, Vulkan and
Automatic. On close, the session monitor rejected the successful guest exit.
RT64 printed adapter details on stdout during each live device setup, before
the single JSON result expected by the monitor. The device factory now
isolates that output on startup, switching and recovery. This keeps the
existing close-result validation in effect.

Forcing Vulkan's loader to use an unavailable driver restored D3D12. Its
successful presentations reported the newly requested 90 FPS target and
VSync off. The loader also wrote extension diagnostics on stderr. The Play
monitor previously mixed that stream into the JSON result, which rejected
the recovered session on close. Play now forwards child diagnostics on
stderr and validates stdout independently.

An additional gameplay image check found a Vulkan readback crash after a
successful switch. Symbols placed the fault in Plume's texture-copy code.
The pinned Vulkan backend treated a buffer destination as a texture. The
candidate adds a Vulkan image-to-buffer copy, checks the surface's transfer
capability, invalidates mapped readback memory and releases the readback
buffer before destroying its allocator. A rapid second API change also
exposed a wait for a future VI. Device retirement now uses RT64's queue
shutdown, and a mode change preserves immutable snapshots already queued
for presentation while starting new interpolation history on the submitter.

### Investigation findings from gameplay and menu tests

The first rapid return to D3D12 stalled before the first Vulkan present.
A later run completed and returned a valid scene image. Repeated switching
while paused reproduced the stall.

The desktop fixture originally supplied five identical duplicate polls to the
launcher's retrace-ordered reader. Removing those duplicates from the private
test input preserved its per-tick values and allowed the menu test to reach
gameplay. The renderer tests used the original poll recording.

In the repeated-switch test the first paused Vulkan → D3D12 return stalled.
A process snapshot placed the game thread in the RT64 buffer uploader
destructor waiting to join its worker. The worker set its own running flag
on startup, so it could overwrite a stop that arrived before its first
instruction. The creator now sets the flag before starting the thread and
clears it under the condition variable's mutex before notifying it.

A separate RmlUi pointer trace showed the correct button under the reported
release coordinates while the hover target was empty. The desktop Video
window now uses the coordinates on both button events. The integration
fixture also waits for the separate settings process to finish before
reopening another one.

### Final verification

| Check | Observed result |
| --- | --- |
| Desktop Video in a running game | Apply changed the live renderer and saved its selection. Cancel discarded the draft. Fullscreen, windowed mode, pause and resume passed. Separate real-launcher runs verified a successful API change and recovery to the saved preference when Vulkan could not start. |
| Start + Back and desktop UI | 442 controller-menu checks and 304 Video UI checks passed, including the restored graphics API and a mouse leave between press and release. |
| US Bog replay | One process and render window presented at targets of 60 and 144 FPS, with median intervals of 16.67 and 6.94 ms. Original had zero intermediate poses in its settled sample. Unlimited enabled the uncapped policy. A stream of 41 cap edits settled at 165. |
| VSync and pause | Actual Vulkan presents reported VSync on and off. A paused D3D12 to Vulkan switch held guest VI 4530 until resume. |
| Device lifetime | One session completed 48 alternating D3D12/Vulkan changes while paused or playing. Vulkan and D3D12 readbacks each contained an 800 × 600 gameplay image. |
| Unavailable Vulkan driver | D3D12 recovered, the other edits took effect at a 90 FPS target with VSync off, and the game continued and exited cleanly. |
| Renderer regression checks | Presentation cadence, deadline waiting, interpolation history, interpolation traces and video settings passed. |

Hardware verification used a GeForce RTX 5090 on Windows with the US game.
Other drivers, Wine and regional game builds still need their own coverage.
The hardware decides which Vulkan presentation modes are available. An API
change can briefly interrupt drawing while creating the replacement device.
