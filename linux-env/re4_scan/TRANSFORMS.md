# Transformation (movement / slide / rotation) functions in bio4.exe

Living map. Behavior classes first, then every function we know. Many functions share a pattern, so a pattern found once may cover several places.

## Behavior classes
| class | what it does | tick-bound at 120? | fix style |
|---|---|---|---|
| A: step per tick | `field = field +/- constant` every tick (pos +0x94..0x9C, angle +0xA0..0xA8) | yes | scale the constant by dt (point the operand at a variable) |
| B: counter-ended | step runs until a tick counter reaches N | yes (both step and counter) | scale step, advance counter once per 1/dt ticks |
| C: per-tick decay | `x *= k` or `x += (target-x)*k` every tick | yes | use k^dt (pow) or apply once per 1/dt ticks |
| D: dt-scaled | uses `deltaTime_70` (flds 0x70(global)) in the update | no (correct) | none |
| E: motion frame advance | cModel motion `frame += speed` via 0x662920 | no (0.25 frame/tick at 120) | none, but window events fire on repeated ticks (AnimEventRepeatFix) |
| F: immediate in code | small constant in an instruction (e.g. `addl $4`) | yes | rewrite the immediate each tick |
| G: physics step | velocity/gravity with collision | depends | unknown |

## Known functions
| address | name (estimated) | class | notes | fixed? |
|---|---|---|---|---|
| 0x8CDF70 / 0x99AC50 | InsigniaPuzzle_SlideDoorUpdate (two copies) | B | -22.2222 on pos.x of 4 parts for 91 ticks; constant at 0xB2D288; state block ptr 0xC798CC | yes (PR #14) |
| 0x8CE700 / 0x99B1F0 | InsigniaPuzzle_OrbRotateUpdate (two copies) | F | `addl $4, 4(%ebx)` angle, cap 90 deg | yes (PR #14) |
| 0x5CAC38 area (0x5C4F80-0x5CC400) | door swing routines | A/C/F | pi/7 and pi/6 step, ease, timers | yes (DoorSpeedFix) |
| thrown item spin | ThrownSpin | A | | yes (ThrownSpinFix) |
| 0x606D80 | EffectObjectUpdate | D | effects tick at 30 Hz correctly | n/a |
| 0x662920 | cModel motion update | E | | n/a (events: AnimEventRepeatFix) |
| 0x668A30 | effect/particle update (class family vtable 0xB1BC28) | C+D | RGBA fade `*=` per tick at +0x360..0x36C, age at +0x38A, pos += dt*vel (+0x130) | no, not examined further |
| 0x8CD7F0, 0x8CE510 (and 0x8CCBA0, 0x8CDC70, 0x8CE220, 0x8CE3A0, 0x8CF310, 0x8CF350) | InsigniaPuzzle_* controller parts | A | same state block 0xC798CC/0xC798D4; 0x8CD7F0 adds to angle +0xA8 (const 0xB0D9F8), 0x8CE510 adds 10 to pos.y (0xB0D828) once at init; each ran once in the well census, so they are puzzle setup, not the well | not examined |
| 0x65CD90 | cCoord::matUpdate | n/a | vtable 0xB1B5C4 slot 3 | n/a |
| enemy routines | slope tilt, corpse sink, turn speed | A/C | see FUNCTIONS.md and the enemy fixes | yes |
| well lid fall | animation object 0x63E67F0 | D/E | time-correct; only a possible bounce/pose-sampling difference reported | no fix needed so far |

## Candidate list (static scan)
`census_targets_wells.txt` has the 121 functions that do `field +/-= constant` on a position or angle field (class A candidates). Of ~130 found, the puzzle
functions are two of them; most others are not yet looked at. Next step: for each, record what object it moves, when it runs, and add a row above.

## Per-scene catalog (room id from the [Room] log line)
| room | scene/interaction | functions | status |
|---|---|---|---|
| 0x0105 (stage 1, room 5), Chief's House | insignia puzzle: orb turn + sliding door | 0x8CDF70/0x8CE700 (+ copies 0x99AC50/0x99B1F0), controller 0x8CD7F0..0x8CF350 | fixed (PR #14), other parts not examined |
| 0x0105 | well lid (shoot the board) | animation object 0x63E67F0 (id 0x2B, class 0xB251F4, ctor 0x73E230, move 0x73E430; empty state handlers), 45-frame keyframe animation started by the shot | OPEN (visual): user still sees the lid fall too fast at 120 FPS, with fewer poses and no bounce, although total time matches (clock, fields, parts, effects all time-correct, 1.5 s). Suspect pose sampling/blending between keyframes. Next tool: log the lid's draw matrix per drawn frame at both rates. Revisit when other work is done |

| 0x0105 | well lid (part 0x62914D0 of 0x63AEC6C) | ang z written per tick by a scripted task (coroutine thread): 1,3,6,10,15,21,28,36 deg then bounce 35.5,34,35.5,39.5 | class A/B (tick table) | OPEN: tick-bound, 12 ticks at any rate; writer task not yet found |

| Well lid, Chief's House (fn 0x8CD7F0) | scripted task, step + wait(1) | class A per tick, tick-bound | FIXED: waits redirected to 1/dt ticks + angle lerp (PR #15) |
| Well lid bounce, Farm (fn 0x8C9370) | scripted task, step + wait(1) after a dt-scaled fall | class A per tick | FIXED, same hook (PR #15) |
