# Estimated names for bio4.exe functions, data and objects

Names are mine, estimated from how the code is used. No symbols exist for this executable, so none of these are official.
Confidence: **certain** (the code leaves no doubt), **likely** (matches several observations), **guess** (one clue).
Addresses are for the 2007 / Ultimate HD `bio4.exe` (image base 0x400000). "Thunk" means a 5-byte `jmp` stub in the 0x40xxxx
region that forwards to the real function; callers call the thunk.

## Math and runtime helpers

| address | estimated name | what it does | conf. | evidence |
|---|---|---|---|---|
| 0xA7CCE0 | `sincos` / `sin` (CRT, SSE2 kernel) | libm trig kernel, 500,000 calls per second | likely | pure SSE2 math, no game state, called from everywhere |
| 0xA6B8EA | `__security_check_cookie` | MSVC /GS stack check (`xor ecx,ebp; call`) | certain | standard epilogue pattern |
| 0x40582B (thunk) | `MTXConcat(a, b, out)` | multiplies two 3x4 matrices | likely | three matrix pointers, used with `this+0xC` (mat_C) in the spin routine |
| 0x40D17F (thunk) | `MTXRotAxisRad(m, axis, rad)` | builds a rotation matrix about an axis | likely | args are (matrix out, axis vector, float angle); result concatenated into mat_C |
| 0x409421 (thunk) | vector helper (cross product or normalise) | prepares the axis vector for the above | guess | called just before the axis-angle helper with (a, b, out) |
| 0x40F3C6 -> 0x6CF8C0 | `AngleStepToward(from*, to*, curYaw, maxStep)` | returns the yaw change toward a target, clamped | certain | decoded in full; 715 callers; scaled by TurnStepFix |
| 0x408878 -> 0x6CF990 | `AngleApproach(from, to, maxStep)` | wrapped difference clamped to +/-maxStep | certain | decoded in full; 173 callers; scaled by AngleApproachFix |
| (59 call sites) | turn-helper callers that pass a deltaTime-scaled step | must not be scaled again by TurnStepFix / AngleApproachFix (`IsStepAlreadyScaled`) | certain (listing trace) | e.g. 0x7581B9, 0x75A25A, 0x75A3CC, 0x75A6C1, 0x75A730, 0x75F704, 0x75F764 in cSubChar/cPlAshley code |
| 0x4058A3 -> 0x6CF6B0, 0x40175D -> 0x6CF750 | siblings of the turn helpers | similar yaw functions (the second returns the full difference) | guess | similar shape; not hooked |
| 0x40C1A8 | angle wrap to (-pi, pi] | called after yaw updates | guess | used right after `ang += delta` in door and enemy code |

## Enemies (cEm) and models

| address | estimated name | what it does | conf. | evidence |
|---|---|---|---|---|
| 0x430890 | `cEm::moveSlope` (ground tilt) | tilts the body to the floor normal, slide timer at +0x798 | certain | traced; call site 0x45B243; fixed in PR #6 |
| 0x438180, 0x43A000 | slope tilt step helpers | angle steps of 0.0698 / 0.1745 / 0.349 and 0.9 smoothing on +0xA0/+0xAC | likely | census: called with 0x430890 about 10 times per frame |
| 0x64AFB0 | `cEmParts::floorClamp` | per-part floor clamp (queries floor, moves the part up) | certain | traced; PR #6 gate fix |
| 0x64AEA0 | part placement | places a body part from the root | likely | traced |
| 0x4074DC (thunk) | floor query `Atari::getFloorY(pos, ...)` | five stack args, returns floor height | likely | call at 0x64B107 |
| 0x405B23 -> 0x5AECE0 | flag test on `em+0x3CC` | bit 3 means "skip the floor clamp" | certain | traced; PR #6 |
| 0x45AD92 | clear of `em+0x3CC` bit 3 | start of each update | certain | traced |
| 0x47A02D | enemy eased turn toward the player | `yaw += AngleApproach(0, 0.3*diff, pi/20)` | certain | decoded; PR #7 |
| 0x40B087 (thunk) | `cMotBase::setSeq(id, flag)` | starts a motion on `this+0x328` | guess | `ecx = this+0x328`, args (id, 0) in door and player code |
| 0x40ADD0 (thunk) | sound request `SndCall(bank, id, pos*, 0, 0, 0)` | queues a sound at a position | likely | six args; door kick and push call it with bank and id constants |

## Thrown objects

| address | estimated name | what it does | conf. | evidence |
|---|---|---|---|---|
| em id 0x52 | thrown object entry (axe) in the em manager | rno 1 5 1 0 / 1 9 1 0 = flight, 1 4 = fall / bounce, 1 3 = idle in the pool | likely | logged in flight with gravity and bounces; user-confirmed they are the thrown axes |
| 0x5E1E36, 0x66FD35, 0x6FC1FC | `ThrownObj::spin` (three copies) | rotates `mat_C` by 2*pi/10 per tick about an axis | certain | matrix trace 0.628 per tick, fixed in PR #9 |
| 0xB0F510 | constant `2*pi/10` (float) | used by the three above and 10 other places | certain | value; the other 7 uses are untouched |
| em ids 0x53, 0x58 | pooled idle em entries | 14 entries at fixed positions, never moving | guess | logged |

## Doors and Leon's door push

| address | estimated name | what it does | conf. | evidence |
|---|---|---|---|---|
| 0x5C5196-0x5CB88A | door code | timers at +0x40C/+0x410, swing steps pi/7, pi/6 | certain | DoorSpeedFix |
| 0x5C9856, 0x5C985C | start of the slow door push (player 4.0.1) | 0x5C9856 advances the routine number, 0x5C985C sets `player+0x428 = 0x2D` (the kick window) | certain | traced writer; PR #8 |
| 0x5C9927 | slow push counter and kick cancel | decrements `+0x428`, checks the action button, sets routine 4.0.4 | certain | traced |
| 0x5C9121-0x5C91E2 | door kick hit handler | sets door state 0x1000801 / 0x1000101, queues a sound | likely | decoded |
| 0x764620 | player action routine with a counter and `+0x448 += 500..1500` | unknown (a timed action) | guess | census; uses `+0x428` |
| 0x7626E0 | player routine (rno 0 init) | sets state, calls 0x4054ED, then yaw step on +0xA4 | guess | census |
| 0x763DE0 | player "reset routine" | clears flags in the global, decrements the byte at `player->0x7D8->+0x42` | likely | census, read |
| 0x924D90 | per-frame player-state update | runs a routine table entry, then `--(player->0x7D8->+0x23)` | likely | census, read |

## Other per-frame functions found by the census (not fixed)

| address | estimated name | what it does | conf. |
|---|---|---|---|
| 0x5A8C80 | `TimerList::update` | decrements `entry+0x14`, calls the callback at zero | likely |
| 0x59C190 | fade / blend update | `--this+0x1F0` over total `this+0x1EC` gives progress at `+0x1E8` | likely |
| 0xA6B990 | unidentified helper | about 800 calls per frame | no idea |
| 0x66ED20 | table initialiser | fills a large local table of constants | likely |
| 0x9E57A0 | render state setup | sign flip `* -1` | guess |

## Data and globals

| address | estimated name | notes | conf. |
|---|---|---|---|
| 0xC05F3C | `GlobalPtr` (pointer to the global struct) | `+0x70` is deltaTime (1.0 at 30 FPS), `+0x530C` the frame counter, `+0x4FAC` the room id | certain (repo SDK) |
| 0xC537E0 | pointer used by the door slow-open check (`+0x378` float) | unknown object | guess |
| 0x121EC30 | a mode flag compared to 1 | seen in door and player code | no idea |
| 0xC5F690 | input state bits (0x400 = action button) | read at 0x5C993C | likely |
| 0xC27150 | per-object routine table indexed by the routine number | `924d90` runs `table[rno]` | likely |
| 0xC18208 | player action routine table | `7537b5` | likely |
| `em+0x128` | `pFloor_norm_128` | floor normal pointer; stale after a room change, never dereference it blindly | certain (also in repo SDK) |

## Rooms seen

| room id | notes |
|---|---|
| 0x0107 | stage 1 room 0x07: the room with the ladder at about (92,800 / -5,167 / -48,100) |
| 0x0105 | stage 1 room 0x05: the room above that ladder, entered at frame 114,769 in the clean 30 FPS run |
| 0x0104, 0x0120 | stage 1 rooms 0x04 and 0x20, start rooms of the test save |

## Ladder climb object (2026-12-30)
The player-side climb routine (bio4.exe+0x364620, see player.h) does not read the player's `objLadder_66C`; it climbs a sub-object of the global manager. GlobalPtr (0xC05F3C) `+0x50` (`pOption_50`, global.h) is a pointer to that object; each slot holds a value V whose resolved point (`pOption_50 + V`) is the `this` for the per-section transform.
| address | estimated name | what it does | conf. |
|---|---|---|---|
| GlobalPtr()+0x50 (pOption_50) | object-point manager | the object the ladder routine climbs; six slots +0x9c..+0xb0 | likely |
| pOption_50 + 0x9c/0xa0/0xa4/0xa8/0xac/0xb0 | six climb points | slot V -> point pOption_50+V, `this` for 0x65CD10; state 0->+0x9c, 1->+0xa0 then +0xa4, 2->+0xa4, 0xA->+0xa8, 0xB->+0xac, 0xC->+0xb0 | confirmed (decompilation) |
| 0x65CD10 | transform player to a section point | `this` = climb point; reads this+0x1D8, calls 0x660F30 | confirmed |
| 0x65CD60 | "section done?" check | returns bool (true -> advance section) | confirmed |
| 0x763240 | footstep-sound gate | plays the footstep sound when GlobalPtr()[0x4FC8]==1 && [0x4FCB]==2 | confirmed |
| 0x660F30 | transform (big) | the transform applied to the player (called by 0x65CD10) | likely |

