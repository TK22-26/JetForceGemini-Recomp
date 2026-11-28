# PC controls

The launcher offers original N64 mapping and optional Modern Controls. v1.4.0 supports Modern
controls for P1-P4 with independent devices, bindings and camera preferences. Original mapping
remains available for every port. Broader physical-controller and multiplayer qualification continues;
see [known issues](../known-issues.md).

## Assign a device and choose a style

Open **Controllers**, choose P1-P4, and use **Add device** or **Change device**. Connected devices
already assigned elsewhere are excluded. An unplugged device retains its bindings; **Remove**
disconnects the player without erasing them. Switching styles preserves both layouts.

- **Controller Mapping** binds physical inputs to N64 controls. Match its Normal/Expert preset
  to the game's own Control Mode; changing the launcher preset does not change the game's save.
- **Modern Controls** binds gameplay actions. Selecting it enables the style immediately.
  Original mapping is the default when no Modern profile exists.

## Default Modern bindings

| Action | Keyboard and mouse | Xbox / DualSense |
|---|---|---|
| Move / strafe | WASD | Left stick |
| Look | Mouse | Right stick |
| Aim / fire | Right / left mouse | LT / RT; L2 / R2 |
| Jump | Space | A / Cross |
| Crouch | Ctrl | B / Circle |
| Interact | E | X / Square |
| Previous / next weapon | Wheel down / up | LB / RB; L1 / R1 |
| Assign / recall a weapon favorite | Optional N64 D-pad bindings | D-pad up, right, down, left |
| Select an owned weapon | Number row 1–9 | Four native favorites |
| Sniper magnification | Middle mouse while scoped | Right-stick click while scoped |
| Pause | Tab | Menu / Options |
| Menu select / back | E / Q; right-click also goes back | A / B; Cross / Circle |

### Weapon shortcuts in the development build

On a Modern controller, move the stick to browse the pause menu. Open **Weapons**, highlight an owned weapon and press a D-pad direction once to assign it. Press that direction during play to equip it. The game saves four directions. Each character can recall the weapons they own.

On a Modern keyboard, **1** selects Pistol, **2** Machine Gun, **3** Plasma Shotgun, **4** Sniper Rifle, **5** Shocker, **6** Flamethrower, **7** Tri-Rocket Launcher, **8** Homing Missiles and **9** Grenades. All 15 weapons and utility items have editable bindings. A key press for an unowned item leaves the equipped weapon alone. Press the key again after collecting it.

**Graphics → Enhancements → Show weapon shortcuts** defaults to On. With a controller, the available assigned weapons surround a dark gray D-pad beneath the ammo panel. The left weapon lines up with the ammo panel’s left edge. Entering gameplay, changing an assignment or tapping the D-pad shows the shortcuts at full brightness for two seconds. They then fade to 40% over a third of a second. A tap also brightens the graphic when the weapon is already equipped. Cycling weapons fades the graphic while the native dropdown extends. A D-pad recall leaves the dropdown at rest. Keyboard and mouse use the original ammo panel with either setting.

Use the input diagram or **Keys & buttons** to rebind. Five mouse buttons, wheel directions,
keys, pad buttons, triggers and stick directions are supported. Release held inputs before capture;
Escape, focus loss or device loss cancels it. Escape and F11 retain launcher shortcuts.

Modern ground movement normally strafes relative to the camera. Aim can be held or toggled;
jumping while aiming retains the reticle and scope through takeoff and landing. Release Aim to
leave the aim camera; leave aim before crouching. Native jump motion and collision remain active.

## Sensitivity, rolling and Floyd

Camera, aiming and scope sensitivity are independent, with X/Y inversion and vertical scaling.
Controllers add movement/look deadzones and response curves. Saved choices survive reconnection.
Capture releases for focus loss, settings, guest pause and cinematics; reconnection requires neutral input.

Juno and Vela can roll sideways from crouch/crawl. **Roll Left/Right** are optional unbound actions.
**Automatic movement rolling** defaults On; turn it Off to keep only explicit roll buttons.
Manual rolls retain native posture gates, opposing directions cancel, and Lupus cannot roll.
See the [roll investigation](../development/issues/github-modern-controls-side-roll.md).

In Floyd missions, mouse movement steers; W supplies thrust, S brakes, A/D strafe and left-click
fires with default bindings. Controller **Invert Floyd flight steering** is independent of normal
look inversion and defaults to the original aircraft direction. Co-op Floyd joins through the
assigned player's Start/Pause action. Native mission entry requirements, including tokens, still apply.

## Native menu navigation

P1 Modern mouse input supports title choices, save-slot selection and starting a selected save,
main pause icons, pause Options icons and character-selection arrows. Targets follow the game
viewport and exclude black bars. The first click after returning from another application activates
the window without also issuing gameplay input.

