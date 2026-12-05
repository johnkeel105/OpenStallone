# Changelog highlights

Per-fix history lives in `BUGS.md` (O-* original bugs,
P-* port bugs, D-* deliberate divergences). This page keeps
the short v1.0x highlights that used to sit in the README
under "Recent fixes", plus later notes that belong with
them.

## v1.0x

- **P-49:** music no longer slows or wedges on gunshots — a
  Z80 flag bug in the GEMS sample refill, fixed and probed.
- **P-50:** knife-guy/KungFu float after knockouts, cutscene
  picture-store aliasing, Level Select hardening, title
  black bar, Escape/menu behaviour.
- **P-52/P-53:** the avalanche kill is lethal at every
  difficulty again, and its pace scales down on Easy/Story.
- **P-54/P-55:** native shadow flicker restored with an
  Enhanced Shadows option, Spacebar jump, Uzi bursts set to
  the real 32-round magazine (8 bursts; the shipped game
  used 12), boss bars start full, fullscreen setting
  persists.
- **P-56/P-57:** enemy health-bar outline matched to Gabe's
  and the boss bar's, two-shade grey lines removed, and
  Gabe's panel portrait used as the app icon.

## Later notes

- **P-58:** widescreen tile junk, climb-edge over-read, and
  the level-1 avalanche snow seam (400px view into nametables
  painted for a 256px window). A known leftover: flipped
  edge art on the chopper climb (levnum 13).
