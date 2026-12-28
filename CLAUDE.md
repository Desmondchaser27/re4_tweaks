# re4_tweaks (fork) — 120 FPS work

Fork of nipkownix/re4_tweaks (dinput8.dll mod for RE4 2007 Ultimate HD). Branch: `120hz-support`. Windows-only C++ (MSVC, 32-bit); we build on Linux with cl.exe under Wine.

## Build and deploy (do not rebuild by hand)
- Build and deploy: `RE4_GAME_DIR="/mnt/Gaming/Games/steamapps/common/Resident Evil 4/Bin32" linux-env/re4_build/build.sh --deploy` (full clean rebuild; never incremental ninja: no header dependency tracking, stale objects crash the game). It refuses to deploy while the game runs.
- Output: `linux-env/re4_build/dinput8.dll`. Backups of earlier DLLs are in `linux-env/re4_build/saved/`.
- If a build stalls on the last file (GameFlags.cpp under Wine): rerun ninja in `linux-env/re4_build`; `rebuild.sh` retries on its own.
- Log: `Bin32/dinput8.log`. Game config.ini: `/mnt/Gaming/Games/steamapps/compatdata/254700/pfx/drive_c/users/steamuser/Documents/My Games/Capcom/RE4/config.ini`.
- clang-cl does not work here (MSVC-only naked functions / `_asm`).

## Where things are (read these, not everything)
- Frame rate: `dllmain/DisplayTweaks.cpp` (Framelimiter_Hook), `dllmain/FrameRateFixes.cpp` (per-feature fixes, menu input repeat, SE trace), `dllmain/Misc.cpp` (FPS check), `dllmain/Game.cpp` (`ApplyFrameRateOverride`, F8 hotkey).
- Settings: `dllmain/Settings.h/.cpp`, `settings/settings.ini`, menu UI `dllmain/cfgMenu.cpp`.
- Game structs: `dllmain/SDK/*.h` (e.g. `global.h`: `deltaTime_70` = 30/fps). Flags: `dllmain/GameFlags.h`.
- Notes: `linux-env/re4_build/120fps-audit.md`; reverse-engineering notes and estimated function/class names: `linux-env/re4_scan/FUNCTIONS.md` (update it whenever a function, object or offset is identified).
- Methods and tools for finding tick-bound behavior: `linux-env/re4_scan/STRATEGIES.md` (add every new strategy, and what it could not find); map of movement/slide/rotation functions by behavior class: `linux-env/re4_scan/TRANSFORMS.md` (add a row whenever one is identified).

## Conventions
- Hooks use byte patterns (`hook::pattern`) plus `injector::MakeInline` / `InjectHook`; game address are for bio4.exe 1.0.6/1.1.0.
- 120 FPS is a fixed timestep (like 30/60); code branches on `GetGameVariableFrameRate() >= 120`. Do not break 30/60 paths.
- `VerboseLog = true` in `Bin32/dinput8.ini` enables `[StateTrace]` and `[SeTrace]` debug lines.

## Scope and checks
- Change only what the task needs: no reformatting or unrelated comments. Mention unrelated bugs or refactors in a sentence instead of fixing them.
- There is no test suite or typecheck. The check is a build: `linux-env/re4_build/build.sh` (add `--deploy` only to try it in game). Say when something has not been tried in game.
- PRs go to `--repo Desmondchaser27/re4_tweaks --base master`, never upstream.

## Token/context hygiene
- Don't read `external/**`, `includes/*.hpp`, `dist/`, or full large files (`cfgMenu.cpp`, `Settings.cpp`, `GameFlags.cpp`, `FrameRateFixes.cpp`, `DisplayTweaks.cpp`): grep first, then read the range you need, including enough around a hook to understand it.
- Keep terminal output short (`git diff --stat` before a full diff, `grep -m` on big files). Never pipe the build through `head`/`tail` (a closed pipe can kill Wine): redirect it to a log file and grep that for `error`.
- A disassembly of bio4.exe is cached at `linux-env/re4_scan/bio4.asm` (regenerate with `llvm-objdump -d --no-show-raw-insn`); grep it, never cat it.

## Game class definitions (rules)
- re4_tweaks defines the game's classes and structs in `dllmain/SDK/*.h` (e.g. `cCoord.h`, `model.h` = cModel/cParts, `em.h` = cEm, `obj.h` = cObj, `player.h`, `puzzle.h`). All new definitions go there. Never create class definitions anywhere else (not in the `.cpp` of a feature, not in `linux-env`).
- Do not recreate work. Before writing a class, grep `dllmain/SDK` for the class name, its vtable address, its constructor address and its size. If it exists, extend it (name fields, add missing members, fix `assert_size`); a new class is only for a class the SDK does not define.
- Organise with directories when a family of classes grows: group by area under `dllmain/SDK/` (for example `SDK/obj/` for object classes, `SDK/puzzle/`), one header per class or small family, and include them with `#include "SDK/<dir>/<name>.h"` from `Game.h` or the file that needs them. Keep existing flat files where they are unless asked to move them.
- Follow the SDK conventions: `class`/`struct` with `public:` fields, field names end with the hex offset (`pos_94`, `m_StatusFlag_3CC`), unknown gaps are `uint8_t emunk_XXX[n]`, end each class with `assert_size(Class, 0xSIZE)`, derive from the true base class (`cCoord` -> `cParts`/`cModel` -> `cObj`/`cEm`).
- Each class should map to the real game class: record in a comment its vtable address, constructor and destructor addresses (found by searching the disassembly for `movl $vtable, (%reg)`; the vtable's slot 0 is the destructor thunk). Mark fields that are not confirmed as such.
- Estimated names and confidence go into `linux-env/re4_scan/FUNCTIONS.md` first; SDK headers then record them too, marked as estimates (see below). Debug work stays on the local `120hz-support` branch.

## Consult and extend the SDK
- Before starting any new fix, search `dllmain/SDK/` (and `linux-env/re4_scan/FUNCTIONS.md`) for related classes, functions, addresses and notes (for example `scriptTask.h` for scripted scene tasks and the wait primitive, `etcObj.h` for the Etc object factory) and reuse what is known.
- Record everything found (functions, objects, argument blocks, flags, tables, not only classes) in the SDK headers, marking unconfirmed names as estimates. SDK additions go in their own PR to Desmondchaser27/re4_tweaks, separate from fix PRs.
- Learn objects by laying out the struct/class in the SDK header: named fields and pointers at their hex offsets, and for unknown ones a comment above saying what we think they are (and how sure we are).

## Address notation in SDK comments
Write addresses as `bio4.exe+0x<offset>` (offset = absolute address - 0x400000) and say what each is (function, thunk, vtable, global struct, constant). Heap addresses seen in one run stay absolute and are marked run-specific.
