#pragma once
#include "basic_types.h"

// Address legend for the hex numbers in these comments: they are absolute virtual addresses in bio4.exe (the Steam 2007 / Ultimate HD exe these were read from), the
// same numbers a debugger shows. The image base is 0x400000, so the offset from the base is address - 0x400000 (function 0x677FE0 = bio4.exe+0x277FE0); the base is
// already included, never add it again. Windows and Wine/Proton load the exe at that base, so the numbers are the same on both. 0x40xxxx-0x9Fxxxx are code (functions; the
// small 0x40xxxx ones are mostly jump thunks to the real function); 0xB0xxxx-0xB2xxxx are read-only data (vtables, float/double constants, jump tables); 0xC0xxxx-0xC6xxxx are
// global variables and static tables. Numbers such as 0x62914D0 or 0x63E67F0 are heap objects seen in one run and change per run. "+0x1C" style numbers are offsets inside a struct.
// Scripted scene tasks (found while fixing the well lids, see WellLidFix in FrameRateFixes.cpp).
// The game runs scene scripts as tasks: coroutines with their own thread that are resumed by the scheduler once per tick.
// None of these are virtual methods or vtable entries: the task entry functions are free functions at fixed addresses, started by pushing their
// address as an immediate to the task creator.
//
// Task creator: function 0x405D1C (cdecl, a thunk): (priority, entry, arg, 0, 2, 0), e.g. priority 0x14. Another creator: function 0x4089B8 (a thunk to the function 0x6B4600, cdecl):
// (taskId, priority, 0, entry, arg, 1), used for the room tasks. Both end up in the scheduler list walked by the functions 0x6C3D90 / 0x6C5350.
// Object lookup: function 0x405137 (cdecl, a thunk to the function 0x6C5B50): (sceneObjId) -> cModel*; it reads a global table (array of cModel* in the game's data at 0xC69390), ids < 250. Returns 0 if unused.
//
// Wait primitive: function 0x404110 (a thunk) -> function 0x6C4780 -> function 0x6C4DB0, cdecl wait(n) called from inside a task:
//   n <= 1: timer (+0xC of the task) = 1e-5 (a float constant in the game's read-only data at 0xB1B57C), the task resumes on the very next tick at ANY frame rate.
//   n  > 1: timer = n; each tick the scheduler subtracts GlobalPtr()->deltaTime_70 (in the scheduler function at 0x588200) and resumes when it reaches 0 (time-correct).
// So a loop { step; wait(1); } runs once per tick, i.e. four times too fast at 120 FPS. See FrameRateFixes.cpp (WellLidFix).
typedef void(__cdecl* TaskWaitFn)(int n); // function 0x404110

// Argument block of the Farm well lid task, entry function 0x8C9370 (the task is created by code at 0x8CA066 with a pointer to this block; the origin of the block is not traced).
// The ids are scene object ids for the lookup function 0x405137, not pointers. Only the confirmed fields are listed.
struct WellLidFarmTaskArg
{
	int32_t sceneObjIdA_0; // object whose transform is read first
	int32_t sceneObjIdLid_4; // the lid: its first child part (cModel::childParts_F4, a cParts) has the angle the task animates (ang_A0.x, +0xA0)
	uint8_t emunk_8[8];
	int32_t eventId_10; // passed to the event/flag function 0x40275C (a thunk) after the fall
};

// Well lid task entries. Each loops { change the angle of cModel::childParts_F4->ang_A0; wait(1) }.
//   Chief's House (room 0x105): entry function 0x8CD7F0 and an identical copy at 0x7AA060, created with arg 0 (by code at 0x8CEF3F / 0x7AB14F).
//     Looks up the lid itself with the fixed id 0x30 (and 0x31); animates ang_A0.z (+0xA8); waits (calls of the wait primitive) at offsets fn+0x16B, +0x227, +0x24E, +0x273, +0x298 inside the entry function.
//     Started by the event task function 0x8CED00 (which also spawns the task function 0x8CD6D0).
//   Farm (room 0x103): entry function 0x8C9370 (one copy), created by code at 0x8CA066 with a WellLidFarmTaskArg*; animates ang_A0.x (+0xA0).
//     The fall is scaled by the frame time (the wait at code address 0x8C94F4); the bounce waits at offsets fn+0x238, +0x25F, +0x284, +0x2A9 inside the entry function are tick-bound.
typedef void(__cdecl* WellLidChiefTaskFn)(); // functions 0x8CD7F0, 0x7AA060
typedef void(__cdecl* WellLidFarmTaskFn)(WellLidFarmTaskArg* arg); // function 0x8C9370

// ---- Other functions and objects met in these scripts (addresses are static code/data addresses; names are estimates) ----
// Scene object lookup function 0x405137(id) -> cModel* (a thunk to the function 0x6C5B50, reading the global table at 0xC69390, ids < 250). The lid objects are ids 0x30/0x31 (Chief's House).
typedef class cModel*(__cdecl* SceneObjLookupFn)(int sceneObjId);
// Room flag block: thiscall function 0x40ADB7 with ecx = the global table object at 0xC63CD4 (in the game's data), argument = the current room id (u16 at GlobalPtr()+0x4FAC); returns a record whose dword +4 holds
// per-room script flags. The lid scripts test/set 0x8000000, 0x4000000 and 0x40000000 on it (e.g. 0x4000000 = "lid already triggered").
// Script flag function 0x40275C(flagId, value) (a cdecl thunk), called with (9,1), (0x11,1), (0x8D,0): sets or clears a scene flag; the function 0x402C1B(flagId) returns it as a byte.
// Object event/effect function 0x40ADD0(kind, id, &pos, 0, 0, 0): kind 6 with id 0x5D/0x5E/7/8 plays the lid slam sounds/effects at the position pos_94 of the object.
// Transform helper functions used by the scripts: 0x40A3E4(src, dst, &pos, &ang, 0) copies a transform from an event data block (GlobalPtr()+0x48 -> +0x20/+0x24 tables);
// the functions 0x4073C9 / 0x40F1C8 are the object setup and the "is ready" test the script polls with wait(1) before the fall begins.
//
// Objects: the lid is a cParts (model.h: cModel::childParts_F4, a cCoord with ang_A0) of the scene object looked up above. For the Chief's House that part is the bare
// cCoord (a heap object at 0x62914D0 in the run it was seen in; its vtable, in read-only data, is at 0xB1B5C4) whose parent is an object of the class whose vtable is at 0xB1BC28 (constructor function 0x667D30, destructor function 0x667D80, etc id 2; position (-32136.2, 751.0, -8810.3)).
// Its ang_A0.z goes 0.0175, 0.0524, 0.1047, 0.1745, 0.2618, 0.3665, 0.4887, 0.6283 (rad) over the fall, then bounces through 0.620, 0.594, 0.620, 0.690.
// The separate 45-frame cEtcAnimProp (class whose vtable is at 0xB251F4, etcObj.h) is a decoy: it is time-correct and not what the player sees move.
// Tasks created by the scene scripts of rooms 0x103/0x105 (entry functions): 0x8CAE50, 0x8CA6F0, 0x8CCA80, 0x8CD100, 0x8CF310, 0x8CD6D0, 0x6BECE0 (generic).
