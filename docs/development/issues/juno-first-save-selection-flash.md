# White flash when selecting Juno on the first save

The fixes in this record shipped in [v1.5.1 for Windows x64](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.1). [Publication checks and regional scope](../../releases/qualification-1.5.1.md#published-windows-package)

**Fixed and verified in the local November 28 USA preview at 120 FPS.** Selecting Juno during the camera pan previously washed the room nearly white for a single game update. Gameplay continued.

## Reproduction and evidence

Load the first save and select Juno. In the owner recording `2026-11-28 18-02-59.mkv`, the room looks normal at 9.075 s. At 9.083 s the game view turns nearly white, with Juno and the room still visible underneath. The wash fades across five recorded frames (1090 through 1094, counting from zero). By 9.125 s the scene has regained its contrast. The subsequent transition to black and into the Brig happens separately.

The recording is 1280 × 720 at 120 frames per second. The November 28 local USA preview used D3D12. Its manual-play profile was configured for 120 FPS with VSync off. The timestamped stills are retained privately in `owner-video-reviews/20261128-180259/juno-flash-frames.jpg`. The [first-save freeze report](first-save-freeze-native-bugs-preview.md) records the preview identity.

## Cause and repair

RT64 stores rectangle vertices separately from indexed meshes. The port's colour-history code advanced through mesh indices for both kinds of draw. On a quick confirmation, Juno's first full-screen teleporter rectangle picked up the identity of an unrelated triangle from the previous update. That triangle's primitive colour was opaque white. The rectangle requested white at only 13/255 opacity. Interpolation blended from the triangle's opacity and briefly covered the room.

The renderer now reads indexed faces only for perspective and orthographic draws. Rectangles and raw RDP triangles consume zero indices. The diagnostic uses the same traversal. The rectangle retains its authored initial opacity and subsequent fades can still interpolate. This correction also fixes the [Brig exit door](brig-exit-door-flicker.md). It applies independently of **Fix native N64 bugs**. [Renderer implementation](../../../src/renderer/rt64_f3ddkr.cpp).

## Verification

- A slower replay initially isolated per-draw colour blending. Disabling vertex-colour blending alone preserved a white transition. In that replay the game deliberately draws a fully white teleport frame before leaving the room. The owner's quick confirmation occurs earlier, while the camera is approaching Juno. Some input timings skipped the reported artifact entirely.
- The matching quick replay showed Juno in the room and the small teleporter effect starting behind him. At retrace 2347 the original preview matched the rectangle to triangle 2139 from retrace 2344. Brightness near the centre of the image rose from 53 to 223, then fell to 66 across the six presentations. The corrected diagnostic replay stayed between 65.9 and 66.4 across all six. The old and repaired packaged builds reproduced that difference, and the complete 640 × 480 game endpoint matched byte for byte. The white teleporter effect and the subsequent fade into gameplay were visible.
- At the Original framerate setting, all 12 sampled presentation brightness readings in the selection window matched between the two packaged builds. A launcher smoke test initially stayed at the title screen after its short scripted input ended. With the regular launcher replay, Play loaded the first save into room 241 and reported movement at 18 different positions.
- Four renderer suites passed, including the new mixed-projection regression. Its fixture has a rectangle and a raw triangle between indexed meshes, a nonzero starting offset and an incomplete final face. [Regression test](../../../tests/renderer/rt64_f3ddkr_texture_tests.cpp).
- The verified local USA runtime SHA-256 is `7d08087c18968e66bd4ba23886aece275d0bbb455e5038619dad16f40c78f2db`. Private evidence is filed under `juno-brig-visuals-20261128`, including `verified-rendered-frames.json`. Owner acceptance and public release are pending. The October report concerned returning to selection after the rescue and has its own accepted framebuffer fix. [October evidence](character-selection-depth-flash.md#owner-acceptance-of-preview13).
