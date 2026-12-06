# Jet Force Gemini Recomp v1.5.2

Version 1.5.2 carries the two presentation corrections accepted in the USA Windows preview. It follows the three-region v1.5.1 package.

## Aiming above the original frame rate

The center and outline use the same sight pose for each displayed frame. The USA Bog replay at 120 FPS showed one center and one outline in all 30 measured aiming frames, with at most 2.47 output pixels between their centers. The owner confirmed the preview during local play. This evidence covers the USA replay.

## Main-menu animation

The renderer now reads the hardware video field number and timestamp from the same interrupt. A foreground comparison delayed the game thread once for 480 ms. The previous preview produced 74 further long holds over 38.23 seconds. The corrected preview produced zero. The USA Play comparison also verified recovery with Direct3D 12 and Vulkan. The retail USA ROM in ares displays a black frame during the separate transition into the title. [Timing investigation](../development/issues/controller-connection-stutter.md).

## Package

The Windows x64 package uses one launcher and supports USA, PAL and Japanese cartridges. Players import their own supported ROM. Regional build and startup checks cover package compatibility. The gameplay measurements above were taken on the USA preview.

## Published Windows package

GitHub published [v1.5.2](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.2) as the latest stable release on 2026-12-06. The launcher and tag identify `680c2d28796ac3b45977cbc2178555153110f2f6`. The three native runtimes identify `59c17d5d1892e05baf768c062738382cb0e0aa2e`. The release merge retained the same source tree. [Publishing workflow](https://github.com/TK22-26/JetForceGemini-Recomp/actions/runs/47585664376).

Each regional runtime verified its cartridge identity and completed a 200-retrace boot. The USA release runtime then replayed rapid Bog aiming at 120 FPS in Vulkan. All 30 sampled outputs showed the outline and center. The maximum measured separation was 2.22 output pixels across 30 measured images. The USA Direct3D 12 menu recovered from one 480 ms thread pause with zero prolonged sequences over ticks 930 through 1999.

A fresh download of the public ZIP, SHA-256 file and inventory passed the release verifier. The ZIP SHA-256 is `fe2e738a337ca3b0cbc05b6ad92fec4b72731c27edcd92e82b4d190446c4c495`. PAL and Japanese coverage in this patch consists of build, program identity and startup verification. The aiming and delayed-menu replays used USA.
