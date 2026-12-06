# Ideas

## Sarah 2D Engine as the public renderer (Tyler, 2026-12-04)

Sarah 2D was derived from this project: OpenStallone needed
a Genesis VDP renderer. The idea: give this away and pull
it back in as a dependency.

- **Sarah 2D Engine** becomes the public home and source
  of the renderer.
- OpenStallone builds against Sarah 2D openly, so a
  public OpenStallone is buildable from source.
- Daybreak pulls Sarah 2D in as a dependency (the same
  pattern as Fremont pulling Daybreak), keeping one
  canonical copy. Daybreak's 3D side (SDL_GPU renderer,
  First_Light, canvas/texture/audio) never leaves the
  house: OpenStallone's repo contains no Daybreak code
  and only ever needed the renderer directory.

Pre-work before any public flip: remove
`CliffhangerSegaGenesis.zip` from the repo root, pick a
licence (or none), and state the bring-your-own-ROM
requirement up front.