Movement keys navigate menus, E selects and Q/right-click goes back. E on the map retains travel
confirmation. Nested settings, copy/erase, naming and dialogue are not a complete mouse interface;
use directional input for unsupported pages. Explicit remaps remain supported.

## Modern control additions in v1.5.0

**Advanced > Free movement by default** lets movement turn the character while the mouse/right
stick controls the camera independently; aim temporarily restores Modern aiming. **Toggle movement**
is assignable and starts unbound. **Combat transparency** can disable ordinary aim/combat fade while
retaining camera-proximity fading. The November 8 build uses a 180-unit minimum for ordinary ground Aim when this is Off (the owner requested 10% closer than the initial 200-unit candidate), before native collision and easing; sniper optics retain their original framing. The owner approved the closer-camera build; regional/device coverage was not specified. These per-player preferences are shared across Modern device types;
profile schema 8 migrates schemas 1-7 without discarding bindings.

The Combat transparency option and approved Aim-camera framing are released in
v1.5.0. The owner-approved reply was posted and GitHub issue #52 closed November 9,
with reopening offered if still troublesome. This status update adds no new
regional or device verification.

The optional **Toggle movement** action is also released in v1.5.0. The
owner-approved reply was posted and GitHub issue #53 closed November 9, with
reopening offered if it does not work as expected. Existing owner acceptance
retains its recorded regional/device scope.

The local batch also maps configured Fire to Floyd objective pages while paused and adds arcade
boost/trap/brake actions. These changes have automated coverage and retain their individual owner-review
status: [free movement](../development/issues/github-modern-free-movement.md),
[transparency](../development/issues/github-combat-player-transparency.md),
[Floyd objectives](../development/issues/github-floyd-objectives-controls.md), and
[arcade traps](../development/issues/github-arcade-trap-controls.md). They are not v1.4.0 release claims.

**Arcade traps (#50) are manually tested and owner-approved on USA, PAL and JP**
as of November 8. Correcting the original race module ID and fixed-camera gates
lets qualified races accept native vehicle actions while retaining their overview
camera. Use configured Fire (RT with default Modern controller bindings) to
deploy a held trap. The fix is released in v1.5.0; the owner-approved reply was
posted and GitHub issue #50 closed November 9, with reopening offered if still broken.

The owner confirmed **Floyd objectives (#49) fixed** on November 8. Use the
configured Fire action while paused in a Floyd challenge to cycle objective
pages. This owner acceptance is recorded separately from the automated remapping
checks; the confirmation did not specify additional regions or input bindings.

## Compatibility and evidence

Original `controller.ini` / `pc-input.ini` mappings remain independent of `modern-controls.ini`.
Keep profile backups when moving between builds with different schema support. XInput rumble is
available; native SDL/DualSense rumble, gyro and adaptive triggers remain future work.

[Implementation and historical qualification](../development/runtime/modern-controls.md) separates
code design and original-ROM comparison from these instructions. [Issue records](../development/issues/README.md)
retain failed experiments, source identities, reported regressions and actual verification limits.

## Current local camera corrections

The v33 replacement starts the Modern Aim return gently, separates authored
position changes from obstacle recovery, and clears old recovery when native Aim
owns the camera. The owner confirms natural scope-in and smooth scope-out on
PAL/controller. All three versions pass the targeted native checks; USA/JP still
await manual verification. The local v33 build is unreleased. See the
[Aim-release record](../development/issues/modern-aim-release-camera-snap.md).
The owner accepts the separate [backward body-tilt correction](../development/issues/pal-modern-backward-body-tilt.md)
on PAL with a controller. These local results are not v1.4.0 release claims.

Windowed relative mouse capture is owned by the render-window thread and locks
the desktop pointer at the client center while consuming raw motion. Menus,
settings and focus loss release it. The [Proton confinement implementation](../development/issues/proton-mouse-confinement.md)
passes local Windows/X11 checks. After an earlier failed retest, the owner manually
confirms the current build is fully working on Bazzite on November 8. The precise
cause remains unconfirmed; API acceptance alone is not proof of physical confinement.
This acceptance is local and unreleased; separate regional/Steam Deck coverage is
not inferred.

The owner confirms #53 (bindable Movement toggle) and #55 (Free movement by
default) were already tested and approved as optional Advanced controls. Their
acceptance is separate from the later Aim-release and #52 camera changes; the
confirmation does not specify regional/device coverage.

Both options are released in v1.5.0. The owner-approved replies were posted and
issues #53 and #55 closed November 9, with reopening offered if the options do
not work as expected. This administrative update does not expand the recorded
verification scope.
