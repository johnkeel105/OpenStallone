# Ideas

## Sarah 2D Engine as the public Blast16 (Tyler, 2026-12-04)

Blast16 was derived from this project: OpenStallone needed
a Genesis VDP renderer, and Daybreak adopted it afterwards
as `daybreak_blast16`. The idea: give this away and pull
it back in as Blast16.

- **Sarah 2D Engine** becomes the public home and source
  of the renderer — the renamed, forked Blast16 for the
  public world. Blast16 stays Daybreak's internal name
  for the same code.
- OpenStallone builds against Sarah 2D openly, so a
  public OpenStallone is buildable from source.
- Daybreak pulls Sarah 2D in as a dependency (the same
  pattern as Fremont pulling Daybreak), keeping one
  canonical copy. Daybreak's 3D side (SDL_GPU renderer,
  First_Light, canvas/texture/audio) never leaves the
  house: OpenStallone's repo contains no Daybreak code
  and only ever needed the blast16 directory.

Pre-work before any public flip: remove
`CliffhangerSegaGenesis.zip` from the repo root, pick a
licence (or none), and state the bring-your-own-ROM
requirement up front.
