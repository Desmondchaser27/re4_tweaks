# bio4.exe per-tick scan

Functions: 23651  |  with per-tick sites: 384  |  already read deltaTime: 108  |  covered by existing fixes: 70  |  **open candidates: 245**

Sites by kind: counter-dec 126, smooth 231, step 355


## Open candidates by code region (64 KB blocks)

| region | functions | sites |
|---|---|---|
| 0x410000 | 2 | 2 |
| 0x420000 | 8 | 9 |
| 0x430000 | 3 | 12 |
| 0x480000 | 4 | 15 |
| 0x490000 | 4 | 10 |
| 0x4a0000 | 3 | 7 |
| 0x4c0000 | 5 | 7 |
| 0x4d0000 | 2 | 2 |
| 0x4e0000 | 2 | 3 |
| 0x510000 | 1 | 1 |
| 0x520000 | 1 | 3 |
| 0x560000 | 5 | 8 |
| 0x570000 | 1 | 1 |
| 0x580000 | 2 | 2 |
| 0x590000 | 5 | 5 |
| 0x5a0000 | 1 | 1 |
| 0x5d0000 | 2 | 2 |
| 0x5e0000 | 2 | 2 |
| 0x5f0000 | 5 | 5 |
| 0x610000 | 1 | 1 |
| 0x640000 | 3 | 13 |
| 0x650000 | 1 | 1 |
| 0x660000 | 3 | 6 |
| 0x670000 | 1 | 2 |
| 0x680000 | 3 | 36 |
| 0x6a0000 | 2 | 2 |
| 0x6b0000 | 1 | 1 |
| 0x6d0000 | 5 | 15 |
| 0x6f0000 | 2 | 4 |
| 0x710000 | 2 | 4 |
| 0x720000 | 2 | 2 |
| 0x730000 | 5 | 5 |
| 0x740000 | 5 | 5 |
| 0x750000 | 5 | 6 |
| 0x760000 | 10 | 32 |
| 0x770000 | 3 | 4 |
| 0x780000 | 2 | 3 |
| 0x7a0000 | 13 | 27 |
| 0x7b0000 | 5 | 6 |
| 0x7c0000 | 3 | 5 |
| 0x7e0000 | 3 | 3 |
| 0x7f0000 | 2 | 2 |
| 0x810000 | 3 | 4 |
| 0x820000 | 3 | 5 |
| 0x830000 | 3 | 3 |
| 0x840000 | 3 | 5 |
| 0x850000 | 1 | 5 |
| 0x860000 | 1 | 1 |
| 0x870000 | 5 | 11 |
| 0x880000 | 9 | 15 |
| 0x890000 | 4 | 4 |
| 0x8a0000 | 3 | 7 |
| 0x8b0000 | 2 | 4 |
| 0x8c0000 | 5 | 7 |
| 0x8e0000 | 5 | 6 |
| 0x8f0000 | 7 | 12 |
| 0x900000 | 1 | 1 |
| 0x920000 | 1 | 1 |
| 0x960000 | 1 | 1 |
| 0x990000 | 7 | 11 |
| 0x9a0000 | 2 | 4 |
| 0x9b0000 | 8 | 11 |
| 0x9c0000 | 5 | 10 |
| 0x9d0000 | 6 | 6 |
| 0x9e0000 | 4 | 4 |
| 0xa00000 | 1 | 1 |
| 0xa10000 | 2 | 3 |
| 0xa30000 | 1 | 2 |
| 0xa40000 | 1 | 1 |
| 0xa60000 | 3 | 8 |
| 0xa70000 | 5 | 6 |
| 0xa80000 | 2 | 4 |
| 0xa90000 | 1 | 1 |

## Fields used as tick counters (all functions)