## Added after the Ganado climb investigation (2026-12-27)

| address | estimated name | what it does | conf. |
|---|---|---|---|
| 0x453830 | Ganado obstacle response chooser | asks 0x453500 and sets routine 1.60 / 0x1004301 / 1.63 / 1.61 | certain |
| 0x453500 | obstacle probe (Ganado) | runs when ftol(em+0x734)%15==10, casts a test and returns 1-4 | likely |
| 0x42E680 | sibling probe (%15==11) | same idea, other trigger | guess |
| 0x468100 | Ganado routine 1.60 handler | starts the climb animation, moves pos by 20% of a remaining offset per tick, ends when 0x428F00 reports the animation done | certain |
| 0x428F00 / 0x406C17 -> 0x662920 | motion update | samples root motion (0x6623D0), adds the change to em+0x94 each call | certain |
| 0x40E2A0 | world collision step for enemies | called at 0x45B333; pushes out via 0x594EE0 -> 0x594AE0 -> 0x592D60 | likely |
| 0x42DFE0 | set walk/idle animation by mode | picks motions from tables on the enemy | likely |
| 0x5F85C0 | 2D/draw routine | false lead, not enemy code | likely |
| em+0x2CE | collision flags (0x100 = collision on) | cleared for the step when +0x4B0 & 0x11000 | likely |
| em+0x4B0 bit 0x20000 | climb window flag | set while event 0x0400 is active | likely |

## Chief's House insignia puzzle and sliding door (investigation started 2026-12-27, not solved)
Found with the sampling profiler (`sample_on.txt` next to the game, output `sample.csv`; map addresses with `funcmap.py`) and the look-at trace.
Names are estimates; confidence is how sure I am of the role, not of it being the puzzle slide.

| address | estimated name | what it does | conf. |
|---|---|---|---|
| 0x971d90 | BuildLookAtMatrix | cdecl(out, P, Q, R): forward = P - R, builds the 3 view basis rows plus translation terms into `out` | certain |
| 0x9e3830 | SetupCameraLookAt (2D/overlay camera) | builds a look-at from constants and calls 0x971d90; active only in the two insignia-move bursts | likely |
| 0x9e4e00 | DrawScreenQuad (2D sprite draw) | reads positions/scale from `this`, converts to int16 coordinates via 0xa6d840, draws; reads deltaTime | likely |
| 0x644de0 | DrawScreenObject dispatcher | switch on mode byte at +0x8e (0..3), calls the draw routine (0x642cb0 for mode > 3) | likely |
| 0x642cb0 | DrawScreenObject (mode 4+) | 63 calls, active only while the insignia moves | guess |
| 0x606d80 | (unknown) large state function active during the puzzle phase | 916 instructions, 91 calls, no deltaTime | guess, unread |
| 0x6027d0, 0x6ebba0, 0x6393d0 | (unknown) other per-tick functions that run only in the puzzle phase | | guess, unread |
| 0x6e41a0 | DrawModelWithLighting | pushes matrices/lights, draws a model; active every tick in the door phase | likely |
| 0x6ec3d0 | (unknown) door-phase function that reads deltaTime | | guess, unread |
| 0x5ea9f0 | SpawnEffectFromTemplate | copies a template, uses a random call; called a fixed number of times per run (138) | likely, ruled out |
| 0x6ba4a0 | ObjectTypeUpdate (generic per-frame object update) | switch on type byte, ruled out | guess, ruled out |

Findings so far
- At 30 and 120 FPS the puzzle phase lasts the same real time (it follows the player), so duration alone does not show which function is tick-bound.
- The two insignia moves appear as short bursts of 0x971d90 / 0x9e3830 / 0x9e4e00 / 0x642cb0, about 0.8-1 s each at both frame rates.
- A census of ALL functions (20,879 patched entries) crashed the Load menu: do not patch every function. The 300-function census is safe.
- Still open: the function that actually sets the slide speed of the insignia and of the sliding door. Next step: the `[LookAt]` trace (per-tick eye/target values of the camera) at 120 and 30 FPS.
- `[LookAt]` trace at 120 FPS (2026-12-27): caller 0x59f4d2 is the door cutscene camera (eye/target pan, ~0.7 units per tick, ~1530 ticks = 12.7 s, same real length as the 30 FPS door phase), so the camera is time-correct and is NOT the bug. Caller 0x6c7c7a is a fixed set of positions (light/shadow setup), not relevant. The slide and the door are objects, not the camera.
- Names to add: 0x59f4d2's caller function = CutsceneCameraUpdate (likely); 0x6c7a90 = LightSetupLookAt (guess).
- The user cannot see or hear the door after the cutscene ends, so only the on-screen motion during the cutscene can be judged.
- Next idea: trace per-tick motion/position changes of non-enemy objects (the existing `[MotTrace]` hooks only enemies via 0x662920).

- Call-count census of the 23 puzzle-phase functions (2026-12-27, saved as scratchpad pc30.csv / pc120.csv): every function runs once per tick (counts scale ~3.5x from 30 to 120 FPS, as expected). The insignia-move pair 0x9e3830 / 0x9e4e00 ran 86 times at 30 FPS (about 2.9 s for the two moves) and 279 times at 120 FPS (about 2.3 s): the slide lasts nearly the same real time at both rates, so no 4x speed-up was found. 0x9576c0 runs exactly once per tick (60 per 2 s at 30, 241 at 120): it is a per-tick main-loop function. The door cutscene lasted the same real time (~12-14 s) at both rates, and the door object's animation frame steps 1.0 (30 FPS) / 0.25 (120 FPS) per tick, i.e. correctly.
- Conclusion so far: the puzzle slide and the door cutscene both look time-correct in the measurements. What "too fast" means is not yet pinned down (input repeat? sound? a visual detail inside the slide?).
- CORRECTION (2026-12-27, from the `[ObjUpd]` trace of 0x606d80 at 120 FPS): 0x606d80 is NOT the puzzle. It is the per-object update of effect objects (types 0x00 sub 0x12/0x24/0x25, 0x7d sub 8, 0xd4 sub 0/3/4: particles, debris, dust, sparks). Name: EffectObjectUpdate (likely). Its tick counter in the object (+0xB8, upper 16 bits, +0x10000 per update) advances once per 30 Hz tick, i.e. every 4th frame at 120 FPS, so effects are time-correct. The earlier "puzzle phase" label (0x606d80, 0x6027d0, 0x6393d0, 0x6ebba0) was just the room's effect and draw load, not the puzzle code. The orb rotation and the door slide do not go through 0x662920 (motion update) or 0x606d80.

### Chief's House insignia orb and sliding door: located in memory (2026-12-27, from the memdiff + `[MemW]` traces at 30 and 120 FPS)
Found with the per-tick memory diff of 0x6200000-0x6500000: two groups of blocks change for the SAME number of ticks at 30 and 120 FPS (tick-bound = the speed bug).
| what | address (static between runs) | notes |
|---|---|---|
| door slide, group F | blocks 0x63b5000-0x63b5a00 (object near 0x63b5000), position X at +0xDC (0x63b50dc) | X goes 13449.37 -> ~11380 in 93 ticks, exactly -22.2227 per tick (0x41B1C71C-ish), same step at both frame rates; 93 ticks = 3.1 s at 30 FPS, 0.78 s at 120 |
| door slide, group E | blocks 0x628e100-0x628e500, 0x63ae400-0x63ae600, 0x647d600 | mirrored copies of the same transform (X at +0x20 in block 0x628e300 and +0xB8 in 0x63b5400, +0x78, +0xE8) |
| door/puzzle tick counter | 0x647d670 (block 0x647d600 +0x70) | +1 per tick (0x15, 0x16 ... 0x48 ...); 0x647d600 +0x60/+0x68 are 0/1 flags, +0x6C a state value (4, 0x50, 0x54, 0x58 ...) |
| orb rotation matrix | block 0x628e300 +0x24..+0x3C and block 0x63b5400 +0xBC..+0xFC | cos/sin terms: sin steps 0.0694 per tick (0.070, 0.139, 0.208, 0.276 ...) for ~22 ticks per quarter turn (0.73 s at 30 FPS, 0.18 s at 120), then snaps to 0/1 exactly |
| orb object header | 0x63b5400 +0x98 = 9, +0xA0 = 0xB1BC28 (vtable-like pointer), +0xB8 = position X 13449.37 | the orb moves with the door (same X) |
Writer functions: not yet found (hardware write watch `[Hw2]` on 0x647d670, 0x63b50dc, 0x628e324, 0x63b54bc is the next step). Names to assign once found: SlidingDoorStep (door X -= 22.22 per tick), OrbRotateStep (matrix angle += ~0.0694 per tick), PuzzleStageCounter.

