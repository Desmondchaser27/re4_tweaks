---
name: re4-fps-fix
description: Investigate, write, build and test a re4_tweaks framerate fix (something too fast or slow at 60/120 FPS). Start here for a new bug, or to compile, deploy or read logs. Flicker/sound/enemy-state, enemy movement and room puzzles have their own skills.
---
Repo `~/Documents/GitHub/re4_tweaks`. Game `/mnt/Gaming/Games/steamapps/common/Resident Evil 4/Bin32`.
One game update per frame; `GlobalPtr()->deltaTime_70` = 30/fps. Constant steps, tick counters and per-tick factors run too fast.

## Find
1. Grep `dllmain/SDK/` and `linux-env/re4_scan/FUNCTIONS.md` first.
2. Same action at 120, F8, repeat at 30, one session. Tick-bound = same tick count and step at both; correct = same real time.
3. Find the writer and fix the source step; editing the stored value afterwards fails if the step feeds anything else.

Debug code only on local `120hz-support` (`DisplayTweaks.cpp`); tools and trigger files in `linux-env/re4_scan/STRATEGIES.md`: census, memory diff, page-guard write watch, F10 marker, stage sampler + `calltree.py`, offline `scan.py`/`bio4.asm`.
Pitfalls: debug registers unreliable under Proton; don't page-guard the global struct, walk all memory or hook thousands of functions; key traces by pointer; validate pointers across room changes. For "looks faster", compare ffmpeg frames of recordings.

## Write
`dllmain/FrameRateFixes.cpp` (camera/framelimiter: `DisplayTweaks.cpp`). Copy a similar fix.

| behaviour | fix | example |
|---|---|---|
| constant step | scale by dt (repoint operand at a per-tick float) | `ThrownSpinFix`, `CorpseSinkFix` |
| tick counter | scale start by 1/dt, or advance once per 1/dt ticks | `DoorSpeedFix`, `PlayerGapJumpFix` |
| decay / ease | `1-(1-k)^dt` or `k^dt` | `DoorSpeedFix`, `ClothPhysicsFix` |
| must act at 30 Hz | run/decide once per 30 FPS step, hold between | `EmSlopeMoveFix` |

- `hook::pattern` + `injector`, bio4.exe 1.0.6/1.1.0; 30 unchanged, 60 still right.
- Check match count (code may exist twice or 21 times) and branch encoding (`0F 87` vs `77`); log `Name -> ...`.
- Use an existing option (`bFixEnemyPhysicsAtHigherFPS`, `bFixEnemyBehaviorAtHigherFPS`, `bFixMovingGeometrySpeed`, `bFixSoundRepeat`), not a new one.
- Minimal diff.

## Build and test
```bash
cd ~/Documents/GitHub/re4_tweaks && linux-env/re4_build/build.sh > /tmp/re4-build.log 2>&1; grep -i error /tmp/re4-build.log
```
```bash
RE4_GAME_DIR="/mnt/Gaming/Games/steamapps/common/Resident Evil 4/Bin32" ~/Documents/GitHub/re4_tweaks/linux-env/re4_build/build.sh --deploy
```
- Deploy needs the game closed. `RE4_SRC=/path` builds another worktree. Never pipe the build to `head`/`tail`.
- Hang: rerun `ninja` in `linux-env/re4_build` (`WINEPREFIX=../msvc-prefix`), or run the `ninja -t commands <target>` lines by hand.
- `Bin32/dinput8.log` is new each launch; `VerboseLog = true` in `dinput8.ini` for traces; F8 cycles 30/60/120.
- A clean build is not an in-game test; say which was done. Then record findings (skill `re4-ship`).
