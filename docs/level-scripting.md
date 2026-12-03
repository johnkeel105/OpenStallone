# Level scripting (trigger system)

How enemies, bosses and arena locks appear, from the port's
TrigObs/TrigIt (TRIGGER.S) and the ROM tables.

## The trigger list

Each level has an ordered spawn list (trigger_tab) with a
parallel data list (trigger_tab_dat). A def is
{pal, typ, x, y, nrg, varia}; typ is the actor type
(3 = scroll lock, 29 Qualen, 41 Chopper, 48 Strngboss,
49 Kfuboss, 50 Boxboss, 51 Levchange). The list ends with
pal/typ = -1/0xFF.

## The walk

Every frame TrigObs tries up to ot_cnt entries (2 in play,
0xFF once at level setup). An entry spawns when its x/y
enter the trigger window around the camera:
x in [mapX-0x50, mapX+0x130], y in [mapY-0x40, mapY+0x120]
(level 11's x window is 0x30 wider each side). Spawning
places the object at def.x+0x80, def.y+0x80.

Gates that skip an entry for now: its obs_on_off flag is
set (already spawned and not yet despawned/reset), its
unique id (dat.st2 low nibble) matches a live object, or
no object slot is free. Out-of-window entries are skipped
and retried: the walk rescans cyclically from the last
scroll-lock checkpoint, so list order matters mainly
relative to locks, not as a strict x sort.

## Scroll locks (arenas)

Reaching a lock entry stops the walk until the lock
itself spawns; entries after it cannot spawn before it.
While a lock is active the camera is held and TrigObs
does nothing. The lock releases when no live enemy
(except riflemen/ignored types) is on screen, after a
4-frame countdown. dat.tmp2 on any spawn can also set a
one-direction camera lock (1 left, 2 right, 3 up, 4 down).

## Bosses and level end

Bosses are ordinary trigger entries of boss types; their
init routines start the boss song. Boss death advances
the level (new_level = levnum+1). Levchange entries
(level 13) end the level on contact logic. Levels with
no boss end through their Levchange/exit path.

## Authoring rules (OSE)

- Keep spawns in progression order; a spawn listed after
  a lock belongs to the next arena segment.
- A spawn outside every camera window never triggers
  (OSE marks it "!"). The ROM itself has one: level 12
  entry 0 (Strongman at y=1152).
- Cloned spawns must not share the unique-id nibble, or
  the clone waits for the original to die; OSE clears it.
- varia bit 6 = OtherSide, bit 7 = spawn at the screen's
  left anchor; varia low bits feed the stat byte.