### Constructors found through vtable pointers (2026-12-27)
A constructor writes its own vtable pointer into `[this]`, so searching the disassembly for `movl $vtable,(%reg)` finds it.
| vtable | constructor | class (estimated) | notes |
|---|---|---|---|
| 0xB1B5C4 | 0x65CE10 (`thiscall`, `this` in ecx; the vtable store is at 0x65CE50) | cCoord | matches `cCoord` in SDK/cCoord.h: sets `+4`=1, inits `mat_C` (+0xC) and `l_mat_3C` (+0x3C) via 0x40AC22, `scale_AC`..`r_scale_B8` (+0xAC..+0xC0) = 1.0, `pParent_6C`=0. Base class vtable was 0xB14588 (cUnit) |
| 0xB1BC28 | 0x667D30 | a cModel-derived class (object/effect, size >= 0x3DC) | calls the cModel base constructor via thunk 0x4089A9 -> 0x6632B0, then sets byte +0x3D4 and dword +0x3D8 to 0 |
- The door object's position X (0x63B50DC) is `pos_94.x` of a cCoord whose base is therefore 0x63B5048 (0x63B5048 + 0x94). That identifies the door as a cCoord-based object and the offsets in the table above as named cCoord fields (`pos_94`, `world_70`, `ang_A0`, `scale_AC`).
- Destructors: vtable slot 0 (0x401D39 for cCoord, 0x40BA1E for the 0xB1BC28 class) are thunks to the scalar deleting destructors; not read yet.
- Class chain of the orb class (vtable 0xB1BC28, ctor 0x667D30): its base constructor 0x6632B0 (vtable 0xB1B794) does `be_flag_4 |= 0x21`, sets byte +0x12E = 1 and calls a further base through thunk 0x407D01 (not read yet). Nine classes share this base 0x6632B0 (constructors at 0x667D30, 0x667F20, 0x6698E0, 0x723A70, 0x73A5F0, 0x73E230, 0x8E75D0, 0x8E8900, 0x8E8C90): a family of object classes (probably the cObj/cModel-derived "etc" objects). None of them has a definition in the repo's SDK (checked: no class with vtable 0xB1B5C4/0xB1B794/0xB1BC28 or these constructor addresses appears in dllmain/ or includes/; cEm 0x408, cObj 0x32C, cObjWep 0x76C, cPlayer 0x814, cEm10 0xC64 are the only sized object classes, none matches size ~0x3DC).
- Rule from the user: do not recreate existing definitions. New class headers go in dllmain/SDK/ (where re4_tweaks defines game classes), extend existing classes (cCoord in cCoord.h, cModel in model.h, cObj in obj.h, cEm in em.h) instead of redefining them, and use the same conventions (assert_size, field names with the _OFFSET suffix).

### Guard-page write trace results (2026-12-27, run at 120 FPS, game slowed by the traps)
- Door objects are created at room load by `0x6C6720` -> `0x6C5FE3` -> `0x65E9CF` -> `0x65E8A0` -> `0x65D86A/0x65D900` (+ writes by `0x971CC8..0x971CF7` = a 3x? vector/matrix copy; `0x65B330` = a cCoord-family constructor with `0x65B338..0x65B452` field inits; `0x70DBF6..0x70DC23` = bulk zero/init of a 0x40-byte struct). Orb class: constructor `0x667D30` is called from `0x664D90` (called from `0x6C6685`, `0x63CF76`).
- `0x65CD90` = `cCoord::matUpdate()` (vtable of class 0xB1B5C4, slot via thunk 0x401D1B): builds `l_mat_3C` (+0x3C) from `ang_A0` (+0xA0) via 0x409DE5, writes `pos_94` (+0x94) from the matrix via 0x40E46C, `scale_AC` via 0x40DC42, `mat_C` (+0xC) via 0x40C978, and calls child-parts updates when `+0xF4` is set. During the slide it runs every tick (writes `pos_94` of the object at 0x63B5448, e.g. 0x63B54DC, each tick: this is a consequence of the slide, not its cause).
- The instruction that subtracts 22.22 from the slide position was not captured yet (the filter excluded the CRT block-copy at 0xA74B00..0xA74CFF). Next run keeps it.

### Insignia puzzle controller FOUND (2026-12-27)
Global `0xC798CC` = pointer to the puzzle state block (byte +1 = state: 0 init, 1 running, 2 finishing; dword +0x10 = slide tick counter; +8.. = orb data, orb angle (degrees, int) at +0xC).
| function | estimated name | what it does |
|---|---|---|
| 0x8CDF70 | InsigniaPuzzle_SlideDoorUpdate | per-tick state machine. Gets the 4 door parts by ID (0x20, 0x21, 0x22, 0x32) through 0x405137 (GetIdUnit-like). State 1: `pos_94.x -= 22.2222` (double at 0xB2D288 = 2000/90) on each, then a virtual call (vtable +0xC = cCoord::matUpdate); counter at state+0x10 `++`, ends when it passes 0x5A (91 steps). Cancel flag test `0xC5F690 & 0x20000000` skips to finish. State 0 plays the door sound (0x40CFA9 with 5) and zeroes the counter; state 2 waits for 0xC6CA50 (a fade/ready check) |
| 0x8CE700 | InsigniaPuzzle_OrbRotateUpdate | per-tick orb rotation: `angle += 4` degrees (cap 90), 4 direction cases (movsbl state+9: 1..4 = rotate about axis 0x78 or 0x79, +/-), builds the rotation matrix through 0x40D116 with `angle * 0.0174532925` (double at 0xB11658) and copies it to the 4 child objects (0x3C+ offsets) |
| 0x8CCBA0, 0x8CDC70, 0x8CE220, 0x8CE3A0, 0x8CF310, 0x8CF350 | InsigniaPuzzle_* (not read) | the other functions that use the state block |
Fixed in the `120hz-puzzle-door` branch (`PuzzleDoorFix` in FrameRateFixes.cpp): slide step scaled by dt + tick counter advanced once per 1/dt ticks; orb step `4 * dt` degrees (8-bit immediate at 0x8CE732). Gated by FixMovingGeometrySpeed.

### Well lid (Chief's House, shoot the board; lid falls on the well) - NOT FOUND yet (2026-12-27)
User: lid drops faster at 120 FPS with fewer frames of the fall animation, and the bounce on the well top seen at 30 FPS is missing at 120.
Ruled out: all traced cModel motion updates (0x662920) advance 0.25 frame/tick at 120, 1.0 at 30 (correct); the 121 functions that do "pos/ang field +/-= constant" mostly did not run during the fall; 0x668A30 (class vtable 0xB1BC28 family, effect-like: fades RGBA by *= per tick at +0x360..0x36C, age at +0x38A) runs during the fall but looks like board splinters/dust; page-guard writer of the moving block near 0x62A2300 was 0x668A30 -> 0x6690E9 (pos += dt*vel at +0x130, already dt-scaled) and 0x658ADB.
Open leads: the lid animation is advanced by something not hooked; sampler windows were too coarse (needs shot time marked); try a trace of the player's shotgun hit event (0x..) and which object the "break board" trigger spawns.

See also: `STRATEGIES.md` (how we find tick-bound behavior, what worked and what did not) and `TRANSFORMS.md` (map of movement/slide/rotation functions by behavior class).

### Well shot run (2026-12-27, 120 FPS, tools [Glob]/[New]/[MARK]/[Coord])
- The shot is visible in the global struct at one tick (frame 111755): +0x4F3C/40/44 = hit position (floats, here -33551 1301 -11310), +0x846C = 1, +0x8474 = 1, +0x8470/+0x8478 incremented (counters), +0x501C/5020/5024 flicker (flags 0x00800000 / 0x20000000 / 0x01000000 set for one tick).
- Objects that moved only after the shot: cCoord (vt 0xB1B5C4) with local positions (-264,0,0), (264,0,0), (-154,0,0), (154,0,0) and rotating over ~2-3 s (ticks 349/233/120): likely the lid pieces; objects 0x62752f0, 0x62696e0, 0x626a1f0, 0x626a3c8, 0x62698b8, 0x62a2b38; and a class 0xB1B8E0 object (ctor 0x663920/0x6643F0, vtable slots 0x664A80 dtor, 0x66D770, 0x426A80, 0x65CD90 matUpdate, 0x66E5C0, 0x428580) that fell (-32762,1399,-8150) -> (-31266,42,-8425) in 120 ticks (1 s real time, same at 30 FPS = time-correct).
- Still needed: the same shot run at 30 FPS to compare tick counts of the lid-piece objects.
CORRECTION (shot run): the global fields +0x846C/+0x8470/+0x8474/+0x8478 that changed at the shot are the crosshair/aim rectangle (all four get the same value added by 0x6869C0 and 0x9039E0; set by 0x6C25C0 and 0x6C2FF0), and +0x4F3C..+0x4F44 is the aim target position (written at 0x458155 and 0x45845C). They show that the PLAYER fired, not that the board broke, so they do not lead to the lid. A page-guard on the global struct's page crashes the game at boot (hot page, single-step state shared across threads): do not do that.

