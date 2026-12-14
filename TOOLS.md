# OpenStallone — tools noted

Convention (2026-12-13, see vita-porting-guide `docs/decompilation.md`):
every decompilation/reimplementation project notes its tools — what was
used, for what, and whether it is reference-only or part of the shipped
work. Update this file in the same change that adds a tool. Name the tool
next to any count or claim it produced. Planned tools are listed as planned.

## Ours (written for this project, in `tools/`)
- Data generation: `gen_clifhang_data.py`, `gen_anim_data.py`, `gen_ai_data.py`,
  `gen_frmdat.py`, `find_swd.py`.
- Test/check harnesses: `audiotest/`, `enemytest/`, `romtest/`, `spawncheck/`;
  `editor/` — level editor.
- Evidence: `docs/openstallone_functions.csv`, `docs/openstallone_symbols.csv`
  — name the producing tool next to updated counts.

## Reference / research (studied, not copied, not shipped)
- _None recorded yet._ Add the decompiler/disassembler, format references,
  and any third-party scripts studied for this project here, marked
  reference-only. Do not leave this blank once known — it is part of the
  evidence trail.

## Build / analysis
- CMake; Windows x64 via Ninja + llvm-mingw clang
  (`x86_64-w64-mingw32-clang`); PS Vita VPK via SDL3 (Sony GXM renderer,
  SDL3 audio). Clean-room YM2612/SN76489 cores in-tree.
