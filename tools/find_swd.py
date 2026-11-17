#!/usr/bin/env python3
"""Hunt for decompressswd in the Cliffhanger ROM.

The game's data decompressor is called from 11 sites in the
released source but defined in none of them, so we identify it
in the ROM by emulation: every plausible entry point (any
bsr/jsr target called at least twice) is run under a 68000
emulator (Unicorn) with a0 = a packed block from the ROM and
a1 = a RAM buffer. The real decompressswd is the one whose
output equals the block's known unpacked form.

Usage: find_swd.py <cliffhanger-rom> <unpacked-data-dir>
Requires: pip install unicorn
Status: SOLVED by another route - this brute-force never hit
because the routine was not among the bsr/jsr targets counted
here. The SNASM symbol file gave the address directly once
its record layout was read correctly ([value32 LE][02][len]
[name], the value belonging to the FOLLOWING record):
decompressswd = ROM $20D2. The port lives in game/swd.cpp and
is verified byte-exact by romtest. This script is kept as a
record of the hunt.
"""
import collections
import os
import sys

from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
import unicorn.m68k_const as R


def call_targets(rom):
    targets = collections.Counter()
    for i in range(0, len(rom) - 6, 2):
        op = int.from_bytes(rom[i:i + 2], "big")
        if op in (0x4EF9, 0x4EB9):  # jmp/jsr absolute long
            a = int.from_bytes(rom[i + 2:i + 6], "big")
            if a < 0x100000:
                targets[a] += 1
        elif op == 0x6100:  # bsr.w
            rel = int.from_bytes(rom[i + 2:i + 4], "big", signed=True)
            t = i + 2 + rel
            if 0 <= t < 0x100000:
                targets[t] += 1
    return targets


def trial(rom, addr, src, want):
    SRC, DST, STK, RET = 0x300000, 0xFF0000, 0xFFE000, 0x3FFFF0
    uc = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    uc.mem_map(0, 0x400000)
    uc.mem_write(0, rom + b"\0" * (0x400000 - len(rom)))
    uc.mem_map(0xC00000, 0x10000)  # VDP / IO shadow
    uc.mem_map(0xFF0000, 0x10000)  # work RAM
    uc.mem_write(SRC, src)
    uc.reg_write(R.UC_M68K_REG_A0, SRC)
    uc.reg_write(R.UC_M68K_REG_A1, DST)
    uc.reg_write(R.UC_M68K_REG_A7, STK)
    uc.reg_write(R.UC_M68K_REG_SR, 0x2700)
    uc.mem_write(STK, RET.to_bytes(4, "big"))
    try:
        uc.emu_start(addr, RET, count=600000)
    except Exception:
        return False
    return bytes(uc.mem_read(DST, len(want))) == want


def main():
    rom = open(sys.argv[1], "rb").read()
    datadir = sys.argv[2]
    vectors = [("LVL1BV1.CPK", "LVL1BV1.CHR"), ("LVL1B.MPK", "LVL1B.MAP")]
    pairs = [(open(os.path.join(datadir, a), "rb").read(),
              open(os.path.join(datadir, b), "rb").read())
             for a, b in vectors]
    candidates = [a for a, c in call_targets(rom).items() if c >= 2]
    print(f"{len(candidates)} candidate entry points")
    for addr in candidates:
        if any(trial(rom, addr, src, want) for src, want in pairs):
            print(f"decompressswd found at {addr:#08x}")
            return
    print("no hit - see docstring for next steps")


if __name__ == "__main__":
    main()
