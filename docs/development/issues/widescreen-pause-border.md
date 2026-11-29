# Widescreen pause frame exposes the background

Reported November 28, 2026, during v1.5.1 preparation. In the game's widescreen mode, press Start during gameplay and choose Map. On the Tawfret page, green grid lines extend past the outer metal frame. The owner also sees exposed background on the other pause pages. This is a cosmetic issue. The supplied PAL image is retained privately under SHA-256 `1519aea321c7c73a786a85e046642b76e8d3bb9e832f4fb15a48eeba2affb092`. The owner identifies this as original-game behavior. The screenshot does not establish a physical console test.

The original program uses a shared menu-frame draw routine. Verification should cover the main pause page and Map in widescreen, the original appearance with **Fix native N64 bugs** Off, and 4:3.
