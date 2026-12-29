# Per-frame functions in bio4.exe that have no deltaTime handling (found by the census, NOT fixed)

Source: census runs at 30 FPS (226 s) and 120 FPS (210 s), same route. Files in census/ (census30b.csv, census120b.csv,
cmp_b.txt; the first short run is census30.csv / census120.csv). Regenerate the comparison with
`python3 census_compare.py census/census30b.csv census/census120b.csv`.

"Per frame" only means the function runs every tick. It is not proof of a bug (functions that already scale, like 0x430890,
show the same pattern). Look at a candidate when a player-visible 120 FPS problem points at it.

## Real tick counters / steps (read in the disassembly)
| function | what it does | worry |
|---|---|---|
| 0x5a8c80 | generic timer list: `--entry+0x14`, calls entry callback at 0 (flag test `entry+4 & 0x201 == 1`) | shared helper, who owns the entries unknown |
| 0x59c190 | fade/blend: `--this+0x1f0` over total `this+0x1ec` gives progress 0..1 (`this+0x1e8`) | duration runs 4x short at 120 |
| 0x763de0 | player routine reset: `--player->0x7d8->+0x42` (byte, set to 2 at 0x7537aa) | 2 tick delay, unknown purpose |
| 0x924d90 | `--player->0x7d8->+0x23` (byte, set to 1 at 0x71595a) | 1 tick delay, unknown purpose |
| 0x764620 | player routine: `--player+0x428`, `player+0x448 += 500/1000/1500` per tick, sounds 0x61/0x2a (a timed climb or action?). The same counter +0x428 is the door-push kick window already scaled in DoorSpeedFix | not identified |
| 0x7626e0 | player routine, yaw `+0xa4` stepped by a variable | not read in full |
| 0x9618b0, 0x67e460 | counters at +0x1d?, +0x8 | not read |
| 0x76f210, 0x770930, 0x5978b0, 0x6ab5b0, 0x772980, 0x78c7b0 | small counters (+0x0/+0x1, +0x96/+0x268, +0x4, +0x218, +0x261) | not read, rarely called |

## Already handled or false alarms
- 0x438180, 0x43a000, 0x430890, 0x64afb0: slope tilt and floor clamp (fixed).
- 0xa7cce0 (sin/cos in the C runtime), 0xa6b990 (called ~800 times per frame, helper or loop), 0x661af0 and 0x9e57a0 (sign flips), 0x66ed20 (table init): not game timers.

## Resolved: the ladder crash
The 30 FPS census run that crashed when climbing a ladder into a new area was not the census. It was the `[EmDie]` debug trace
dereferencing a dead enemy's floor normal pointer (em+0x128) after the room change; guarding the read with `IsBadReadPtr`
fixed it. The census is safe to use.
