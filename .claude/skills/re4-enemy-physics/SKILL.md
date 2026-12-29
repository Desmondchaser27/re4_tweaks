---
name: re4-enemy-physics
description: Enemy movement above 30 FPS in RE4 - sliding, slopes, floor clamp, leg jitter, corpse sinking, turn speed, thrown weapon spin.
---
Code: `~/Documents/GitHub/re4_tweaks/dllmain/FrameRateFixes.cpp`.
cEm: `pos_94`, `ang_A0`, `r_no_0_FC..r_no_3_FF`, `childParts_F4`/`nextParts_F4` (parts 19-23 legs, `world_70`), body matrix +0xC.
States r0.r1: 1.30 lying, 1.31 getting up, 2.4 knock-back, 2.9 hit recovery, 3.x dying/dead.

| routine | notes | fix |
|---|---|---|
| 0x430890 slope (call 0x45B243) | tilt +0x468, slide timer +0x798; matrix is rebuilt each tick so it must run every tick | `EmSlopeMoveFix` |
| 0x65BC60 skeleton rebuild (0x45B24A) | rebuilds all part positions | |
| 0x64AFB0 part floor clamp | skipped when em+0x3CC bit 3 set | fixed by keeping event bit 0x8000 (skill `re4-anim-events`) |
| 0x58DBC0 collision (call 0x45B2FF) | gating it caused pass-through | don't gate |
| corpse sink/fade `fsubl` sites | fixed amount per tick | `CorpseSinkFix` |
| 0x6CF8C0 step toward (715 callers), 0x6CF990 approach (173) | skip maxStep >= 3; door code is skipped to avoid double scaling | `TurnStepFix`, `AngleApproachFix` |
| thrown objects (em id 0x52) | 2*pi/10 per tick on `mat_C` | `ThrownSpinFix` |

Knockback distance is animation root motion and already matches 30 FPS.
More: grep the address in `~/Documents/GitHub/re4_tweaks/linux-env/re4_scan/FUNCTIONS.md`. Build/test: skill `re4-fps-fix`.
