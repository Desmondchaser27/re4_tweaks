# 120 FPS audit of re4_tweaks frame rate fixes (static read of source, NOT yet tested in-game)

## Already patched for 120 (confirmed or built)
- Framelimiter (DisplayTweaks.cpp)             : fixed timestep at >=120 (built, 120 confirmed via MangoHud)
- FPS validation (Misc.cpp)                    : allows 120
- Menu input hold-to-repeat (FrameRateFixes.cpp): 120 uses the 60 path, delays doubled (main menu confirmed)

## Scale with deltaTime_70 (30/fps) -> expected to work at 120 unchanged, needs a play test
- FixFallingItemsSpeed, FixCompartmentsOpeningSpeed, FixMovingGeometrySpeed (FrameRateFixes.cpp):
  multiply/divide by deltaTime_70, or "timer -= deltaTime" counters; frame intervals use round(fps/30) (=4 at 120)
- FixTurningSpeed (ControllerTweaks.cpp, FrameRateFixes.cpp)       : deltaTime * turn speed
- FixQTE (QTEFixes.cpp)                                            : mashSpeed /= deltaTime; (int)(1/deltaTime) additions
- FixAshleyBustPhysics, Mercenaries timer fix                      : deltaTime based
- Mouse aim (KeyboardMouseTweaks.cpp, MouseTurning.cpp, CameraTweaks.cpp): divide/multiply by deltaTime
- Sofdec movie timers                                              : deltaTime based

## Uncertain / needs verification at 120
- MotionFixes.cpp: in-between motion sampling written "at 60fps (and above?)"; steps 3-5 pose motions flagged 0x4000
  at whole frames. Speed is 0.25 at 120. Watch rifle/bowgun reloads and fires, Plaga parasite.
- FrameRateFixes.cpp ~line 891: comment says deltaTime was applied twice to match 240fps; check that spot.
- FrameRateFixes.cpp ~line 1380: int newNum = CurrentFrameRate() (integer, check what it drives).
- EnableFastMath, MultithreadFix, PrecacheModels: not frame-rate dependent.
- ReplaceFramelimiter: REQUIRED for 120 (the vanilla limiter only does 30/60).
- UseDynamicFrametime: leave OFF for 120 (fixed step matches the game's design).

## Not yet looked at in the game binary
- Other getter callers at 0x654869/0x6548B2 (main loop), 0x743D9C/0x745187 (options UI), 0x745627/0x745638 (fps table loop)
- Tick-step byte 0xC56DF0 (timers decrement by it each frame)
