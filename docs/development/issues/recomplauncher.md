# RecompLauncher release integration (#71)

**Status** Verified in Windows packaging tests and a direct PAL launch.
RecompLauncher app verification and public release are pending.

## Report and cause

[GitHub #71](https://github.com/TK22-26/JetForceGemini-Recomp/issues/71)
requests setup from the player's cartridge dump, settings and save backups.
Low severity for Windows x64 players. Standalone play remains available.
The v1.5.2 ZIP omits `recomplauncher.json`. Its launcher can start a remembered
region, but cannot take a new ROM on the command line. The prebuilt release
verifier also rejects extra files at the ZIP root.

## Candidate and compatibility

- The [profile](../../../recomplauncher.json) launches `JFG-Launcher.exe --play --rom <file>`.
  The [frontend](../../../launcher/native/frontend_win32.cpp) passes this selection
  to the [existing import service](../../../launcher/windows/FrontendBridge.cs).
  Quick play waits for successful import. A bad pick must never start an older selection.
- [Cartridge IDs](https://gamefaqs.gamespot.com/n64/197682-jet-force-gemini/data)
  identify the USA, European and Japanese releases. JFG still normalizes byte order
  and checks the [full ROM identity](../../../config/roms/revisions.json).
  Keep the file selected in Easy Setup available for subsequent launches.
- RecompLauncher provides `RECOMPLAUNCHER_DATA`. Managed play uses its own
  `recompdata/profiles/default` folder and skips the launcher's GitHub update check.
  Existing standalone and portable profiles remain separate. The video controls
  write the existing [version 1 settings](../../../include/jfg/renderer/video_settings.hpp).
- Backups list FlashRAM, Controller Pak, revision markers and navigation initialization
  markers for all six [save locations](../../../launcher/windows/RegionalRom.cs).
  A restored PAL or Japanese save without its marker is rejected by design.
  Never back up the whole profile, which contains imported ROMs, tools and reports.
- The [packager](../../../scripts/release/package_beta.py) limits the ROM picker
  to installed regions. The [verifier](../../../scripts/release/release_prebuilt.py)
  checks the packaged manifest against source. Keep backup positions stable when
  releasing a subset of regions or changing the layout.

## Verification

Before the change, all 32 packaging and publication tests passed without checking
this integration. The initial SDK schema check rejected a string for the video
configuration file. Using a one-element list of path objects matches the schema.
The release regression checks the shape alongside the required INI keys.

### Windows x64 checks on 2026-12-18 UTC

- All seven nonempty region combinations passed the
  [SDK schema](https://github.com/elripalda/RecompLauncher/blob/main/docs/recomplauncher.schema.json).
  All 44 release tests passed, including missing and altered manifest checks.
- The Windows build passed 791 launcher, 28 setup, 6 graphics adapter, 27 storage
  and 81 update UI checks, plus the viewport tests.
- A private ZIP with the candidate launcher and all three verified v1.5.2
  runtime inputs passed the prebuilt verifier. The packaged executable opened
  without arguments and launched a verified PAL input using the manifest
  arguments, managed environment and an isolated muted profile. Stop returned
  cleanly. A bad replacement ROM failed without starting the remembered region.
- A local backup fixture copied and restored the PAL FlashRAM, Controller Pak
  and revision marker byte for byte. No cloud service was involved.

### Remaining checks

For live acceptance, install a new Windows ZIP in RecompLauncher. Select a supported
ROM, change a video setting, play, save and exit. Confirm the launcher returns to
the game page and restores the save and revision marker to an empty test profile.
Repeat for each region and navigation saves. Verify that an invalid ROM does not
launch a previous region and that ordinary standalone play keeps its existing profile.
The app UI, cloud sync, navigation restores and US and Japanese play still need verification.
