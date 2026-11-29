# Dark triangle on the Vela exit door in the Brig

The fixes in this record shipped in [v1.5.1 for Windows x64](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.1). [Publication checks and regional scope](../../releases/qualification-1.5.1.md#published-windows-package)

**Fixed and verified in the local November 28 USA preview at 120 FPS.** A dark triangle briefly covered the gold door as Juno approached on the first save. It cleared while Juno was still moving.

## Reproduction and evidence

Load the first save, select Juno and walk along the glowing blue aisle toward the Vela exit door in the S.S. Anubis Brig. In the owner's recording `2026-11-28 18-02-59.mkv`, watch the door panel just before Juno reaches the short ramp.

| Recording time | Door panel |
| --- | --- |
| 26.142 s | The gold and blue door pattern is visible across the panel. |
| 26.150 s | A dark triangle appears from near the top centre down to the lower-right corner. It cuts across the door pattern. |
| 26.167 s | The same triangular area has lightened, revealing more of the pattern underneath. |
| 26.192 s | The panel looks normal again. |

The change can be seen on the upright door while Juno's ordinary shadow is visible on the aisle below. The private evidence sheet `owner-video-reviews/20261128-180259/vela-door-frames.jpg` shows four timestamped crops of the same panel. The recording runs at 120 frames per second. The local USA preview used D3D12 and its manual-play profile was configured for 120 FPS with VSync off. The [first-save freeze report](first-save-freeze-native-bugs-preview.md) records the preview identity.

## Cause and repair

The first replay veered toward the wall beside the exit. A centred stick reproduced the triangle while approaching the ramp. It repeated when Juno stood against the locked door. The renderer was advancing its mesh index for raw rectangle draws. Later draws then inherited the wrong geometry's colour history. At retraces 4723, 4810 and 4897, the trace paired black primitive colour from the previous draw with white on a different triangle. The first interpolated frame darkened that triangle, and the game endpoint displayed the normal gold door. Juno's shadow on the floor remained visible throughout.

Mesh colour history and its diagnostic now follow RT64's indexed and raw draw streams. The [Juno selection report](juno-first-save-selection-flash.md) records the shared repair and its mixed-projection test. Both fixes apply independently of **Fix native N64 bugs**. The [moving character shadow report](github-character-shadow-jitter.md) covers a separate effect.

## Verification

The matched diagnostic replay cleared the triangle at seven checkpoints on the approach and at the door. All seven sampled game endpoint thumbnails matched. At retrace 4810 in the packaged builds, 8,092 of 15,649 gold pixels in the measured region darkened by more than 40 luminance levels in the old preview. The fixed frame had 22 such pixels and no triangular patch. The full-resolution door panel below the HUD matched byte for byte at the game endpoint. The upper HUD differed between those captures. A second run of the unmodified preview reproduced that HUD variation and then matched the repaired build across the entire 640 × 480 endpoint, including the HUD.

The verified local USA runtime SHA-256 is `7d08087c18968e66bd4ba23886aece275d0bbb455e5038619dad16f40c78f2db`. Private evidence is filed under `juno-brig-visuals-20261128`, including the before-and-after frames and `verified-rendered-frames.json`. Live validation covers USA D3D12. Owner acceptance and public release are pending.
