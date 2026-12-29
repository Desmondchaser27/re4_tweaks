#pragma once
#include <cstddef>
#include "basic_types.h"

// Address legend for the hex numbers in these comments. Addresses are written as bio4.exe+0x<offset>, the offset from the image base (the Steam 2007 / Ultimate HD exe
// they were read from), so they can be typed straight into a debugger or memory tool (x32dbg, Cheat Engine, ...). The offset stays correct whatever address the exe is loaded at, so it is the form to use. An absolute address is the offset plus the image base
// 0x400000 (the preferred base, used by Windows and Wine/Proton), e.g. bio4.exe+0x277FE0 = 0x677FE0, which is also what a disassembler or the re4_tweaks code shows. Offsets bio4.exe+0x1000 to +0x5FFFFF are code (functions; the small bio4.exe+0x1000 to +0xFFFF ones are mostly jump thunks to the real
// function); bio4.exe+0x700000 to +0x72FFFF are read-only data (vtables, float/double constants, jump tables); bio4.exe+0x800000 to +0x86FFFF are global variables and
// static tables. Heap objects seen in one run (for example 0x62914D0) are plain absolute addresses and change per run. "+0x1C" style numbers without bio4.exe are offsets
// inside a struct.
// Scripted scene tasks (found while fixing the well lids, see WellLidFix in FrameRateFixes.cpp).
// The game runs scene scripts as tasks: coroutines with their own thread that are resumed by the scheduler once per tick.
// None of these are virtual methods or vtable entries: the task entry functions are free functions at fixed addresses, started by pushing their
// address as an immediate to the task creator.
//
// Task creator: function bio4.exe+0x5D1C (cdecl, a thunk): (priority, entry, arg, 0, 2, 0), e.g. priority 0x14. Another creator: function bio4.exe+0x89B8 (a thunk to the function bio4.exe+0x2B4600, cdecl):
// (taskId, priority, 0, entry, arg, 1), used for the room tasks. Both end up in the scheduler list walked by the functions bio4.exe+0x2C3D90 / bio4.exe+0x2C5350.
// Object lookup: function bio4.exe+0x5137 (cdecl, a thunk to the function bio4.exe+0x2C5B50): (sceneObjId) -> cModel*; it reads a global table (array of cModel* in the game's data at bio4.exe+0x869390), ids < 250. Returns 0 if unused.
//
// Wait primitive: function bio4.exe+0x4110 (a thunk) -> function bio4.exe+0x2C4780 -> function bio4.exe+0x2C4DB0, cdecl wait(n) called from inside a task:
//   n <= 1: timer (+0xC of the task) = 1e-5 (a float constant in the game's read-only data at bio4.exe+0x71B57C), the task resumes on the very next tick at ANY frame rate.
//   n  > 1: timer = n; each tick the scheduler subtracts GlobalPtr()->deltaTime_70 (in the scheduler function at bio4.exe+0x188200) and resumes when it reaches 0 (time-correct).
// So a loop { step; wait(1); } runs once per tick, i.e. four times too fast at 120 FPS. See FrameRateFixes.cpp (WellLidFix).
typedef void(__cdecl* TaskWaitFn)(int n); // function bio4.exe+0x4110

// Argument block of the Farm well lid task, entry function bio4.exe+0x4C9370 (the task is created by code at bio4.exe+0x4CA066 with a pointer to this block; the origin of the block is not traced).
// The ids are scene object ids for the lookup function bio4.exe+0x5137, not pointers. Only the confirmed fields are listed.
struct WellLidFarmTaskArg
{
	int32_t sceneObjIdA_0; // object whose transform is read first
	int32_t sceneObjIdLid_4; // the lid: its first child part (cModel::childParts_F4, a cParts) has the angle the task animates (ang_A0.x, +0xA0)
	uint8_t emunk_8[8];
	int32_t eventId_10; // passed to the event/flag function bio4.exe+0x275C (a thunk) after the fall
};

// Well lid task entries. Each loops { change the angle of cModel::childParts_F4->ang_A0; wait(1) }.
//   Chief's House (room 0x105): entry function bio4.exe+0x4CD7F0 and an identical copy at bio4.exe+0x3AA060, created with arg 0 (by code at bio4.exe+0x4CEF3F / bio4.exe+0x3AB14F).
//     Looks up the lid itself with the fixed id 0x30 (and 0x31); animates ang_A0.z (+0xA8); waits (calls of the wait primitive) at offsets fn+0x16B, +0x227, +0x24E, +0x273, +0x298 inside the entry function.
//     Started by the event task function bio4.exe+0x4CED00 (which also spawns the task function bio4.exe+0x4CD6D0).
//   Farm (room 0x103): entry function bio4.exe+0x4C9370 (one copy), created by code at bio4.exe+0x4CA066 with a WellLidFarmTaskArg*; animates ang_A0.x (+0xA0).
//     The fall is scaled by the frame time (the wait at code address bio4.exe+0x4C94F4); the bounce waits at offsets fn+0x238, +0x25F, +0x284, +0x2A9 inside the entry function are tick-bound.
typedef void(__cdecl* WellLidChiefTaskFn)(); // functions bio4.exe+0x4CD7F0, bio4.exe+0x3AA060
typedef void(__cdecl* WellLidFarmTaskFn)(WellLidFarmTaskArg* arg); // function bio4.exe+0x4C9370

