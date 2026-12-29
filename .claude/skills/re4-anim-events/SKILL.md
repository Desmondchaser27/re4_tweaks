---
name: re4-anim-events
description: Animation event bits, enemy state and repeated sounds above 30 FPS in RE4. Use for flicker, feet snapping, enemies stuck climbing or jumping, wrong kick prompt, gap jumps, doubled or missing sounds.
---
Code: `~/Documents/GitHub/re4_tweaks/dllmain/FrameRateFixes.cpp`.
At 60/120 one animation key lasts several ticks. The event word (em+0x28A/0x28B, `Motion_1D8.Seq_old_B0`) mixes one-shots and state flags.
`AnimEventRepeatFix` (sequencer copy 0x65FC30) handles repeats. Suspect first: did it clear a bit the game reads as state?

- em+0x28B is state (~570 reads): keep it on repeats. Clearing it caused kick-landing flicker (bit 0x8000) and Ganado climb/jump/gap failures.
- Keeping it doubled bit-driven sounds: `EventSoundRepeatFix` makes `test [reg+28Bh],bit` checks that queue sounds read clear on repeat ticks.
- `StunKickEventFix` reads raw +0x287 (forward vs roundhouse kick; em+0x4B0 bit 0x40000000).
- Climbing also needs `GanadoClimbCollisionFix` (collision cancels small steps while +0x4B0 & 0x20000).
- Sounds behind a motion frame check ("+0x290 within N+-0.3", two constants 0.6 apart): `AnimFrameSoundFix` guards them all at startup (350 calls on 1.0.6; check that log line). A compare can have a `jne` between `fnstsw` and `test`.
- Sounds without that check: `SiteGuard_Install` / `HitSoundOnce_Install` drop the same cue within the fps/30 window at a call site (SiteGuard: per emitter). Guarding shared voice helpers silenced enemies.
- `hook::pattern` has no nibble wildcards (`5?` matched nothing): check the "N call site(s) guarded" log line.
- Don't wrap the sound queue 0x40ADD0 with a fixed arg count (callers pass 6 to ~16).
- Ganados have many ids: `IsGanado()`, never `id == 0x13`.

Find a repeating sound: a live hook on the queue (local, untracked `linux-env/re4_scan/selog.py <pid> <log>`, no restart; dropped requests do not show), or VerboseLog `[SeAlloc]`/`[SeTrace]` call chains. While +0x4B0 & 0x11000 the collision call is skipped, so traces hooked there miss ticks.
Open: footsteps (bank 5 cues 0x10/0x11, caller 0x435F4D) sometimes double.
Build/test: skill `re4-fps-fix`.
