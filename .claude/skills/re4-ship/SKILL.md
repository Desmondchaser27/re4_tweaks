---
name: re4-ship
description: Record RE4 findings (FUNCTIONS.md, dllmain/SDK) and commit or open PRs for re4_tweaks. Use after an investigation or fix, or when the user asks to commit, push or PR.
---
All paths are under `~/Documents/GitHub/re4_tweaks`.

## Record
1. `linux-env/re4_scan/FUNCTIONS.md`: address, estimated name, role, confidence, evidence. Grep it; it is large.
2. `dllmain/SDK/`: grep name, vtable, ctor, size first; extend existing classes.
3. `STRATEGIES.md` / `TRANSFORMS.md` if methods or movement functions changed.

SDK style: true base class; hex-offset field suffixes (`pos_94`); gaps `uint8_t emunk_XXX[n]`; `assert_size`; comment vtable/ctor/dtor (slot 0 = destructor thunk).
Addresses: `bio4.exe+0x<absolute-0x400000>` plus what it is; heap addresses absolute, marked run-specific.

## PR (only when asked)
- Always `gh pr create --repo Desmondchaser27/re4_tweaks --base master`; never upstream.
- `120hz-support` holds debug code: branch in a fresh worktree and carry over only the finished fix, no traces.
```bash
cd ~/Documents/GitHub/re4_tweaks && git fetch -q origin && git worktree add <scratchpad>/wt -b <branch> origin/master
```
- SDK and notes updates go in the same PR as the fix. After the user merges: `git fetch -q origin master:master`.