### Board shot: what the shot creates (2026-12-27, from [New] lines, 120 FPS)
At frame 111758 (3 ticks after the shot, at the aim target pos -33562 1318 -11448): 2 objects of class vtable 0xB1B874 (ctors 0x663890 and 0x664310, thunks 0x401CB2 / 0x403EDB; 0x664310 is called from 0x664D40, itself only reached through a function pointer or vtable, thunk 0x403436) and 5 of class 0xB159FC (ctors 0x5E8DA0 and 0x5E97E0, thunks 0x4044DF / 0x40ACC7). These are hit effects (impact/debris spawners). At frame ~111836-111865 four to seven short-lived objects (class changes to 0xB0D6EC = destroyed state) appear with large offsets (+-1000..4000) = debris pieces, one of which (0x63A9784, class 0xB1B8E0, ctor 0x663920/0x6643F0) falls (-32762,1399,-8150) -> (-31266,42,-8425) in 1 s of real time at both 30 and 120 FPS (time-correct) and is then destroyed.
Family note: classes 0xB1B874, 0xB1B8E0, 0xB1BC28 (the insignia orb) all have ctors in 0x6638xx-0x667Dxx and share the base ctor 0x6632B0 (see the earlier table); 0x668A30 is the update of a class in this family (RGBA fade at +0x360..0x36C). So the "orb" and the shot debris are the same effect-object family. Hence fixing per-tick decay in this family could affect both; not examined yet.
Not found: the board's HP / break handler and the lid itself. The lid probably exists before the shot (it was not in the [New] list); the shot changes its state.
### Lid animation object FOUND (2026-12-27)
Object 0x63E67F0, id 0x2B, motion update called from 0x73E53A (inside the class with ctor 0x73E230, family of the base ctor 0x6632B0) restarts its 45-frame animation (motframe 0 -> 44.75) at exactly the shot frame (111755 at 120 FPS, 110439 at 30 FPS). Advance: 0.25 frame/tick at 120, 1.0 at 30 (time-correct, 1.5 s). So the animation clock is fine, the visible lid is probably driven by child parts/another system; the pieces with local pos +-264/+-154 (cCoord 0xB1B5C4) rotate after the shot.

### Well shot, timeline by tick offset from the shot (2026-12-27, same scene at 120 and 30 FPS)
- +2 ticks at both rates: burst of hit-effect objects (classes 0xB1B874 x2, 0xB159FC x5, 0xB15948 many, 0xB15EA0, 0xB1B0AC, 0xB114CC): time-correct (the creation is immediate).
- Debris object class 0xB1B8E0 created at +81 ticks (120 FPS, 0.68 s) vs +21 ticks (30 FPS, 0.70 s): time-correct.
- Destroyed-state objects (class -> 0xB0D6EC) at +80 and +109..111 ticks at 120 FPS (0.67 s, 0.92 s) but at +35 and +58..63 ticks at 30 FPS (1.17 s, 1.95 s): at 120 FPS these happen about 1.7-2.1x sooner in real time (neither tick-bound nor time-correct). These are the short-lived effect classes 0xB15C68 / 0xB15948 / 0xB15CC4 whose lifetimes are not scaled properly. Not yet examined.
- Lid animation object 0x63E67F0 (id 0x2B): time-correct. Local-pos pieces 0x6276738/0x6276910/0x6276560 and debris 0x62A2xxx: time-correct.
Result so far: nothing found that runs 4x too fast in this scene except possibly the effect lifetimes (about 2x).

### Well lid, whole-memory scan near the hit point (2026-12-27)
Scan of all committed memory (1.1 GB) for vtable objects within 3000 units of the aim target found only static objects around the well (no position/angle change over 2.5 s after the shot): class 0xB150A4 at (-33847,2641,-9766) ang x 1.58 and class 0xB150D4 at (-33563,0,-11460) (door-family, update wrappers 0x5CE570 -> 0x5CE2D0 and 0x5CD6C0 -> 0x5CD5F0, ctors 0x5AFDA8/0x5B0541 and 0x5AFE28/0x5B05A1), three 0xB1BC28 orb-family objects (one exactly at the well position, 0x63AE890), 0xB1B850, 0xB0EDA8. Objects exist twice (0x6344240 and 0x159E4260: the pool is mirrored). A timer dword in the 0xB150A4/0xB150D4 objects runs 63 ticks at 120 FPS vs ~15 at 30 (time-correct).
Conclusion so far: every lid-related quantity measured (animation clock of 0x63E67F0, its fields, creation timeline, debris, pieces) is time-correct. The visible lid fall is probably driven through model part matrices (skeleton pose) or physics not visible as cCoord pos/ang. Possible next: dump the 0xB1BC28 object at the well and its parts' matrices per tick at both rates; or check how the pose is built from motframe (does the pose use int(frame))?

### Lid animation class identified (2026-12-27)
Object 0x63E67F0 / 0x6456478 (id 0x2B): class vtable 0xB251F4, ctor 0x73E230 (calls base ctor 0x4089A9, sets +0x354 flags |= 0x1C, state byte +0x352), move() = 0x73E430: jump table on state byte +0x352 (6 states -> vtable slots 8..13 = 0x737700, 0x737710, 0x73E310, 0x737720, 0x737730, 0x73E320: ALL EMPTY stubs), then vtable slot 6 (0x7376E0), then the motion update 0x406C17 (-> 0x662920) when +0x1D8 (Motion) is set. So the object is a plain animated prop: the lid fall is pure keyframe animation (45 frames, started at the shot) with no logic of its own, and the clock is time-correct. The parts dump found the other well objects (0xB150A4/0xB150D4/0xB1BC28 at the well, 1 part each, static) do not change. Hence no unscaled quantity has been found for the lid; remaining ideas: (1) the animation's fractional-frame sampling/Hermite keys (bounce lost?), (2) the Hokan (interpolation) counters in MOTION_INFO (+0x1D8+0xC4/0xC5, tick-based), (3) measure the real fall time at 30 vs 120 FPS by video to see whether it is a speed or a smoothness/bounce problem.

### Etc object factory 0x664D40 and class header (2026-12-27)
Factory (thiscall; args param, etcId 0..0x43) maps etc ids to ctors; table written into dllmain/SDK/etcObj.h (local). Etc 0x0B = prop class 0xB251F4 (ctor 0x73E230), etc 0x02 = 0xB1BC28 orb/effect family, etc 0x0A = debris class 0xB1B8E0. Base ctor thunk 0x4089A9 -> 0x6632B0. Not yet compile-checked (game was running).

### Well lid FOUND as pose data (2026-12-27, from the two screen recordings and [Mat])
Video frame analysis (60 FPS recordings): lid falls propped->flat in ~12 video frames at 30 FPS and ~4 at 120 FPS (3-4x too fast at 120).
Matrix trace: the moving thing is a bare cCoord (vtable 0xB1B5C4) at 0x62914D0, parent (+0x6C) = the 0xB1BC28 object 0x63AEC6C at (-32136,751,-8810), ang z -0.698 rad (propped). Its own ang z (+0xA8) is written directly each tick: 0, 1,3,6,10,15,21,28,36 degrees (ticks 3..10), then bounce 35.5, 34, 35.5, 39.5 (ticks 11..14); identical per tick at 30 and 120 FPS = tick-bound. No other field of the part changes (no speed/gravity fields in it). Parent's type fn (table 0xC06740[0]) is an empty stub; its +0x3D8 callback is 0.
WARNING: a PAGE_GUARD write watch on the pool page 0x6291000 crashed the game immediately when armed (second crash of this kind). Do not use page guards on pool pages either.

### Main loop and scene update, found while hunting the well lid (2026-12-27)
- Main per-tick loop = 0x63E4B0 (calls profiler marks 0x403EA9 between stages). Stage order (call sites): ... 0x63E52C -> 0x40BC67 -> 0x6C4C00 (scene/event update), 0x63E5C1 -> 0x404228 -> 0x5B0080 (enemy manager 0xBFCB04: per-unit 0x5AF650, units use dispatch via table 0xBF4330), 0x63E61D player virtual, 0x63E65F -> 0x4030EE (object manager 0xC066C0: lid parent 0x63AEC6C is moved here, its matrix built via 0x65CD90 -> 0x65B5B0 parts loop).
- 0x6C4C00 (scene/event update, 156 bytes) calls: 0x6C4820, 0x6C49F0, 0x6B0540(room id) with ecx=0xC63CD4, 0x628250 (task scheduler tick, ecx=0xC02C48, uses deltaTime at +0x104 per task as a seconds timer), 0x6C3D90 (ecx 0xC64310), 0x6CF3A0.
- 0x6B0540(roomId): per-room callback dispatch: table 0xC107F0 + stage*8 {ptr, count word}; entry (12 bytes) +8 = callback. Chief's House room 0x105 (stage 1, no 5): entry {0x950001, 0x40541b(->0x8CF350), callback 0x40DF8F -> 0x8CF230}. 0x8CF230 = insignia puzzle scene setup (spawns task 0x8CEB30 through 0x4089B8 / 0x6B4600, flag 0x528C bit 0x20000000 / 0x174 bit 0x40000000). Task function 0x8CEB30 calls 0x8CE3A0 (puzzle). NOT the lid.
- Sampler result (stage sampler on the 36 call sites of 0x63E4B0): the lid part's angle (+0xA8 of 0x62914D0) changes between the call at 0x63E52C and the next sample at 0x63E53A, i.e. INSIDE 0x6C4C00 (scene/event update). Narrowing further with samples inside 0x6C4C00's callees (build 15:56).
- 0x4A8F10 / 0x5E8DD0: virtual unit functions that build matrices (rotation builder 0x658B00 cdecl, translate 0x658AD0, scale via 0x40DC42, then 0x65B5B0 parts); 0xB0F15C = enemy-type class (move 0x4AA940, state byte +0xFC dispatched via table 0xBF4330).

