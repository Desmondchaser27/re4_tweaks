# Strategies for finding tick-bound behavior in bio4.exe

Living document. Add a strategy when we learn one, and record what it can and cannot find. Names of functions and objects go in `FUNCTIONS.md`; the map of
movement/slide/rotation functions is in `TRANSFORMS.md`. Debug tools live only on the local branch `120hz-support` (`dllmain/DisplayTweaks.cpp`).

## Ground rules
- The game has a fixed tick (30 per second at 30 FPS). At higher FPS `GlobalPtr()->deltaTime_70` = 30/fps (0.5 at 60, 0.25 at 120) and the game still runs one
  update per tick. Anything that adds a constant per tick, counts ticks, or multiplies by a per-tick factor runs too fast.
- A tick-bound behavior shows the SAME number of ticks and the SAME per-tick step at 30 and 120 FPS, but takes 4x less real time at 120.
  A behavior that is correct shows the same real time (ticks scale with fps) and a per-tick step scaled by dt.
- Always check the log line "FixName -> ..." after deploying a hook. Patterns may match 0 or 2 times (the puzzle code exists twice in the exe: 0x8CDF70 and 0x99AC50).
- Do not patch everything at once (all 20,879 functions crashed the Load menu; 300 or fewer is fine).
- Do not build or deploy while the game runs.

## Tools (all behind VerboseLog plus a trigger file next to the exe)
| tool | trigger file | output | good for |
|---|---|---|---|
| census (call counters on listed functions) | census_targets.txt | census.csv | how often a known candidate function runs in a window; compare 30 vs 120 |
| sampling profiler | sample_on.txt | sample.csv | which functions run in a window (2 s windows, coarse); `funcmap.py addr...` maps samples to functions |
| memory diff | memdiff_on.txt | memdiff.csv + [MemW] lines | which 256-byte blocks of 0x6200000-0x6500000 change, for how many ticks per second; [MemW] logs old>new values of watched blocks |
| page-guard write watch | (armed by memdiff, edit pages in `GuardHandler`/`Hw2Arm`) | [Guard] lines | WHICH CODE writes a known address, with call chain. Slows the game. Debug registers do not work under Proton |
| coord trace | (inside memdiff) | [Coord] lines | per second, every vtable object whose pos(+0x94) or angle(+0xA0) changed, with tick counts |
| motion trace | VerboseLog | [ObjTrace] lines | motion frame advance of cModel objects through 0x662920 |
| global flag diff | (inside memdiff) | [Glob] lines | every dword of the global struct (0x8690 bytes: scene flags, counters) that changes, with the frame; skips dwords changing >8 times a second. Anchors an action to a flag |
| new-object log | (inside memdiff) | [New] lines | every vtable object that appears in the pool after warm-up, with frame, vtable and position: creation trace without hooks |
| marker | F10 while memdiff runs; [SHOT] is automatic | [MARK] / [SHOT] line | [SHOT] logs when global +0x846C (crosshair spread) leaves 0 = Leon fired; F10 for other actions |
| static scan | none | `scan.py`, `bio4.asm`, `census_targets_*.txt` | finds code patterns offline (constants added to pos/angle fields, 30-tick assumptions) |

## Principle: many behaviors are scripted per scene and per interaction
RE4 is level-based. The Chief's House puzzle has its own state machine (state block 0xC798CC) with its own functions, and the exe even holds two copies of it
(0x8CDF70 and 0x99AC50). The static candidates cluster in 0x7A0000-0x9D0000 (room/event scripts: constants such as 2640, 3000, 30000 are scene distances).
So there may be no shared "slide" or "rotate" routine to fix once: each scene or interaction can have its own, sharing only a PATTERN (class A-G in
TRANSFORMS.md). Consequences:
- Expect one fix per scene/interaction; keep a per-scene catalog (room id from the [Room] log line -> functions found, fixed or not) in TRANSFORMS.md.
- A pattern fix (like the static scan) finds candidates, but each needs its scene to confirm and test.
- Neighboring functions in the address space usually belong to the same scene (0x8CD7F0, 0x8CDF70, 0x8CE510, 0x8CE700 are all the insignia puzzle: they use 0xC798CC/0xC798D4).
  Use that to look for the rest of a scene's code, and to skip candidates that belong to a scene already done.

