# re4_tweaks (fork): 120 FPS work

dinput8.dll mod for RE4 UHD. 32-bit MSVC C++, built on Linux with cl.exe under Wine (not clang-cl). PRs: `--repo Desmondchaser27/re4_tweaks --base master`, never upstream.

## Build
- `linux-env/re4_build/build.sh` is the only automated check (no tests). A clean build does NOT mean the fix works.
- **Test the fix in-game BEFORE opening a PR.** A clean build + log output is not verification — open the PR only after the behavior is confirmed in game (and say so in the PR body). Never open a PR marked "untested in game"; close/hold it until it's tested.
- To try in game (game closed): `RE4_GAME_DIR="/mnt/Gaming/Games/steamapps/common/Resident Evil 4/Bin32" linux-env/re4_build/build.sh --deploy`.
- Always full rebuild (no header dep tracking). If the last file stalls, rerun ninja in `linux-env/re4_build`.
- Never pipe the build to `head`/`tail` (can kill Wine); log to a file and grep `error`.
- Logs: `Bin32/dinput8.log`; `VerboseLog = true` in `Bin32/dinput8.ini` adds `[StateTrace]`/`[SeTrace]`. Game config: `/mnt/Gaming/Games/steamapps/compatdata/254700/pfx/drive_c/users/steamuser/Documents/My Games/Capcom/RE4/config.ini`.

## Layout
- `dllmain/`: `FrameRateFixes.cpp` (fixes), `DisplayTweaks.cpp` (framelimiter), `Game.cpp` (FPS override, F8), `Misc.cpp` (FPS check), `Settings.*`, `cfgMenu.cpp`, `GameFlags.h`, `SDK/` (game classes; `deltaTime_70` = 30/fps). Also `settings/settings.ini`.
- `linux-env/re4_scan/`: `FUNCTIONS.md` (names/offsets), `STRATEGIES.md` (methods and failures), `TRANSFORMS.md` (movement functions), `bio4.asm`. `linux-env/re4_build/120fps-audit.md`.

## Rules
- Hooks: `hook::pattern` + `injector`; bio4.exe 1.0.6/1.1.0. 120 FPS is a fixed step: branch on `GetGameVariableFrameRate() >= 120`, keep 30/60 working.
- Minimal diffs; mention unrelated problems, don't fix them.
- Grep before reading; read ranges of large files. Skip `external/`, `includes/*.hpp`, `dist/`.

## SDK and notes
- Before a fix, search `dllmain/SDK/` and `FUNCTIONS.md`. Extend existing classes (grep name, vtable, ctor, size); define classes only in `SDK/`, grouping large families in subfolders.
- After each fix, fold in what you learned: new `.h` classes and the offset fields/pointers you confirmed (hex-offset names, function when known). The SDK is the persistent record of confirmed findings — class names, offsets, vtables, RTTI — so we build on it instead of re-decompiling RTTI or re-identifying things in Ghidra every time.
- Record every finding in `FUNCTIONS.md` first, then SDK headers, marking unconfirmed names as estimates. Update the other notes too. SDK and notes updates go in the same PR as the fix that needs them.
- Classes: true base class, fields suffixed with hex offset (`pos_94`), gaps `uint8_t emunk_XXX[n]`, `assert_size`, comment vtable/ctor/dtor addresses (vtable slot 0 = destructor thunk). Comment unknown fields with a guess and confidence.
- Addresses in SDK comments: `bio4.exe+0x<absolute-0x400000>` plus what it is; heap addresses stay absolute, marked run-specific.

## Debug
- Crash on launch: check `dinput8.log`; confirm bio4.exe 1.0.6/1.1.0; isolate with `FrameRateOverride = 30`.
- Stable settings: `UseVulkanRenderer = false`, `DisableVsync = false`, `VerboseLog = false` (avoids trace conflicts), `FrameRateOverride = 120` for the 120 FPS work.