// ---- Other functions and objects met in these scripts (addresses are static code/data addresses; names are estimates) ----
// Scene object lookup function bio4.exe+0x5137(id) -> cModel* (a thunk to the function bio4.exe+0x2C5B50, reading the global table at bio4.exe+0x869390, ids < 250). The lid objects are ids 0x30/0x31 (Chief's House).
typedef class cModel*(__cdecl* SceneObjLookupFn)(int sceneObjId);
// Room flag block: thiscall function bio4.exe+0xADB7 with ecx = the global table object at bio4.exe+0x863CD4 (in the game's data), argument = the current room id (u16 at GlobalPtr()+0x4FAC); returns a record whose dword +4 holds
// per-room script flags. The lid scripts test/set 0x8000000, 0x4000000 and 0x40000000 on it (e.g. 0x4000000 = "lid already triggered").
// Script flag function bio4.exe+0x275C(flagId, value) (a cdecl thunk), called with (9,1), (0x11,1), (0x8D,0): sets or clears a scene flag; the function bio4.exe+0x2C1B(flagId) returns it as a byte.
// Object event/effect function bio4.exe+0xADD0(kind, id, &pos, 0, 0, 0): kind 6 with id 0x5D/0x5E/7/8 plays the lid slam sounds/effects at the position pos_94 of the object.
// Transform helper functions used by the scripts: bio4.exe+0xA3E4(src, dst, &pos, &ang, 0) copies a transform from an event data block (GlobalPtr()+0x48 -> +0x20/+0x24 tables);
// the functions bio4.exe+0x73C9 / bio4.exe+0xF1C8 are the object setup and the "is ready" test the script polls with wait(1) before the fall begins.
//
// Objects: the lid is a cParts (model.h: cModel::childParts_F4, a cCoord with ang_A0) of the scene object looked up above. For the Chief's House that part is the bare
// cCoord (a heap object at 0x62914D0 in the run it was seen in; its vtable, in read-only data, is at bio4.exe+0x71B5C4) whose parent is an object of the class whose vtable is at bio4.exe+0x71BC28 (constructor function bio4.exe+0x267D30, destructor function bio4.exe+0x267D80, etc id 2; position (-32136.2, 751.0, -8810.3)).
// Its ang_A0.z goes 0.0175, 0.0524, 0.1047, 0.1745, 0.2618, 0.3665, 0.4887, 0.6283 (rad) over the fall, then bounces through 0.620, 0.594, 0.620, 0.690.
// The separate 45-frame cEtcAnimProp (class whose vtable is at bio4.exe+0x7251F4, etcObj.h) is a decoy: it is time-correct and not what the player sees move.
// Tasks created by the scene scripts of rooms 0x103/0x105 (entry functions): bio4.exe+0x4CAE50, bio4.exe+0x4CA6F0, bio4.exe+0x4CCA80, bio4.exe+0x4CD100, bio4.exe+0x4CF310, bio4.exe+0x4CD6D0, bio4.exe+0x2BECE0 (generic).

// ---- Hiding place lid scripts (garbage bins Ashley hides in; see HideLidFix in FrameRateFixes.cpp) ----
// Scene trigger area type 0x12 (HIDE; type byte at +0x35): its task entry is stored at +0x8C by the function at bio4.exe+0x2B8370
// (SceAtDataSet_hide(areaId, entry), thunk bio4.exe+0x5493); the area's update function bio4.exe+0x2B3DE0 starts it with arg 0 (open) or 1 (close).
// Lid scripts (names estimated); each keeps the lid cModel in esi and moves childParts_F4->ang_A0:
//   bio4.exe+0x4AD2E0: object id 0x55, ang.z, constant steps (tick-bound)
//   bio4.exe+0x4B6930: object id in eax (mode on the stack), ang.x, constant steps (tick-bound); callers e.g. bio4.exe+0x4B6AF0 / 0x4B6BF0 / 0x4B6C10
//   bio4.exe+0x4203D0: object id in edi/stack, ang.z, steps already scaled by deltaTime; callers bio4.exe+0x420600 / 0x420620

// Ashley's side of hiding (estimate): cSubChar routine bio4.exe+0x359470, switch on +0xFE (jump table bio4.exe+0x359D58), sets STA_ASHLEY_HIDE
// (flags_STATUS_0_501C 0x800) at bio4.exe+0x359A76. State 0xB lines her up to climb in (timer +0x570, per-tick sideways distance +0x564),
// states 0xE/0xF climb out (timer +0x56C, moves 200 / (+0x294 - 3) forward per tick). Both steps are tick-bound, see AshleyHideMoveFix.

// Scene trigger area, only the fields known from the hiding place type (full size unknown)
struct SCE_AT_HIDE
{
	uint8_t emunk_0[0x35];
	uint8_t type_35; // 0x12 = HIDE
	uint8_t emunk_36[0x8C - 0x36];
	void(__cdecl* taskEntry_8C)(int close); // started with 0 (open) or 1 (close)
};
static_assert(offsetof(SCE_AT_HIDE, type_35) == 0x35, "SCE_AT_HIDE");
static_assert(offsetof(SCE_AT_HIDE, taskEntry_8C) == 0x8C, "SCE_AT_HIDE");

// Record returned by the room flag block lookup (bio4.exe+0xADB7), full size unknown
struct ROOM_FLAG_RECORD
{
	uint32_t emunk_0;
	uint32_t flags_4; // per room script flags, e.g. 0x4000000 = "lid already triggered"
};

// State block of the insignia puzzle in the Village Chief's house (orb and sliding door), full size unknown
struct INSIGNIA_PUZZLE_STATE
{
	uint8_t emunk_0;
	uint8_t state_1; // 1 = the door is sliding
	uint8_t emunk_2[0x10 - 0x2];
	int32_t slideTicks_10;
};
static_assert(offsetof(INSIGNIA_PUZZLE_STATE, state_1) == 0x1, "INSIGNIA_PUZZLE_STATE");
static_assert(offsetof(INSIGNIA_PUZZLE_STATE, slideTicks_10) == 0x10, "INSIGNIA_PUZZLE_STATE");