## Strategies that worked
1. **Same action, both rates, one session.** Do the action at 120, press F8, repeat at 30. Compare tick counts per object/block. (Used for the puzzle.)
2. **Memory diff to find the blocks, then [MemW] values to see the shape.** A constant per-tick delta = fixed step; a geometric series (value *= k each tick) = per-tick decay.
3. **Page-guard write watch on ONE known address** to get the writer function and call chain. This is what found 0x8CDF70 (door) and 0x8CE700 (orb). Needs an address first.
4. **Read the writer, find the constant, patch it.** Slide: scale the constant (double at 0xB2D288) and advance the tick counter once per 1/dt ticks. Orb: rewrite the 8-bit step immediate to 4*dt. Both gated by `FixMovingGeometrySpeed`.
5. **Vtable/ctor method:** a constructor writes its vtable pointer; vtable slot 0 is a thunk to the destructor. Gives class names and sizes.
6. **Teleport to the exact scene** and stand still 5 s before and after the action so quiet windows exist on both sides.

## Strategies that did not work (and why)
- Census of "fixed step" candidates for the well lid: the lid is not a fixed-step mover.
- Memory diff matching "same total ticks" blocks alone: a scene has ~1000 blocks changing per tick; unrelated blocks match by chance.
- Object trace via motion update 0x662920: every traced object advanced correctly; the lid uses another path.
- Sampling profiler without a marker for the action: 2 s windows, no way to know which window is the shot.
- Debug-register watchpoints under Proton: never fired.
- Patching every function in a census: crashes.

## Strategies to build next
- (built 14:15) Event marker (F10 + [Glob] flag diff) and creation trace ([New] lines); results not analyzed yet.
- **No-action control run:** same scene without the action; whatever differs belongs to the action.
- **Creation trace:** hook the object creation/alloc path, log what is created or enabled at the action.
- **Anchor on a known object:** find the routine that handles the hit/trigger (board break) and follow what it starts.
- **Finer sampler windows** (200-500 ms) with the marker.
- **Pointer-chase:** from a known object (e.g. the 0xC798CC puzzle state block) list who else references it (`bio4.asm` grep of the address).

## Lessons from the well (2026-12-27)
- Check the observation before building tools: a human estimate of how long something takes ('too fast') cannot separate 1 s from 1.5 s. Measure with logs first (animation clock, creation timeline) and treat 'looks different' separately from 'runs faster'.
- A per-tick pose can live in model parts or the animation system, not in cCoord pos/ang: those traces found nothing for an animated prop. Prefer an anchor on the animation clock (motframe of the object, started at the shot) over scanning positions.
- Triggering the log from the game's own state (crosshair spread field leaves 0 when Leon fires) removes the need for a hotkey.
- Do not page-guard hot pages (the global struct): it crashed the game at boot.

## New strategies from the well lid hunt (2026-12-27)
- Screen recordings: have the user record both rates, extract frames with ffmpeg (-fps_mode passthrough) and compare frame by frame; a 3-4x ratio in frames pointed straight at a per-tick quantity.
- Per-tick object matrix trace after an auto-detected trigger: log every pool object whose world/local matrix changes for ~30 ticks and compare the ticks at both rates; items that stop at the same tick at both rates are tick-bound.
- Field dump per tick of a suspect object, listing only changed dwords: shows which fields are derived (matrices) and which are the source (ang).
- Bracketing a writer without page guards: poll the field in a hot, safe hook (cdecl-correct) and log the previous and current calls; then recursive stage sampler (stub per call site: pushfd/pushad/push site/call sampler/popad/popfd/jmp target) over exact call sites from bio4.asm, narrowing main loop -> stage -> function -> thread hand-off.
- A result inside thread-handoff code means the writer runs on another thread (coroutine task): switch to logging task entry points (0x6B4600).
- Per-room callback table (0x6B0540 / 0xC107F0) and the task list are where scripted per-scene behavior lives.

## Strategy: aggregate scripted wait calls (2026-12-27)
Hook wait (0x6C4780) and count calls per return address per second. One run at 120 FPS lists the tick-bound script loops (~120 calls/s) with the function that owns them, no object/matrix tracing needed. Then read that function: look for 'step; wait(1)' and patch the wait call sites. The object->matrix->function route (pool matrix trace, stage sampler, task logger) found the cause but took many runs.

## Strategy: calltree.py + stage sampler (2026-12-27, jacket/hair hunt)
- `calltree.py <addr> [depth] [--list]` resolves jmp thunks and lists a function's direct calls and its callees' (depth levels); with --list it prints a C array of every call site, which the stage sampler (DisplayTweaks.cpp, local) patches to sample a watched value between calls. Nested sites narrow the writer to one call per run.
- Chain used: pose differs between 30 and 120 FPS (dump poses at equal animation frames) -> watch one differing part's world matrix -> sample main loop sites (0x63E4B0) -> player vtable slot 4 (0x40E20A -> 0x763DE0, cPlayer::move) -> its callees.
- Part diff method: dump every part's world pose when the idle motion frame is a multiple of 5 at both rates; parts that differ are driven by something other than the animation.
- Pitfall: the whole-memory scans (cloth block, player-pointer) crashed the game twice; avoid walking all memory while the game runs.
