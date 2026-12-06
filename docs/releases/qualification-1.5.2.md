# Jet Force Gemini Recomp v1.5.2

Version 1.5.2 carries the two presentation corrections accepted in the USA Windows preview. It follows the three-region v1.5.1 package.

## Aiming above the original frame rate

The center and outline use the same sight pose for each displayed frame. The USA Bog replay at 120 FPS showed one center and one outline in all 30 measured aiming frames, with at most 2.47 output pixels between their centers. The owner confirmed the preview during local play. This evidence covers the USA replay.

## Main-menu animation

The renderer now reads the hardware video field number and timestamp from the same interrupt. A foreground comparison delayed the game thread once for 480 ms. The previous preview produced 74 further long holds over 38.23 seconds. The corrected preview produced zero. The USA Play comparison also verified recovery with Direct3D 12 and Vulkan. The retail USA ROM in ares displays a black frame during the separate transition into the title. [Timing investigation](../development/issues/controller-connection-stutter.md).

## Package

The Windows x64 package uses one launcher and supports USA, PAL and Japanese cartridges. Players import their own supported ROM. Regional build and startup checks cover package compatibility. The gameplay measurements above were taken on the USA preview.