| field | kind | sites |
|---|---|---|
| +0x0 | dec | 26 |
| +0x4 | dec | 17 |
| +0x1 | dec | 6 |
| +0x170 | dec | 5 |
| +0x4bc | dec | 4 |
| +0x8 | dec | 4 |
| +0x90 | dec | 4 |
| +0x14 | dec | 3 |
| +0x74 | dec | 3 |
| +0x36 | dec | 3 |
| +0x410 | dec | 2 |
| +0x28 | dec | 2 |
| +0x6 | dec | 2 |
| +0x42 | dec | 2 |
| +0x428 | dec | 2 |
| +0x96 | dec | 2 |
| +0x268 | dec | 2 |
| +0x24 | dec | 2 |
| +0x3c | dec | 2 |
| +0x990 | dec | 2 |
| +0x7f3 | dec | 1 |
| +0x40c | dec | 1 |
| +0x418 | dec | 1 |
| +0x7d8 | dec | 1 |
| +0x4ac | dec | 1 |
| +0x1f0 | dec | 1 |
| +0x34 | dec | 1 |
| +0x78c | dec | 1 |
| +0x790 | dec | 1 |
| +0x424 | dec | 1 |
| +0xc5 | dec | 1 |
| +0x218 | dec | 1 |
| +0x2 | dec | 1 |
| +0x338 | dec | 1 |
| +0x390 | dec | 1 |
| +0x160 | dec | 1 |
| +0xa | dec | 1 |
| +0x578 | dec | 1 |
| +0x261 | dec | 1 |
| +0x44 | dec | 1 |

## Constants added to or multiplied into object fields

| kind | op | constant | sites in open functions |
|---|---|---|---|
| smooth | fmull | -1 | 26 |
| smooth | fmull | 0.9 | 21 |
| step | fsubl | 20 | 10 |
| step | fsubl | 1 | 9 |
| step | faddl | 40 | 8 |
| smooth | fmull | 0.8 | 7 |
| step | faddl | 10 | 7 |
| step | fsubl | 1.5708 | 6 |
| step | fsubs | ? | 6 |
| step | faddl | 1 | 6 |
| step | fadds | ? | 6 |
| step | faddl | 100 | 6 |
| step | faddl | 1.5708 | 5 |
| step | fsubl | 10 | 5 |
| step | faddl | 0 | 5 |
| smooth | fmull | 4 | 5 |
| smooth | fmull | 1.5 | 5 |
| step | faddl | 3000 | 5 |
| step | faddl | 0.0566667 | 5 |
| step | fsubl | 3 | 4 |
| step | fsubl | 15 | 4 |
| step | faddl | 0.5 | 4 |
| step | faddl | 0.01 | 4 |
| step | faddl | 5 | 4 |
| step | fsubl | 100 | 4 |
| step | faddl | 30000 | 4 |
| step | faddl | 0.349066 | 3 |
| step | faddl | 0.2 | 3 |
| step | fsubl | 0.2 | 3 |
| step | faddl | 3 | 3 |
| step | fsubl | 6.28319 | 3 |
| smooth | fmull | 0.5 | 3 |
| step | faddl | 3600 | 3 |
| step | fsubl | 1e+06 | 3 |
| step | fsubl | 1140 | 3 |
| step | faddl | 2600 | 3 |
| step | fsubl | 0.0349066 | 3 |
| step | faddl | 0.0349066 | 3 |
| smooth | fmull | 0.2 | 2 |
| step | faddl | 0.0872665 | 2 |

## Fields that are accumulated (field += constant) in open functions

| field | sites |
|---|---|
| +0x98 | 81 |
| +0xa4 | 30 |
| +0xa8 | 20 |
| +0xa0 | 19 |
| +0x18 | 15 |
| +0x94 | 14 |
| +0x0 | 7 |
| +0x70c | 6 |
| +0x918 | 6 |
| +0x448 | 6 |
| +0x14 | 5 |
| +0xc8 | 4 |
| +0x9c | 4 |
| +0x4 | 3 |
| +0x198 | 3 |
| +0x420 | 2 |
| +0x794 | 2 |
| +0x418 | 2 |
| +0x1c | 2 |
| +0x574 | 1 |
| +0xc44 | 1 |
| +0x40 | 1 |
| +0x490 | 1 |
| +0x410 | 1 |
| +0x34 | 1 |

## Top open functions (most per-tick sites, no deltaTime use)

