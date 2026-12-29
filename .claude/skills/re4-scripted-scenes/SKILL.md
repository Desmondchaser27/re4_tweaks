---
name: re4-scripted-scenes
description: Room puzzles, wells, doors and other scripted scene animations too fast above 30 FPS in RE4.
---
Expect one fix per scene; check the catalog in `~/Documents/GitHub/re4_tweaks/linux-env/re4_scan/TRANSFORMS.md`. Room id is in the `[Room]` log line.

1. Count wait calls by return address (hook wait 0x6C4780, `WaitAggregate`, local debug build). ~120 calls/s at 120 FPS = tick-bound loop.
2. In that function look for `step; wait(1)`: wait(1) resumes next tick at any FPS, longer waits count with dt.
3. Fix like `WellLidFix`: redirect those waits to 1/dt ticks and lerp the moving value.

Hiding place lids (`HideLidFix`): the HIDE area (type 0x12) starts the lid task; object is in esi.
Other shape: constant + counter (`PuzzleDoorFix`: slide 0x8CDF70, orb 0x8CE700; copies 0x99AC50 / 0x99B1F0, so patterns match twice). Doors: `DoorSpeedFix`.
Neighbouring addresses usually belong to the same scene. Scripted tasks are coroutines on their own thread (around 0x8Cxxxx; scheduler 0x628250 / 0x6C5350).
Build/test: skill `re4-fps-fix`.