### The game's tasks are coroutines on threads (2026-12-27, from the lid hunt)
Stage sampler narrowed the lid angle write to the thread-handoff code 0x973890 / 0x973920 (Win32 sync calls through the import table, thread objects at 0x126AD88, current thread 0xC64490): the scene task list (0x6C3D90 -> 0x6C5350) resumes task threads that run script-like functions (e.g. 0x8CEB30 for the puzzle) and yield back each tick; the lid animation is probably such a task (writes the part's angle once per resume, then waits one tick). Task entry is stored by 0x6B4600(id, prio, ?, entry, ?, ?) at thread record +0x40. Hooked in the debug build as [Task] to name the lid's entry function. Main-thread call sampling cannot see code run on those threads.

### Well lid hunt: summary of data and method (2026-12-27)
Evidence (logs saved in the scratchpad: mat_saved.log [Mat] matrix trace, lidf.log/lidf2.log [LidF] field dumps, lidmat2.log [LidMat] caller chains, bracket.log [Bracket], ptr.log/ptr2.log [PtrScan], stage.log/stage2.log/stage3.log [Stage], roomcb.log [RoomCb]):
- User screen recordings (60 FPS video, ~/Videos/Screencasts/Screencast_20261227_150036-120FPS.webm and ..150202-30FPS.webm): lid propped->flat in ~12 video frames at 30 FPS, ~4 at 120. Shot flash at video frame 151 (30) / 231 (120); lid starts moving 2 frames later.
- Lid parent: class 0xB1BC28 object 0x63AEC6C (id+100=2, type+101=0, +3D4=9, flags 0x2827), pos (-32136.2, 751.0, -8810.3), ang z -0.698 rad; no motion data (+0x1D8 = 0), childParts_F4 = the bare cCoord 0x62914D0 (vtable 0xB1B5C4, pParent_6C = parent). Parent type function = table 0xC06740[0] = 0x40A2B3 -> 0x667860 (empty). Parent move 0x667CC0 -> matUpdate 0x65CD90 -> parts 0x65B5B0 / 0x405DBC (0x65BC60 composes world matrices; builds via 0x658B00 rotation, cdecl, 0x658AD0 translate).
- Part angle +0xA8 (rad) by tick after the shot (identical at 30 and 120 FPS): t3 0.01745, t4 0.05236, t5 0.10472, t6 0.17453, t7 0.26180, t8 0.36652, t9 0.48869, t10 0.62832, t11 0.62019, t12 0.59401, t13 0.62019, t14 0.69000, then constant (degrees 1,3,6,10,15,21,28,36,35.5,34,35.5,39.5). No other field of the part changes (no speed/gravity/counter).
- Other well objects: 0xB150A4 0x6344240, 0xB150D4 0x6345048 (+0x328 float 0,0.25,0.5,0.75,0 in ticks 0-4: a quarter-step counter, purpose unknown), light attached to the parent at the shot (+0x19C pointer set tick 1, cleared tick 9). Pointer scan: nothing points at the lid except the room object table (0x623C284 +0x758/+0x75C, mirrored at 0x1A43C2A4) and list links; objects are mirrored (0x1A4xxxxx copies).
- Writer bracketing, narrowing in 4 steps: main loop 0x63E4B0 call 0x63E52C (0x40BC67 -> 0x6C4C00 scene/event update) -> 0x6C3D90 request/task list (site 0x6C3E4F call 0x405821 -> 0x6C5350) -> thread hand-off 0x973920/0x973890 (Win32 sync via import table 0x170C8xx, thread records at 0x126AD88, current 0xC64490). Conclusion: the lid is animated by a task running as a coroutine on its own thread; main-thread samplers cannot see its code.
Method notes: (1) polling the target field from hot hooks (0x658B00) brackets a writer between two known calls; (2) a stub-per-call-site sampler (stage sampler) patched on exact call sites from the disassembly can be applied recursively; (3) page-guard watches crash the game (global struct page and pool pages); (4) hooks must match the callee's calling convention (0x658B00 is cdecl; a stdcall wrapper crashed at boot); (5) pointer scans find controllers only if they hold the pointer.
Next: [Task] hook on 0x6B4600 (build 16:03) logs every task entry function; find the one created for the lid, read it for the per-tick step/wait and scale it.

### Scripted tasks and the wait primitive (2026-12-27, lid hunt, [Task] log)
- Task creator 0x4089B8 -> 0x6B4600(id, prio, ?, entry, arg, ?) stores the entry. Room 0x105 tasks logged at room load (frame 110790): 0x8CCA80 (id 0x1A), 0x8CD100 (id 1), 0x8CF310 (id 6), 0x6BECE0 x5 (generic); at the room entry also 0x8CAE50, 0x8CA6F0. At the shot (+3 ticks, same tick the lid starts) the task 0x8CD6D0 (id 0xC) is created from 0x8CEE71 inside task 0x8CED00 (loops each tick with wait(1) watching room flag 0x8000000/0x4000000, copies object 0x8D transform to object 0x9B, then spawns 0x8CD6D0 when the flag is set).
- 0x8CD6D0: gets object slot 0x30 (0x6C5B50(id) = table 0xC69390[id]), does ang_z(+0xA8 of its childParts +0xF4) -= 0xC243E4(1 deg)*4.0 each iteration, yielding wait(1) between iterations, until ang_z <= 0xC243F8 (-0.73 rad); then 0x40275C(9,1). Whether this is the lid's sequence (1,3,6,10... deg observed) is NOT confirmed: steps are constant here.
- THE WAIT PRIMITIVE: 0x404110 -> 0x6C4780(n) -> 0x6C4DB0(n): n==0 no wait; n==1 (and 0) sets the task's timer (+0xC) to 0xB1B57C = 1e-5 (resume next tick, at ANY frame rate); n>1 sets timer = n; the scheduler (0x6C5350 state 2) subtracts deltaTime (0x588200: timer -= global+0x70) and finishes when timer <= 0 (0x4288B0). So waits n>1 are time-correct (n in 30 FPS ticks) but wait(1) loops run once PER TICK: every scripted loop of the form { do step; wait(1) } is tick-bound at higher FPS. This is the general mechanism behind scripted scene animations running too fast (lid, probably more).
- Candidate global fix: make the n==1 timer 1.0 instead of 1e-5 (then wait(1) = 1/dt ticks), BUT scripted code already scaled per tick (puzzle PuzzleDoorFix) would then double-slow: needs per-task treatment or removal of the puzzle scaling if the puzzle loops use wait(1).

### Well lids RESOLVED (2026-12-27, PR #15 Desmondchaser27/re4_tweaks, WellLidFix in FrameRateFixes.cpp)
All addresses are static code addresses in bio4.exe (image base 0x400000, no relocation; the 2007 exe is the same every run). The fix finds them by byte pattern, not fixed address. Objects/pointers they touch are dynamic (pool memory).
- 0x6C4DB0(n) wait primitive (reached via 0x404110 -> 0x6C4780 -> 0x4083AA): n<=1 sets task timer +0xC = 1e-5 (float at 0xB1B57C) = resume next tick at ANY fps; n>1 sets timer n and the scheduler (0x6C5350 state 2) subtracts deltaTime (0x588200) = time-correct. THE general cause of scripted scene loops of form {step; wait(1)} being tick-bound. Hook point for wait: the call sites inside each script, not 0x6C4780 itself.
- 0x8CD7F0 (size 678, 2 copies: 0x8CD7F0 and 0x7AA060) Chief's House (room 0x105) well lid script: fetches objects 0x31/0x30 via 0x405137 (id->scene object, table 0xC69390), waits for trigger (0x40F1C8), fall loop (angle +0xA8 of child part +0xF4 of object 0x30), then bounce. Wait call sites at fn+0x16B,0x227,0x24E,0x273,0x298. Creator task: 0x8CED00 (spawns task entry 0x8CD6D0 = a sibling). Lid part is bare cCoord 0x62914D0 (vtable 0xB1B5C4), parent class 0xB1BC28.
- 0x8C9370 (size 695, 1 copy) Farm (room 0x103) well lid script: arg block {+0 id of object A, +4 id of lid object, +0x10 event id}. Fall loop is dt-scaled (angle +0xA0 += dt*..., wait(1) at 0x8C94F4, time-correct, left alone). Bounce = four wait(1) at fn+0x238,0x25F,0x284,0x2A9 (ret addrs 0x8C95AD,95D4,95F9,961E) = tick-bound, patched. Wait-for-trigger loop at 0x8C9424. Siblings seen in room 0x103: 0x8C97E0, 0x8C9840, 0x8C9E70 (wait loops at 120/s = waiting for triggers, not animations).
- Detection tool: WaitAggregate in local DisplayTweaks.cpp (debug, 120hz-support): logs [WaitAgg] room/ret/n/calls per second; tick-bound loops show ~fps calls/s. Faster than the object->matrix->function route; use first for other scripted scenes.
- Fix design: redirect the wait call sites to a hook that waits 1/dt ticks and lerps the angle between steps (script reads the angle back so steps stay exact).

### Lid scripts: objects, arguments and helper functions (2026-12-27)
- Lid functions 0x8CD7F0 / 0x7AA060 / 0x8C9370 are free functions started as tasks (referenced only by `push imm` at 0x8CEF3F, 0x7AB14F, 0x8CA066), never from a vtable. Task creator 0x405D1C(prio 0x14, entry, arg, 0, 2, 0).
- Arguments: Chief's House gets arg 0 and looks the lid up with fixed ids 0x31/0x30 via 0x405137. Farm gets a pointer to a block {+0 id A, +4 lid id, +0x10 event id} (ids, not pointers; block origin untraced, esi at 0x8CA066).
- Objects: the lid = cParts (cModel::childParts_F4) of the scene object; Chief's = bare cCoord 0x62914D0 (vtable 0xB1B5C4), parent class 0xB1BC28 object 0x63AEC6C; ang_A0.z (+0xA8) Chief's, ang_A0.x (+0xA0) Farm.
- Helpers: 0x405137 (id->cModel*), 0x40ADB7 (ecx 0xC63CD4, room id -> flag record, dword +4 flags: 0x8000000, 0x4000000, 0x40000000), 0x40275C(flag,val) / 0x402C1B(flag) script flags, 0x40ADD0 (effect/sound call at pos), 0x40A3E4 (copy transform from event data), 0x4073C9 / 0x40F1C8 (object setup / ready test polled with wait(1)), 0x405D1C and 0x4089B8 task creators, 0x404110 wait.
- SDK: dllmain/SDK/scriptTask.h (local, untracked) holds all of the above; etcObj.h notes the lid is a cParts. Both compile (checked 17:03, build not deployed).

## Cloth motion (Leon jacket/hair, 2026-12-27; fixed in PR #17)
- Stepping fix (2026-12-29, replaces the per-term patches of PR 17/19/47): hook the thunks 0x40AAF1 / 0x40B285 / 0x40D22E (all callers), run with deltaTime 1, keep part state (cParts +0x150..0x19C), wind phase (info+0x48), root old pos (part 0 +0x7C) and model+0x3EC movement only once per 30 FPS frame; draw between the last two kept steps (a guessed next step jittered the side packs) by blending the hang direction at the pose subtracts 0x676016 / 0x677983 / 0x679385. Model flag 0x200000 (+4) = reset to rest pose (0x674960), so that step must be kept. 0x679A20 has no callers.
- Motion routines (estimates): 0x674BA0, 0x676710, 0x677FE0 (args: model, CLOTH_INFO*, int); reached from cPlayer vtable slot 21 -> 0x754330 -> 0x680570. They run once per tick per cloth info (Leon has two, 0xC62E98 and 0xC62F58).
- Per cloth part (cParts +0x150..0x170): +0x150 vec3 velocity (= (pos - old) * k / dt), +0x15C pos, +0x168 old pos. New pos = pos + vel*dt (+ root delta, wind, constraints). Damping k = 0.5 to 0.75 per part (list at info+0x24 or info+0x40).
- Info fields seen: +0x48 wind phase (advances by rand*c*dt, then sin), +0x5C flags, +0x3C 25.0, +0x40 0.5, +0x4C 0.1, +0x50 0.5.
- Gravity step: "fsubrl [0xB0E068]=2.0" after flds dt at 0x674E9F, 0x6769AB, 0x67828C (factor g*dt*(2-dt)). Wind: vector add 0x407F81 at 0x674FFC, 0x6750DB, 0x67837F, 0x676AA4. Damping: "movl [0xC05F3C],%eax; fdivs 0x70(%eax)" at 0x675FD2, 0x67934A (0x676710 has no match; 0x679A20 is a similar function not covered).
- Distance constraint passes (from 0x675555) pull parts toward neighbours by a fixed fraction per tick; left unchanged (looked right after the three fixes).
- Helpers: vec sub 0x40E412, vec scale 0x4097BE, vec add 0x407F81, sin 0x40C1A8, rand 0x4019BA.
- Side packs (2026-12-27): cloth info 0xC63198 (num 2, parts 29/30, flag 0x100, damping 0.70, gravity 25, max 0.10, windrate 0.1) runs in 0x677FE0 (pendulum variant). Per part: pos = anchor + normalize(pos - anchor) * length(+0x174); cone-angle limit against the +0x134 hang direction; collision 0x6739d0/0x6736a0 sets +0x198 bit 0 (k is then multiplied by 0.3, double at bio4.exe+0x70E808; an earlier note said "doubles", which was wrong). At 30 FPS the packs stretch to 200+ and are snapped to the 100 rope each tick (kills swing); at 120 they swing for ~12 ticks after a stop. Fix: keep original per-tick damping for this info (PR 19). Leon's stop is identical at all rates (speed to 0 in one tick, motion frame resets).
- Merchant coat (2026-12-29): cEm18 (enemy vtable 0xB0E344, cloth vtable 0xB0EAC0, move 0x482460). See dllmain/SDK/em18.h. CLOTH_INFO at em+0x664 (27 parts, pCloth table 0xBFCE1C, damping 0.8, Stretchy 0.05, gravity 20, 4 constraint passes, flag 0x100, no wind). Set up once by 0x5B0D30, run every tick by 0x5B0E30 -> 0x677FE0 (call at 0x5B0E40).
  Above 30 FPS he moved erratically with the per-term fixes, and also wrong (differently) without them; scaling Stretchy by dt^2 was not enough. Fix that looks right: run the routine with deltaTime 1, keep the part state (cParts +0x150..0x19C) only once per 30 FPS frame, and blend the drawn direction in the pose step (vec sub call at 0x679385: pos+0x15C minus anchor+0x70; a child's anchor is its parent's position).
- Pose step of 0x677FE0 (0x6790C0..0x6794CF): hang direction from part matrix +0xC, rotation toward pos - anchor, translation = anchor (0x40E46C).

## Merchant knife-hit sound repeat (2026-12-30)
The shop merchant (cEm18) dies in one knife hit, but the death sound (bank 8, cue 0x0E) was queued on ~9 consecutive frames - the blade stays overlapping the now-dead enemy and the hit dispatch re-fires every tick. The game's own "already hit" latch (`TEST [em+0x4B0],0x80; JNZ`) right above the call does not stop it. Fixed by throttling the hit at its dispatch site (MerchantHitThrottle in FrameRateFixes.cpp).
| address | name (estimate) | notes |
|---|---|---|
| bio4.exe+0x373b0 (0x4373b0) | WeaponHitDispatch | weapon-hit dispatcher; `CALL`s the hit handler at 0x4373d1; guard `TEST [ESI+0x4B0],0x80; JNZ skip` immediately before it |
| bio4.exe+0x2c570 (0x42c570) | HitHandler | applies the hit; the death sound (bank 8, cue 0x0E) is queued inside |
- The hit enemy object at the call site has [em]=vtable (0xb0e344 in the test), [em-4]=0: NO RTTI slot, so the class name can't be used to gate the throttle. Distinct from the cEm18 cloth vtable 0xB0EAC0 above (they share base entries at slots 1/2/3/6/7, differ at 0/4/5/8).
- All ~9 re-fires were on the already-dead enemy (hp_324=0, r_no_0_FC=0x03 = cEm::Routine0::Die); the killing blow is registered elsewhere.
- Fix: pattern `F6 86 B0 04 00 00 80 75 0B 6A 08 50 E8 ? ? ? ? 83 C4 08` (unique in bio4.exe) redirects that `CALL` to a naked stub (ECX=enemy, __thiscall) that lets the first hit of a swipe through and drops re-hits on the same enemy within (frameRate/30)*16 frames. Gated on bFixSoundRepeat. Verified: one clean death-sound play, the redundant hits logged as `[MHT] … DROP`.

## Stunned enemy kick choice (2026-12-28)
| address | name (estimate) | notes |
|---|---|---|
| 0x4610B0 | SetKick | registers the kick prompt; picks callback by em+0x4B0 bit 0x40000000 |
| 0x457390 / 0x457290 | forward / roundhouse kick callbacks | forward also sets player +0xFF = 1 (likely) |
| 0x457430 | em10ActEvtSetFS | suplex prompt |
| 0x476749 / 0x46C5E8 | set 0x40000000 from event 0x0200 / 0x0400 | hooked by StunKickEventFix |
| 0x45AD84 | clears em+0x4B0 bits every tick | mask 0xACC0C1A7 |

## Ganado routine table (2026-12-28)
Dispatcher `0x429050` (r0 == 1): table `0xBF29C8 + r1*8` = {first fn, second fn}; `0x429090` is an empty stub. r2 (+0xFE) is the step.

| r1 | handler | what | conf. |
|---|---|---|---|
| 21 | 0x464ec0 | attack | guess |
| 30 / 31 | 0x43e020 / 0x467df0 | lying / getting up | likely |
| 60 | 0x468100 | climb over obstacle | certain |
| 61 | 0x4682c0 | obstacle response, type unknown (probe result 4) | unknown |
| 63 | 0x4688a0 | obstacle response using em+0x6A4 window pointer (probe result 3) | guess: window |
| 67 | 0x46a070 | jump down (probe result 2, r3=1) | certain |

Other setters of 61-67 outside the chooser 0x453830: 0x42ea97/0x42ef52/0x42ef8b (67), 0x43be88/0x43c217/0x43c397 (67), 0x42eaa8 (60), 0x447624 (66).
| 68 | 0x46a7c0 | jump across a gap (R108 scaffolds); set at 0x4544d1; steps 0 start, 1 jump anim (event 0x0400 sets +0x4B0 |= 0x181000 = collision off, 0x0100 = landing check), 2-3 fall, 4-5 land | certain |

While +0x4B0 & 0x11000 the collision step call is skipped, so a hook on it does not see those ticks.

## Player gap jump (2026-12-28)
- 0x7654F0 (certain): player action r_no_1 = 0x13 (table 0xC184B8 indexed by +0xFD). Sub-step +0xFE 0 start, 1 airborne, 2 land. Timer +0x408 += dt; for 5 <= t < 15 pos.y += +0x7B4 * 0.1 per tick (unscaled; fixed by PlayerGapJumpFix). +0x7B4 = height difference between ledges (likely). Ganado counterpart 0x46A7C0 uses pow(0.1, dt) at 0x46A97C (not examined further).
| bio4.exe: `test [reg+28Bh],bit`/jz around call 0x40ADD0 (80 sites) | event bit sound checks | guarded by EventSoundRepeatFix | likely | run in every tick the bit is set |

## Del Lago harpoon stick aim (2026-12-28, from a [Boat] per-frame log)
- PadRead stick code (bio4.exe+0x566600..0x567000): while STA_PL_SPEAR_SET, stick ints at 0xC5F788/0xC5F78C are dead-zoned then multiplied by deltaTime (full tilt 63 / 31 / 15 at 30/60/120) (certain).
- bio4.exe+0x56697F loads the stick-direction radius 30.0 (0xC291BC); direction bits 0x10000-0x80000 need a longer vector, so none are set at 120 (certain). Fix: radius * deltaTime while the spear is out.
- Player boat state table 0xC2502C (indexed by pl+0xFF); 0x8FBEB0 = state 3 (likely). Gun aim 0x6875D0 / 0x687E10 did not run for pad input during the fight.
- Harpoon aim (bio4.exe+0x4EF9D5..0x4EFC50, pad path): stick |v|<=15 plus a direction bit takes a fixed per-tick step (31.875 on pl+0x550 m_Blend vertical; constants on pl+0x564 sideways). Scaled stick is <=15 at 120, so every push took it (certain). Fixed in HarpoonFix().
- Boat sway (bio4.exe+0x4EA33D..0x4EA373): per tick, phases +0x428/+0x430 += pi/10, pi/9 and amplitude vector +0x41C *= 0.96 (certain). Fixed in HarpoonFix().
- Harpoon aim code runs before STA_PL_SPEAR_SET is set for the frame (set at bio4.exe+0x4EFE2F etc.); do not gate hooks there on it. PadRead sees it set.
- bio4.exe+0x4ECCE0: pad harpoon aim spawns the red crosshair effect (id 0x35, spawn call +0x4ECD0A) every tick; mouse path uses +0x4EDBA0 (likely no spawn). Hooked to spawn once per 30 FPS step (confirmed in game: one crosshair).
- Effect pool: entries *0xC54A50, count *0xC54A54, stride 0xD0, +0x10 bit0 alive, +0x02 effect id, +0x30 3x4 matrix (refreshed on the 30 Hz step, drawn from), +0x60 position. Spawn 0x615B90 stores the new object at [ebp+0x18]. Confirmed by recording the Del Lago crosshair.
- Crosshair smoothing (NOT solved, left for later): writing the new position into the live effect's +0x60 and matrix translation (+0x3C/+0x4C/+0x5C) on the ticks between 30 Hz spawns still looked like 30 FPS in game. The draw code probably uses another copy; trace effect drawing next. Code removed; spawn-once-per-30FPS-step fix kept.
- Effect entry fields (SDK/esp.h, names estimated): +0x18 template, +0x1C parent, +0x27 bit1 position passed, +0x28 spawn arg, +0x2C random, +0x6C vector. Allocators 0x607E90 / 0x607D90 via 0x60B310.

## Del Lago crosshair access trace (2026-12-28, page-guard on the effect entry, patch crosshair-trace.patch)
- Corrects the 2026-12-28 note that the entry's matrix is what gets drawn: draw loop bio4.exe+0x208140 (thread 348) has no draw routine for type 0x10 and never reads the matrix (certain).
- Effect update loop bio4.exe+0x207FA0 and spawn run on the game thread (704); non-step ticks skip type 0x10 (certain).
- Entry update +0x20B370 -> per keyframe +0x20B180 -> +0x202EF0 (template byte +1 selects) reads the entry translation +0x3C/+0x4C/+0x5C and creates something else there: the entry is an emitter; the visible crosshair is likely that child (likely). Next: trace the child (output pointer is arg 0x24 of +0x202EF0).
- Failed: kill previous emitter each tick (copies piled up); run its update right after spawn (worse).

### Crosshair child object (2026-12-28, crosshair-child-trace.patch / .log)
- Emitter allocates it via bio4.exe+0x1E5DF0 (call at +0x202FD4); stride 0x168, type byte +0x15 = 0x40. Emits every 20-60 ticks at 120 FPS, not every 30 Hz step (certain).
- Game thread updates it every tick (loop returning to +0x23E6E3, code near +0x2069xx-0x206Bxx; +0x34.. looks like position, +0x40.. velocity) (likely).
- Render thread reads it every frame and builds a matrix at +0xC4..+0xF0 (stack +0x2EB3B0 -> +0x2ED922 -> +0x2E95FF) (certain).
- NOT confirmed that this child is the visible crosshair: the emit rate doesn't match its 30 FPS motion. Next: log child +0x34 against parent +0x60 per tick, or offset the child and look.

### Del Lago crosshair SOLVED (2026-12-28, user-confirmed smooth at 120 FPS)
- The crosshair effect entry (id 0x35) is an emitter. On its 30 Hz update it emits 5 sprite objects (center circle, 4 bars at +-15) via bio4.exe+0x20B243; allocator call +0x202FD4, object stride 0x168, position +0x34/+0x38 (screen coords) (certain).
- Fix (HarpoonSprite in FrameRateFixes.cpp): remember the spawned emitters, capture their sprites, set sprite pos = current aim + offset every tick. Id 0x35 also emits world-space water effects.

## Pistol laser sight dot (2026-12-28, fix user-confirmed in game at all frame rates)
- bio4.exe+0x33DB70: weapon laser sight update/draw (this = weapon object, +0x35C last end point; start 0xC75F98, end 0xC75FA8).
- bio4.exe+0x33CB60: dot; spawns a sprite every call (call +0x33CB7C -> +0x206BC0(0,0x50,0,&out,1)), position +0x34, size +0x74/+0x78, color +0x8C..+0x98. Fixed by LaserDotFix (hide previous sprite).

## Effect 30 Hz gate (2026-12-28, static reading; flames not yet traced)
- bio4.exe+0x207FA0: adds deltaTime to the float at 0xC54BC8 and sets a step flag each time it reaches 1.0 (30 Hz). On other ticks only effect entries of type 0x01, 0x42, 0x45 or *0xC02538 are updated (certain). So flame/sprite stepping at 30 Hz is likely this gate (not confirmed for any flame).
- Per-type update tables: 0xC02238 (types 0x00-0x3F; most = thunk 0x4098B3), 0xC020D8 (types 0x40-0x45).
- bio4.exe+0x5E5EB0: sprite particle update loop (call at +0x23E6DE); own 30 Hz accumulator 0xC543E0 (float, += *(PTR_0xC05F3C+0x70), wraps at >=1.0); every tick only for +0x20 & 0x1000000 or +0xFB == 8. Manager *0xC53660, pool +0xC5E0, count +0xC5E8, stride 0x168; per-sprite active byte +0x05 (bit0, &0xfc on kill), parent +0x24, kind +0x28, world-id +0x2C, size +0x64, width +0x74, height +0x78, check byte +0xFB (==0x08). base update +0x206A00, colour fade +0x202390 (certain).
  - [2026-12-31: was mis-recorded as 0x1E5EB0, which is NOT a function - 0x5E5EB0 re-confirmed by decompilation. The old "age u16 +0xBA, life +0xB8" offsets are contradicted by the bolt-flame finding that there is NO per-sprite age field (life = the global 0xC543E0 timer); the old offsets are unverified / likely wrong.]
- Flames (type 0 effect entries emit them; forcing type 0 every tick stacked more flame layers). Test build "SpriteSmooth" interpolates pos/size/colour between steps; untested in game. Dropped by the user; test source removed, never committed.
- 2026-12-28 result: zeroing particle alpha (+0x98) hides all flame sprites (certain), but interpolating pos/size/rot/colour showed no visible change (user). Over 16 ticks at 120 FPS most sprites have constant pos/size/colour/+0xAC; only age advances. So the choppiness is likely the flipbook frame (likely; where the draw picks the frame from is not found). Next: find it in the draw path (+0x206D80) and crossfade frames.

## Crossbow bolt-flame "ball of light" (2026-12-31, castle Ganado crossbow; see re4-bolt-flame skill)
- Symptom: too-big flame on the LOADED bolt after a reload (before firing). First bolt fine; reloaded bolt wrong; fired projectile fine; next loaded bolt wrong. STATE-REUSE on the model-attachment sprite re-init, NOT a rate bug.
- Confirmed: size is set ONCE at allocation by the spawner (sprite+0x64), NOT animated per frame. The animated-sprite vtable[1] (Update) 0x40a02e is only a self-kill gate (thunk 0x5e6de0 -> FUN_005e5e80); it does NOT write size. So the fix target is the crossbow bolt-load / re-init (a cObjBow / cObjAdaBow method), NOT a per-frame 30 Hz gate on the sprite Update.
- Confirmed vtable 0x00b15948 (all animated sprites): [0]=0x403215 ctor, [1]=0x40a02e Update (self-kill gate), [2]=0x4078f1, [3]=0x4098c2 dtor, [5]=0x40490fdb (PI), [6]=0xbe9eec, [7]=0x40b8bb.
- Allocator: thunk 0x40571D -> FUN_00606bc0 (EspEstSetSelect); 28 call sites (~20 spawners). Two confirmed GLOBAL (not the crossbow): FUN_007a4000 (global DAT_00c784a0), FUN_009a7950 (global DAT_01279f34). Spawner shape: kill prior sprite -> EspEstSetSelect per slot -> set sprite+0x64 = base byte x DAT_00c1ad30.
- Crossbow classes exist in RTTI (371 identified): cObjBow, cObjAdaBow; effect family cEsp00-cEsp4f. The RTTI route to the crossbow vtable is a dead-end (stripped binary, non-standard layout) - see skill.
- NOT confirmed: which sprite kind is the bolt flame (leading candidate: kinds 0x023a/0x023e/0x0240/0x0243, parents 0x066f7a7c/0x066fb460/0x066fb83c/0x066fbc18, sizes 70->516); the crossbow bolt-load method itself; the exact stale field reused on recycle.
- bFixBoltFlame was a STUB (Settings, default true, no code branches on it). bTraceBoltFlame = the BoltFlameTraceThread diagnostic.
- **FIX IMPLEMENTED (2027-01-01, TESTED IN GAME — FAILED):** `BoltFlameFixThread` watchdog in `dllmain/FrameRateFixes.cpp`. 7 approaches tested in-game, orb persisted in EVERY case: (1) global cLight pool kind=221 disabled; (2) sprite vt=0x00b164ac zeroed; (3) flame sprite family killed/clamped; (4) Zealot cLightInfo Radius_70 clamped to 200; (5) Zealot cLightInfo Size clamped to 100; (6) Zealot cLightInfo pLight_30[8] array — all disabled (enable=0, kind=0); (7) Zealot cModelState m_LightPow_C (constant 1.000). **TOP REMAINING SUSPECT: the crossbow weapon object (cObjAdaBow/Wep50) is a SEPARATE model from the Zealot — its OWN cLightInfo/cModelState have NOT been inspected.** Also: post-process bloom pass, or material/emissive on the flame part. Full elimination list + next steps: see re4-bolt-flame skill.
- Identity: the crossbow is wielded by a **Zealot: cEm1A, enemy type 7** (in-game Em Manager: flags `2002077`, routine `01 21 03 00`, **37 parts**). Enemy type is `em->type_101` (offset 0x101) — NOT offset 0x2 (returns 0xb1/0xb2). Enemy pool: `cEmMgr* EmMgrPtr()` (Game.h); valid in-thread (count=75, 4179 Zealot log lines confirmed). The crossbow is `cObjAdaBow` (Wep50, cObjWep-derived) — NOT in the cEmMgr enemy pool (it's a separate model/object).
- cModelState (at model+0x30C, from model.h): m_Flag_0, m_LightFlag_4, m_LightNo_8, m_LightPow_C. Zealot's m_LightPow_C is constant 1.000 (not the driver).

### Update 2027-01-02 (light-driven, not sprite; still UNFIXED — crash on build 101, halted)
- **Orb is a pool light, not a sprite.** All active sprites zeroed (size fields -> 0, build 95/99): candles vanished but orb + bolt flame persisted. Flame family kinds 0x1f/0x2a/0x2b/0x35 killed/clamped, EspEst kind 0x50 suppressed (caller 0x7a47c5bf, heap weapon code), kind 0x3 from FUN_005ff810. Active-bit kill (+4 & 1) does NOT hide sprites — render gate is elsewhere.
- **Orb light signature (confirmed, ESP + logs):** pool light `type=2 (Type_D +0xD), enableMask=87 (+0xF), radius=3000.0 (+0x1C), intensity=70.0 (+0x24), Id=0 (+0xE), kind=0, parentType=0`. Intensity flickers 0..70 per frame (weapon .rel update sets it after LightMove/LightAttach clamps). Same lights exist at 30 FPS with NO orb — the driver is FPS-dependent, not count.
- **Weapon EM confirmed:** Zealot `+0x610` -> **cEmWep** (RTTI `?AVcEmWep@@`, vtable 0x00b14ef4, id=82 at +0x100, type=0 at +0x101) — the crossbow itself, not the bolt. Its own cLightInfo (model+0x164): mask=0x2, Size=2000, Radius=4000, all 8 pLight enable=0 — dead, like every model.
- **Light pipeline (all confirmed, Ghidra):** LightMgr static 0x00c05b88 (array +4, count +8 = 100, blockSize +0xC = 0x1d4). Move dispatcher FUN_00650210 (steal **15** bytes — 14 splits `test eax,eax` and crashes even as passthrough; table at LightMgr+0x18 indexed by Id_E). Attachment pass FUN_006cb220 -> FUN_006cacd0 (attach-record entry, stride 0xd4 ring at DAT_00c693a8/0x00c693b4) -> render-record builder FUN_006c7580. Render-record color scale comes from the **model's cLightInfo Size Vec at +0x1C8/+0x1CC/+0x1D0** (cLightInfo+0x64), NOT the light's intensity/Col_20. Light+0x90 byte also feeds the color math.
- **Failed fixes (2027-01-02):** dedup/clamp intensity, radius->500, Col_20 dim, +0x90 zero, model Size clamp in RenderRecord, AttachRecord skip, sprite zeroing — orb persisted in all. **Crash:** killing `(0,0,0)` uninitialized pool lights in BoltFlameLightDedup crashes on scene load (build 81 and 101) — guard `pos != (0,0,0)` (applied, untested). AttachRecord hook itself unproven (build 100 crashed on the (0,0,0) kill, not necessarily the hook).
- **Spawn attempt (removed):** EM_LIST clone (0x20 bytes, live entry be_flag=0x6, id=26, type=7, set=0, flag=0x04440020, hp=1000, room=521, guard=10, s_pos = 1/10 world scale) into a free slot does NOT spawn mid-game or on room reload — the ESL spawner is .rel code. Do not retry via EM_LIST injection.

## Animation transition blend (2026-12-29)
- 0x65F070 (thunk 0x409895, callers 0x662D61 / 0x663208): decrements MOTION_INFO+0xC5 (0x65F0BC) once per call, blends each part's hokan_mat toward the new pose by (C4-C5)/C4 (stored at 0x65F0F0), writes the result back to hokan_mat. Tick-bound; MotionBlendFix steps it at 30 FPS with fractional shares.

### Hiding place lids (Ashley's garbage bins), 2026-12-29
- 0x6B8370 SceAtDataSet_hide(areaId, task) (certain, from its error string); area type 0x12, task at +0x8C, update 0x6B3DE0 (timer is dt-aware).
- Lid scripts, likely: 0x8AD2E0 and 0x8B6930 step the angle per tick (fixed by HideLidFix); 0x8203D0 already uses deltaTime.
- Confirmed in game by the user (2026-12-29, bin lid at 120 FPS); which room uses which script is unknown.

### Ashley climbing into / out of a hiding place, 2026-12-29
- 0x759470 (likely cSubChar hide routine, switch +0xFE): state 0xB per-tick sideways step +0x564 (timer +0x570), state 0xF per-tick forward step 200/(frames-3) (timer +0x56C, set via 0x4269E0 = n + 1 - dt). Fixed by AshleyHideMoveFix; confirmed in game by the user (bin, 120 FPS); other hiding spots not tried.

## Window racks (cEmRack, pushed bookcases)

See dllmain/SDK/emRack.h. 0x5D4120 (hit shake) is timed by dt but re-rolls its jitter every other tick; 0x5D3FA0 (topple) adds speed and 0.01 per tick. Both fixed by RackFix in FrameRateFixes.cpp (certain from disassembly; user confirmed in game at 120 FPS).

## Del Lago thrown harpoon (2026-12-29)
- Spawn bio4.exe+0x4EC820 -> +0x325D70 (object id 0x1B, only caller), stored at pl+0x560. Throw +0x4ECD30 -> +0x324DF0 (velocity at +0x370, speed 2000/tick, routine 1.5) (certain).
- State table 0xC17554 (by +0xFD): 0 idle 0x723DA0, 1 sink 0x723E20, 2 delete 0x723FB0, 3 stuck 0x7250F0, 4 loose physics 0x723FF0, 5 flight 0x725980 (certain).
- Flight: vel.y -= 15 and pos += vel every tick; its timers +0x330/+0x334 already use deltaTime. Fixed in HarpoonFix() (bFixMovingGeometrySpeed).
- State 4 (0x723FF0) has per-tick gravity (10) too; not examined or changed.

## Falling (kicked) door and room R201 scripts (2026-12-29)
| address | estimated name | what it does | conf. |
|---|---|---|---|
| 0x5CB190 | cEmDoor knock-down routine | state +0xFE: fall (0x5CB3A3, +0x414 speed gains 1 deg/tick, added to ang x), land, shake. Fixed by DoorFallFix | certain (code; user confirmed in game) |
| 0x898660 | R201 room setup | from room table 0xC0F8E0 (stage 2, +4 of entry 1); tables are filled at run time by code around 0x8AAA70 | likely |
| 0x896920 | R201 gate (object 0x53) rise/fall | already dt-scaled | likely |
| 0x6BF540 / 0x6BEE90 | generic falling object animation / its registration | dt-scaled | likely |

## Light flicker (torches), 2026-12-29
- Per-light move: 0x650210 calls table [LightMgr+0x18][Id_E] (functions listed at 0xC05888). certain
- 0x651290 (Id 1): random colour jitter, amplitude +0x7C, new value every tick. certain (static)
- 0x651700 (Id 5) and 0x6F6EB0 (effect): 0x70DFF0 reads next byte of a flicker table every tick. certain (static)
- Fix: LightFlickerFix() in FrameRateFixes.cpp (branch 120hz-light-flicker). User-verified in game in R201 (F10 capture: same flicker rate and period at 120 and 30).
