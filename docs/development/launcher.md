# JFG Launcher guide

The Windows launcher imports your supported North American ROM once and runs
the bundled game in one window with in-game menus, controller settings, live
tools and support reports. Start with
[getting started](https://github.com/TK22-26/JetForceGemini-Recomp/blob/main/docs/getting-started.md)
for downloads and check [known issues](https://github.com/TK22-26/JetForceGemini-Recomp/blob/main/docs/known-issues.md)
before installing.

## First setup

1. Extract the complete release ZIP and open `JFG-Launcher.exe`.
2. Select your supported US big-endian `.z64` ROM. The launcher verifies and
   imports a private copy into `roms/jfg-us.z64` under your profile.
3. Click **Play**. The ROM card disappears after import; use **Game > Select
   ROM...** to replace the imported copy later.

The original selected file is no longer required after import. The launcher
checks size, byte order and SHA-1 (`493ced9008dbe932d6e91179b68e8630cf23a023`)
locally; it never downloads a ROM or uploads it. The complete release contains
matching runtime libraries and requires compatible hardware graphics on
Windows 10 or 11 x64. Players do not need development tools. **Game > Verify
game files** validates the bundled runtime and imported ROM.

Developers can still build from source; see [ROM build setup](rom-bootstrap.md)
and [release packaging](../maintenance/releases.md). Local experimental builds require a
matching package manifest and runtime beside the launcher.

## Regional development contract

Released packages retain their documented US support. The current development
launcher recognizes the catalogued US, PAL and Japanese retail inputs in all
three standard N64 byte orders. It normalizes only its private copy and records
the detected revision. Development Play admits all three exact revisions with
a matching verified bundle. Scoped native and launcher checks pass; campaign,
feature and release acceptance remain separate from ROM recognition.

A development runtime bundle contains `jfg-program.json` beside the executable
and required host libraries. The manifest follows
[the program bundle schema](../../schemas/native-program-bundle.schema.json).
The executable's `--describe` query reports its embedded ROM/model/input identity
without loading a ROM or opening saves. Before Play, the managed helper checks
file hashes and compares the query result with the manifest and imported ROM.
It holds read leases on the ROM and runtime files until the game exits. Both
frontend Play/direct-Play and the preview launch use `RegionalSession`.

Bundles may live directly beside the launcher or under
`runtimes/<revision-id>/`. Discovery chooses only an exact matching descriptor;
a filename or sidecar cannot relabel a different revision. Old development
binaries need a fresh regional build manifest. The post-link helper
`scripts/release/program_bundle.py` requires the successful native build receipt,
captured source inputs and matching generated corpus before publishing one.
This candidate manifest does not replace release review or qualification.

The selected profile keeps shared controller, audio and display preferences.
Existing US campaign saves remain at the historical profile root; existing US
navigation saves keep their sibling `navigation-mod` path. PAL and Japan use
`<profile>/revisions/<revision-id>/`, with a separate `navigation-mod` child.
Each namespace has a `rom-revision.txt` identity marker. Existing unidentified
PAL/JP save files are rejected rather than assigned a region; there is no
automatic cross-region save copy or conversion. Build updates do not move saves.
These paths intentionally preserve the existing US installation without a
physical save migration; marker publication is atomic and repeatable.

## Files and locations

| Path under `%LOCALAPPDATA%` | Contents |
|---|---|
| `JFGRecomp\profiles\default` | Saves, remembered selections, `controller*.ini`, `pc-input*.ini`, `experimental-controls.ini`, `audio.ini`, `video.ini` (**Open saves**) |
| `JFGRecomp\profiles\navigation-mod` | Separate save copy used by the navigation mod |
| `JFGRecomp\source` | Pinned source checkout |
| `JFGRecomp\setup.log` | Setup diagnostics |
| `JFGRecomp\support-exports` | Support ZIPs you create |
| `JFG\b\<checkout-id>` | Dependencies, generated inputs, game builds and build logs |

Builds from previews before 0.4.0-preview.2 remain in their original
`tools/private/local-builds` folders; nothing is moved. Only one launcher runs
per Windows session, and closing it stops the game and waits for saves.

## Playing

Use the menu bar during play: Game, Controllers, Video, Audio, Tools and Help.
F11 toggles fullscreen. The embedded game remains in a centered 4:3 area;
the original game controls its cinematic bars. Esc opens or closes the Game menu; in
fullscreen the menu bar stays hidden until Esc or F10. Settings dialogs pause
the game at a frame boundary and resume it when closed; menu dropdowns do not
pause. **Video > Video settings...** opens a separate RmlUi window with window
mode/size, **Pause when inactive**, Graphics API, VSync and Original/Custom/Unlimited rendering.
Custom offers a 60-1000 FPS slider and exact number; Unlimited removes the cap
with VSync off. Apply saves and closes, while Cancel discards edits.
Rendering changes apply on the next game launch; stop and start the game to
apply Graphics API/FPS/VSync changes. No launcher or Windows restart is needed. The restart
chip is hidden when no game is running. Display changes apply when saved.
High-refresh modes are
[experimental](../features/high-refresh-rendering.md); Original is the default.
**Stop** returns to the home screen after saving.

The Game menu's saved shortcut starts `JFG-Launcher.exe --play --profile
"<folder>"`, which opens straight into the game with the same menus and save
handling as **Play**. Close any running launcher before opening a different
profile, and recreate older shortcuts that target the setup helper directly.
For local cutscene tests, use a separate profile folder with
`--input-replay "<file>"` and `--progress-output "<file>"`, which require
`--play`. Ordinary play ignores inherited diagnostic environment variables.

| Keys | Action |
| --- | --- |
| W, A, S, D | Analog movement |
| Shift | Full stick magnitude |
| Space or Z | A / jump |
| X / C | B / Z |
| Enter | Start |
| Q / E | L / R |
| I, J, K, L | C buttons |
| Arrow keys | D-pad |
| Escape | Game menu (standalone diagnostic game: exit) |
| F11 | Fullscreen |

## Controllers

**Controllers > Controller mapping...** opens the separate RmlUi editor.
Choose a player, then **Change device** to select an available connected
controller or **Mouse and keyboard**. Device assignments and bindings save
with the profile. Xbox/XInput and supported SDL gamepads use their matching
button labels. A saved disconnected device retains its bindings.

**Controller Mapping** preserves the original game's button mapping.
**Modern Controls** adds action bindings, dual-stick movement
and aiming, and mouse look. The modes remain available alongside one another;
there is no separate experimental gameplay toggle. Buttons, Sensitivity &
behavior, and Advanced have their own tabs. Keyboard bindings remain editable
in Controller Mapping mode.

Modern keyboard defaults use WASD to move, mouse to look, left/right mouse to
fire/aim, Space to jump and Tab to pause. Modern gamepads use left stick to
move/strafe, right stick to look, RT/R2 to fire and LT/L2 to aim. Bindings remain
customizable. Scope magnification, hold/toggle aim, sensitivity, deadzones and
other supported settings are saved per player. Keyboard **Original movement
acceleration** is under Advanced and defaults off.

See [PC controls](../features/pc-controls.md) for implementation evidence,
settings and remaining limitations. Original mapping and modern
bindings are retained separately when switching modes.

## Audio

**Audio > Audio settings** has a 0-100% **Volume** slider. **Mute / Unmute**
is in the Audio menu, and **Ctrl+M** works while the launcher or game is in the
foreground. Both apply live and are remembered; unmuting restores the chosen
volume. They change only the final PC output (the game's own music and SFX
levels still apply), and queued audio can take a few tenths of a second to
reflect a change. Normal and navigation-mod launches share these settings.

## Live map and inventory

**Tools** opens Live Map, Live Inventory, saved profiles, support reports and
the current export folder. Both tools follow the running game, show a waiting
state before gameplay, clear when the game stops, and label a launcher-paused
game PAUSED. They only read telemetry; they never change game memory.

- **Live Map** draws the current room's floors by height, the player, exits,
  items, NPCs, Tribals, living enemies and doors. Use the wheel to zoom at the
  cursor, drag to pan, and the corner zoom/**Fit** controls or **Fit room**.
  Select an object to see its requirements and rewards; **All object labels**
  (View menu, off by default) labels everything. **Map settings** has Display
  and AI tabs and pauses the game while open.
- **Live Inventory** shows weapons, keys, quest items and shared ship parts for
  Juno, Vela or Lupus, or follows the active character. Its artwork, including
  the character plaques, is extracted locally from your verified ROM; no game
  artwork is included in the launcher.

The [live map reference](https://github.com/TK22-26/JetForceGemini-Recomp/blob/main/docs/features/navigation-mod.md)
explains every view, marker and export.

### Live map mods

**Live map > Settings > Map settings > Mods** has three independent toggles,
all off by default:

- **Warp to exits:** double-click a loaded exit marker, or an exit in the
  inspector, to activate that exit and enter the next room. The game's normal
  exit requirements and area-clear prompts apply. Warping stops autopilot and
  rejects stale rooms, scripted scenes and already pending transitions.
- **Infinite health:** keeps your current character at full health.
- **Instant kill enemies:** defeats loaded ordinary squad enemies; Tribals and
  friendly NPCs are spared. Switching off does not revive enemies.

Choices are saved with your profile and apply on later launches, even with the
map closed. A loading failure shows **Error loading mods** and disables mods
for that connection; reopening the map or starting a new game retries.
**Restore defaults** turns all three off.

**Give all weapons** is a separate one-shot inventory/ammunition grant for the
current single-player character, not an infinite-ammo toggle. Saving retains the
grant. [GitHub #39](issues/github-give-all-weapons.md) reports no inventory change
on v1.3.0 and questions the action's placement in map settings; reproduction and
any UI-placement decision remain pending.

## Navigation mod

The optional **Navigation mod** checkbox enables full health, automatic
clearing of ordinary squad enemies, map exports and experimental automatic
navigation in Live Map. It uses a separate campaign profile created on first
use; controller and audio settings are shared. A complete native build beside
the launcher is selected automatically. See
[navigation mod usage and limits](https://github.com/TK22-26/JetForceGemini-Recomp/blob/main/docs/features/navigation-mod.md).

## Reporting a problem

Launch through `JFG-Launcher.exe` so a local support session is recorded. For a
freeze, leave the game open and click **Capture freeze** first. Then click
**Create support report**, choose the affected session, inspect the ZIP and
attach it to a
[playtest issue](https://github.com/TK22-26/JetForceGemini-Recomp/issues/new?template=playtest.yml)
with the level or menu, what you pressed, what you expected and whether it
repeats. The ZIP excludes ROM data, saves and personal paths. See
[playtesting and reporting](https://github.com/TK22-26/JetForceGemini-Recomp/blob/main/docs/playtesting.md)
for its contents.

## Updating

Extract each complete release into a new folder and launch its executable.
Keep the existing profile to retain saves, imported ROM, controller bindings
and other preferences. The launcher verifies the bundled runtime and libraries;
copying a launcher executable alone does not update the complete application.
Use **Game > Verify game files** to check an installation. A local development
preview is not a published release.

## Release notifications (current source; unreleased)

The launcher checks public GitHub release metadata in a separate background helper
at startup. A newer stable version produces a persistent home-screen notice.
**Help > Check for updates...** checks manually and shows installed/latest versions,
an error with retry when offline, and **View release / download**. This opens the
project release page; the launcher does not install files or alter saves. Extract
the full new ZIP into a new folder and run its launcher to retain the same profile.

Checks need no GitHub account. Only a public metadata request is sent, with no ROM,
saves or settings. Drafts and prereleases are excluded; version components are
compared numerically. Requests time out and response sizes are bounded. The existing
v1.1.0 package predates this feature. See the [issue/validation record](https://github.com/TK22-26/JetForceGemini-Recomp/blob/main/docs/development/issues/launcher-update-discovery.md).

### Release notification and design preview

At startup the launcher checks the project's latest stable GitHub release in a background helper. A newer version displays a large JFG-amber **Update available** card below Play. **What's new** opens the main GitHub repository page; **Update now** opens the GitHub release/download page. Help > Check for updates remains available. Current/older releases do not display the card; a failed check leaves play available and does not claim the installation is current.

For UI review only, `JFG-Launcher.exe --preview-update --profile <separate-folder>` displays a sample update without network discovery or a persistent fake result. The details panel labels the sample. Ordinary launch arguments use the real checker. This preview does not implement automatic installation.

The owner-approved card and browser actions are delivered locally from `628d1ff40ff14ce44a6921e89e594050b290b766`. Reopen High Refresh Preview or Jitter Capture for real discovery, or Update Button Preview for the forced sample. The game runtime and owner profiles are preserved. [Delivery and limits](../../evidence/launcher-update-button.json).

## Transient notifications (current source; unreleased)

Bottom-left controller/audio notices appear immediately in a vertical stack.
New notices enter at the bottom and push older ones upward. Every notice keeps
its own animation and 4.62-second lifetime; arrivals and consecutive duplicates
do not reset it. Reduced motion disables movement. A burst retains the eight
newest notices, without a waiting queue. Live-map mod-error notices use the same
presentation. [Implementation and validation](issues/launcher-notification-stack.md).

## Original N64 bug fixes (local candidate)

Open **Game > Settings...** and use **Fix native N64 bugs** under **Gameplay**. It starts On for new and existing profiles. Switch it Off to restore the original USA departure music selections, camera angle steps, Tawfret camera prop, pickups showing through vines, stationary ship exhaust, and gaps along the widescreen Start menu border. Off also restores an original graphics scheduler race that can freeze the Brig after loading the first save. Both the desktop window and the in-game **Video > Enhancements** menu save the same preference immediately. Music changes take effect on a subsequent departure.

## Data folder (v1.3 candidate)

Open **Game > Settings...** to see the current data folder. **Change directory...**
opens the Windows folder picker at that location. Cancel leaves everything alone.
Choosing a different folder copies saved profiles, settings and imported ROMs,
then restarts the launcher. Existing destination files are kept; only missing
files are added. Original files remain in place.

Choose a folder inside the game folder (for example, **userdata**) for a portable
installation. The location is stored relatively in **storage-location.txt**;
move that file and the data folder with the complete package. A chosen folder
outside the package is stored as an absolute path.

Without a saved directory choice, the default is LocalAppData/JFGRecomp.
An adjacent **portable.txt** still selects **userdata** when there is no saved
choice; **--portable** overrides the choice for a single launch. These manual
overrides do not migrate existing profiles automatically.

Stop the game before changing folders. An explicit **--profile** shortcut
retains its custom profile; open the launcher normally to change the default.
The launcher folder must be writable to remember the selection. Failed changes
leave the current location selected. Helper files, asset caches and support
reports follow the chosen root.

The native launcher and tool windows use Windows dark title bars, matching
the Scooby launcher. Windows retains its own caption buttons, snap layouts
and Windows 11 corner styling.

## Video Settings sidebar (v1.3 candidate)

Video Settings uses **Display**, **Rendering**, **Frame rate** and
**Enhancements** sections. Search finds settings across all four sections.
Switching sections retains pending edits; Cancel discards them and Apply saves
and closes. Rendering changes apply when the game is next launched.

**Enhancements > Fog strength** ranges from 0% (removed) to 100% (original, default).
Apply updates the running game immediately; fog does not require a restart.
It does not extend the game's draw distance. [Implementation and validation
status](issues/optional-fog-removal.md).

### Mouse support evidence candidate (2026-10-21, unreleased)

Support exports now include optional mouse.log evidence from instrumented
runtimes: the preceding 60 one-second snapshots of delivery counts, focus/capture
state and effective Modern mouse settings. Numeric fields are explicitly
allowlisted; coordinates, keys, window handles, device paths and personal game
data are excluded. Older runtimes leave this entry empty. Source/native tests
and the full-size export roundtrip pass; full runtime packaging and live
verification remain pending. This is diagnostic support for [#32](issues/github-mouse-look-and-inversion.md),
not a verified mouse behavior fix.

## Command-line launch

Use `JFG-Launcher.exe --play` to launch the configured game immediately after startup. Add
`--profile "D:/JFG-profile"` to select an existing profile; the profile must already have a valid
imported ROM and compatible runtime. `--portable` selects portable storage behavior. Missing setup
still requires completion through the launcher. These switches do not select an in-game save slot
or warp to a level.

The home screen lists USA, PAL and JP as selectable cartridge tiles. Imported
ROMs are verified against the supported catalog. The selected region survives
closing and reopening, including an empty selection; Play never substitutes
another region. Each region retains its own save namespace.

Use `--region usa|pal|jp` to choose a region at startup. `us` and `jpn` are also
accepted, case-insensitively. The argument overrides and updates the remembered
selection. Without `--play`, it opens the launcher with that region selected:

```text
JFG-Launcher.exe --play --region pal
JFG-Launcher.exe --region jp
```

See the [regional selector record](issues/launcher-regional-rom-selection.md)
for verification and pending owner review.

The runtime can also start without the launcher:

```text
jfg-native-boot.exe --rom "D:/Games/my-copy.z64" --save "D:/JFG-profile/jfg.flash" --controller-pak "D:/JFG-profile/controller-1.pak" --play
```

Supply the supported ROM and explicit save paths when testing a separate profile. This enters the
normal game flow, not a forced level. The launcher's `--play` is the convenient route for saved
settings and the hosted game window.

### Regional portable bundles

New portable packages use a schema-2 `jfg-package.json` index and
`runtimes/<revision-id>/jfg-program.json` for each included executable. The
launcher identifies the imported ROM, validates the selected manifest hash,
then checks the executable identity and locks its declared files for launch.
A missing matching revision cannot select another runtime. Source-built flat
bundles retain their own program manifest and the same session validation.
Development build admission includes all three exact catalog revisions.
Published v1.4.0 packages remain US-only; the [regional issue](issues/regional-rom-support.md)
records final candidate qualification and remaining gameplay/release checks.

The regional architecture candidate also checks `rom-revision.txt` inside the
native startup boundary, before opening either save device. A valid ROM does
not permit direct launch against a profile marked for another revision. PAL/JP
normal Play requires a marked persistent profile; the launcher/build tool owns
its creation. Bounded private probes can use unmarked inputs, and legacy US
raw files remain readable without guessing their region. Regional imports never
convert another revision's save.

Support reports retain the verified catalog revision and program build/model/
generation hashes from the active session lease. The sanitizer accepts only
catalog IDs and fixed-size hashes; ROM paths, bytes and save contents remain
excluded. [Support identity evidence](issues/regional-support-identity.md).

## Graphics API and standalone diagnosis (local candidate)

In **Video > Video settings > Rendering**, select **Auto**, **Direct3D 12** or
**Vulkan** and Apply. Stop and start the game to use the saved choice. Auto is
the default for existing profiles and retains renderer compatibility selection.
If an explicit API cannot start, select Auto or the other API and retain the
failed session in **Help > Support report**. This setting controls the game
renderer, independently of the launcher's composition backend.

The renderer API test preview includes `Test-Standalone.ps1`. Close the game,
then run `powershell -NoProfile -ExecutionPolicy Bypass -File
"<preview>/Test-Standalone.ps1" -Region usa` (or `pal` / `jp`). Omitting Region
uses the current selection. It uses the preview's same profile, video settings
and verified regional executable, with a standalone game window and support
logs. Close that game before returning to the launcher. Ordinary `--play`
shortcuts still use the hosted window. The script is a diagnostic preview
helper, not a new public launcher flag or a save-conversion operation.

For a meaningful comparison, keep ROM/save, Graphics API and window mode the
same and export both sessions. Success standalone implicates the hosted-window
interaction; it does not alone prove a launcher-only defect. See [#58's evidence
and limitations](issues/github-black-screen-audio.md).
