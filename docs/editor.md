# OpenStallone level editor

`OpenStalloneEditor` edits a level's art by select-and-paint,
the way the levels are built: a level is a grid of 16x16
blocks, each block is four 8x8 tiles, and each tile is the
Genesis native format (8x8 pixels at 4bpp, 32 bytes, pixels
indexing one of four 16-colour palette banks).

Run it beside your ROM:

    OpenStalloneEditor "Cliffhanger (USA).md" [--level=N]

- The palette lists every block of the active plane (plane A
  foreground / plane B background; keys 1/2 or Tab). Click a
  block to select it, then click or drag on the map to paint
  it. Right-click the map to pick the block under the cursor.
- Tile mode (T) lists every 8x8 tile instead. Click a tile,
  then click a quadrant of the selected-block preview to
  redefine that quadrant; B cycles its palette bank, H/V
  toggle its flips. Redefining a block changes it everywhere
  the level uses it.
- Arrows and the wheel scroll the map and palette; G toggles
  the grid, +/- zoom, [ ] switch level.
- Enemy mode (E) shows the level's spawn markers on the
  map and lists its enemy types. Click a type, then click
  the map to place an enemy there (a clone of an existing
  spawn of that type, inserted in trigger order). Click a
  marker to select it, drag to move it, Del or right-click
  to delete it, Q/W adjust its health.
- Ctrl+S saves `levelNN.oslevel` in the working directory.
  The game loads that pack as an override for the level
  (art and spawn tables), so run the game from the same
  folder to play your edit. Ctrl+R resets the level from
  the ROM. Delete the pack to go back to the stock level.

`OpenStalloneEditor --selftest <rom>` loads level 0, paints,
saves, reloads, and verifies the pack round-trips.
