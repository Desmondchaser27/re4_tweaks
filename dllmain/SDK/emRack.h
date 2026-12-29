#pragma once
#include "basic_types.h"
#include "em.h"

// Window racks: the bookcases pushed in front of windows (for example in the village cabin with Luis). Offsets as in etcObj.h: bio4.exe+0x<offset>.
// RTTI name cEmRack, vtable bio4.exe+0x714F54, constructor bio4.exe+0x1AFA00; looked up by the function bio4.exe+0x21CDE0 (getRoomEtcRack).
// move() (bio4.exe+0x1D56C0): damage check bio4.exe+0x1D48D0, then the r_no_0 table at bio4.exe+0x8006D8, then bio4.exe+0x1D4FD0.
// r_no_0 == 1 dispatches on r_no_1 (table bio4.exe+0x8006EC): 0 idle, 1 topple (bio4.exe+0x1D3FA0), 2 break (bio4.exe+0x1D4D20),
// 3 hit shake (bio4.exe+0x1D4120). Only the fields used by those routines are listed (names are estimates).
//   +0x324 int16  hit points
//   +0x32C uint8  set when a hit is pending; +0x32E attack type
//   +0x40C float  shake time left, in 30 FPS frames
//   +0x410 float  topple speed (radians per tick), added to the part angle each tick
