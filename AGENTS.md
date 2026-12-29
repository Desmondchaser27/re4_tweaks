# re4_tweaks (fork): 120 FPS work

## Build

- `linux-env/re4_build/build.sh` is the only check (no tests). Say if not tried in game.
- To try in game: `RE4_GAME_DIR="/mnt/Gaming/Games/steamapps/common/Resident Evil 4/Bin32" linux-env/re4_build/build.sh --deploy` (game closed).
- Always full rebuild (no header dependency tracking). If the last file stalls, rerun ninja in `linux-env/re4_build`.
- Never pipe the build to `head`/`tail` (can kill Wine); log to a file and grep `error`.
- Logs: `Bin32/dinput8.log`; `VerboseLog = true` in `Bin32/dinput8.ini` adds `[StateTrace]`/`[SeTrace]`. Game config: `/mnt/Gaming/Games/steamapps/compatdata/254700/pfx/drive_c/users/steamuser/Documents/My Games/Capcom/RE4/config.ini`.

## Layout

- `dllmain/`: `FrameRateFixes.cpp` (fixes), `DisplayTweaks.cpp` (framelimiter), `Game.cpp` (FPS override, F8), `Misc.cpp` (FPS check), `Settings.*`, `cfgMenu.cpp`, `GameFlags.h`, `SDK/` (game classes; `deltaTime_70` = 30/fps). Also `settings/settings.ini`.
- `linux-env/re4_scan/`: `FUNCTIONS.md` (names/offsets), `STRATEGIES.md` (methods and failures), `TRANSFORMS.md` (movement functions), `bio4.asm`. `linux-env/re4_build/120fps-audit.md`.

## Rules

- Hooks: `hook::pattern` + `injector`; bio4.exe 1.0.6/1.1.0. 120 FPS is a fixed step: branch on `GetGameVariableFrameRate() >= 120`, keep 30/60 working.
- Minimal diffs; mention unrelated problems, don't fix them.
- Grep before reading; read ranges of large files. Skip `external/`, `includes/*.hpp`, `dist/`. Keep output short.
- PRs: `--repo Desmondchaser27/re4_tweaks --base master`, never upstream.

## SDK and notes

- Before a fix, search `dllmain/SDK/` and `FUNCTIONS.md`. Extend existing classes (grep name, vtable, ctor, size); define classes only in `SDK/`, grouping large families in subfolders.
- Record every finding in `FUNCTIONS.md` first, then SDK headers, marking unconfirmed names as estimates. Update the other notes too. SDK and notes updates go in the same PR as the fix that needs them.
- Classes: true base class, fields suffixed with hex offset (`pos_94`), gaps `uint8_t emunk_XXX[n]`, `assert_size`, comment vtable/ctor/dtor addresses (vtable slot 0 = destructor thunk). Comment unknown fields with a guess and confidence.
- Addresses in SDK comments: `bio4.exe+0x<absolute-0x400000>` plus what it is; heap addresses stay absolute, marked run-specific.

## Project Structure

The project follows these conventions:
- Source code in `dllmain/` directory
- Build scripts in `linux-env/re4_build/`
- Documentation in `docs/` directory  
- Scanning tools in `linux-env/re4_scan/`

## Development Environment

- Uses Wine environment for building under Linux
- Build system uses MSVC compiler via Wine
- Requires specific version of bio4.exe (1.0.6/1.1.0)
- Depends on DirectX 9 and Windows API hooks

## Troubleshooting

When the game crashes during launch:
1. Check `dinput8.log` for initialization errors  
2. Verify `UseVulkanRenderer = false` in config
3. Ensure correct game version (1.0.6/1.1.0)
4. Test with `FrameRateOverride = 30` to isolate frame rate issues
5. Check Wine/Proton compatibility

## Configuration Settings

Key settings that affect stability:
- `UseVulkanRenderer = false` (recommended for stability)  
- `DisableVsync = false`
- `VerboseLog = false` (to prevent trace conflicts)
- `FrameRateOverride = 120` (for 120 FPS fixes)