| function | sites | counters | steps | smoothing | size |
|---|---|---|---|---|---|
| 0x68b000 | 19 | 0 | 18 | 1 | 1180 |
| 0x688b20 | 16 | 0 | 0 | 16 | 136 |
| 0x645090 | 9 | 0 | 9 | 0 | 4332 |
| 0x765040 | 9 | 0 | 8 | 1 | 243 |
| 0x48fac0 | 8 | 0 | 4 | 4 | 31 |
| 0x764620 | 8 | 2 | 6 | 0 | 694 |
| 0x4356b0 | 6 | 0 | 6 | 0 | 411 |
| 0x6d9e90 | 6 | 0 | 6 | 0 | 357 |
| 0x8f6650 | 6 | 0 | 2 | 4 | 159 |
| 0xa6b990 | 6 | 6 | 0 | 0 | 2441 |
| 0x438180 | 5 | 0 | 2 | 3 | 126 |
| 0x4afd10 | 5 | 5 | 0 | 0 | 359 |
| 0x7a4ac0 | 5 | 1 | 4 | 0 | 574 |
| 0x857ee0 | 5 | 0 | 5 | 0 | 102 |
| 0x497bb0 | 4 | 0 | 1 | 3 | 177 |
| 0x761dc0 | 4 | 0 | 4 | 0 | 152 |
| 0x7a0050 | 4 | 0 | 0 | 4 | 94 |
| 0x870500 | 4 | 0 | 4 | 0 | 171 |
| 0x8a9d30 | 4 | 0 | 4 | 0 | 725 |
| 0x48fe40 | 3 | 3 | 0 | 0 | 66 |
| 0x52c220 | 3 | 0 | 1 | 2 | 147 |
| 0x566570 | 3 | 0 | 1 | 2 | 489 |
| 0x64afb0 | 3 | 0 | 3 | 0 | 1000 |
| 0x661af0 | 3 | 0 | 0 | 3 | 530 |
| 0x6dc430 | 3 | 3 | 0 | 0 | 305 |
| 0x6f28c0 | 3 | 3 | 0 | 0 | 451 |
| 0x7a8690 | 3 | 0 | 1 | 2 | 196 |
| 0x7aa060 | 3 | 0 | 1 | 2 | 196 |
| 0x7c0030 | 3 | 0 | 3 | 0 | 629 |
| 0x8433a0 | 3 | 0 | 3 | 0 | 192 |
| 0x8cd7f0 | 3 | 0 | 1 | 2 | 195 |
| 0x998860 | 3 | 0 | 1 | 2 | 204 |
| 0x99a4a0 | 3 | 0 | 1 | 2 | 204 |
| 0x9a9380 | 3 | 1 | 2 | 0 | 479 |
| 0x9c2ea0 | 3 | 0 | 3 | 0 | 106 |
| 0x9c30a0 | 3 | 0 | 3 | 0 | 106 |
| 0x420c20 | 2 | 2 | 0 | 0 | 56 |
| 0x489920 | 2 | 0 | 0 | 2 | 105 |
| 0x48e9b0 | 2 | 0 | 0 | 2 | 105 |
| 0x498ee0 | 2 | 0 | 0 | 2 | 182 |
| 0x49e4b0 | 2 | 0 | 2 | 0 | 123 |
| 0x49e6a0 | 2 | 0 | 2 | 0 | 116 |
| 0x4c8210 | 2 | 0 | 2 | 0 | 371 |
| 0x4c8bb0 | 2 | 0 | 2 | 0 | 284 |
| 0x4e6e40 | 2 | 0 | 2 | 0 | 66 |
| 0x56f6c0 | 2 | 0 | 2 | 0 | 44 |
| 0x66cd40 | 2 | 0 | 1 | 1 | 570 |
| 0x67e460 | 2 | 2 | 0 | 0 | 286 |
| 0x6d0100 | 2 | 0 | 2 | 0 | 94 |
| 0x6d8c80 | 2 | 2 | 0 | 0 | 574 |
| 0x6dce90 | 2 | 2 | 0 | 0 | 609 |
| 0x71aef0 | 2 | 0 | 0 | 2 | 656 |
| 0x71e7f0 | 2 | 0 | 1 | 1 | 142 |
| 0x756370 | 2 | 0 | 2 | 0 | 46 |
| 0x7626e0 | 2 | 0 | 2 | 0 | 77 |
| 0x763de0 | 2 | 1 | 0 | 1 | 320 |
| 0x769d40 | 2 | 2 | 0 | 0 | 161 |
| 0x76f210 | 2 | 2 | 0 | 0 | 160 |
| 0x770930 | 2 | 2 | 0 | 0 | 544 |
| 0x78c7b0 | 2 | 2 | 0 | 0 | 966 |

## Already handled

- Functions calling the scaled turn helpers (0x40F3C6, 0x408878): 63
- Functions in the door code range: 11
- Functions that already read deltaTime (listed as sites but probably fine): 108

Caveats: this is a static pattern match. It cannot tell whether a counter is a real game-time timer or a loop index,
and misses per-tick behaviour spread across several functions or done through helper calls. Use it to rank and to find
shared helpers, then confirm each candidate with a trace in the game.
