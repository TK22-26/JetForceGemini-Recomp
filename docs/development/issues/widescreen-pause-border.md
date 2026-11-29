# Widescreen pause frame exposes the background

Reported November 28, 2026, during v1.5.1 preparation. In the game's widescreen mode, press Start during gameplay and choose Map. On the Tawfret page, green grid lines extend past the outer metal frame. The owner also sees exposed background on the other pause pages. This is a cosmetic issue. The supplied PAL image is retained privately under SHA-256 `1519aea321c7c73a786a85e046642b76e8d3bb9e832f4fb15a48eeba2affb092`. The owner identifies this as original-game behavior. The screenshot does not establish a physical console test.

Private PAL replays showed the gap at Goldwood on Map and on the main Start page. The Map replay used Start, right, A with the game's widescreen option enabled. At a horizontal grid line, the green background was visible outside the left rail.

The game submits the metal border as a front-end model. Increasing the separate animated frame width from 320 to 352 changed its generated vertices and left the metal rail in place. Increasing only the Map border scale from 0.38 to 0.397 covered the exposed grid while the Juno badge and planet kept their positions. That diagnostic scale also moved the top and bottom rails.

The candidate widens the horizontal projection only for the original border and sliding-panel draws while **Fix native N64 bugs** is On and the game is paused in widescreen. Each draw restores the original projection before the next menu object. All three regional programs use these slots for the main menu, Map, health, inventory, tribals, options, weapons and ship. Weapons and ship assemble their borders from four panels. PAL image comparisons are in progress.
