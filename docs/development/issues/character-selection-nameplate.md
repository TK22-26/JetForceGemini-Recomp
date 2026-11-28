# Character-selection nameplate steps at high refresh

Open. The owner reported visible stepping of the red Juno nameplate on the character-selection screen during high-refresh testing on Windows. The supplied crop identifies the blue-framed plaque with the white emblem and Juno lettering. The build and framerate of that screenshot are unconfirmed. This affects visual continuity when choosing a character.

To reproduce, open an existing save, enter character selection and watch the plaque as the camera or character moves. Compare consecutive presented images within a single original update. Track the plaque corners, the emblem within the frame and an adjacent part of the scene separately. This distinguishes a stepped transform from an animated texture or a whole-scene hold.

The report identifies the element. Draw ownership, the first affected build, the scope across characters and a verified remedy remain open. Original poses and menu selection timing are compatibility checks for any change.

Reproduced in the ordinary USA 120 FPS profile. On two successive source images at VI 1850 and 1853 the plaque emblem had identical thresholded pixels in all six intermediate presentations of each image. Its face mask and centroid changed together at the source boundary. This localizes the visible step. The adjacent room and the plaque are independently visible in the retained images.

A draw capture identified 80 triangles in the final orthographic pass on the room's color image after a separate depth clear. The plaque uses two native matrices for its face and frame. All sampled plaque transforms were held at their current endpoint in the two-frame comparison. Geometry ownership across the two matrices is under test.

The native triangle-ownership candidate produces six distinct plaque images in each of two consecutive source intervals. Both final images are byte-identical to the previous renderer. The faster edge-on turn also changes between successive display frames. Live menu acceptance is pending. Private evidence is in the plate-owned and plate-fast comparisons in the Bog display investigation.

The ordinary local Play build reproduced six distinct plaque images in the interval beginning at video field 1850. Intermediate differences from the previous renderer stayed within the blue-framed plaque, and the last full image matched byte for byte. The earlier two-interval comparison includes the faster turn. Other characters and owner acceptance remain open.

The final foreground implementation also passed a separate replay starting at field 1853. All six images were distinct, and the last image matched the old source pose byte for byte. Both measured intervals now have a direct endpoint check after the ownership restriction.

The render-queue correction reproduced all six checked Juno plaque images in ordinary character selection.

On the field-driven build all twelve Juno plaque images across the two successive native intervals matched the previously verified Play images pixel for pixel.

The controller-test build reproduced all 10 captured Juno plaque poses against the retained images, including both endpoints of the opening interval.
