#pragma once
#include "basic_types.h"
#include "obj.h"

// Address legend for the hex numbers in these comments. Addresses are written as bio4.exe+0x<offset>, the offset from the image base (the Steam 2007 / Ultimate HD exe
// they were read from), so they can be typed straight into a debugger or memory tool (x32dbg, Cheat Engine, ...). The offset stays correct whatever address the exe is loaded at, so it is the form to use. An absolute address is the offset plus the image base
// 0x400000 (the preferred base, used by Windows and Wine/Proton), e.g. bio4.exe+0x277FE0 = 0x677FE0, which is also what a disassembler or the re4_tweaks code shows. Offsets bio4.exe+0x1000 to +0x5FFFFF are code (functions; the small bio4.exe+0x1000 to +0xFFFF ones are mostly jump thunks to the real
// function); bio4.exe+0x700000 to +0x72FFFF are read-only data (vtables, float/double constants, jump tables); bio4.exe+0x800000 to +0x86FFFF are global variables and
// static tables. Heap objects seen in one run (for example 0x62914D0) are plain absolute addresses and change per run. "+0x1C" style numbers without bio4.exe are offsets
// inside a struct.
// "Etc" objects: props, effects and scripted scene objects created by the factory function bio4.exe+0x264D40
// (thiscall: ecx = table, args = (param, etcId); etcId 0..0x43, ids with no class fall to the default case at code address bio4.exe+0x26500F).
// All the classes share the base constructor function bio4.exe+0x2632B0 (reached through the thunk bio4.exe+0x89A9); its vtable (read-only data) is at bio4.exe+0x71B794.
//
// Etc id -> class (constructor function / vtable address in read-only data). Only ids whose case was read are listed.
//   0x00 ctor bio4.exe+0x264230 vtable bio4.exe+0x71B808     0x01 ctor bio4.exe+0x264270 vtable bio4.exe+0x71B82C
//   0x02 ctor bio4.exe+0x267D30 vtable bio4.exe+0x71BC28 (insignia orb / effect family, destructor function bio4.exe+0x267D80, slot-4 virtual function bio4.exe+0x267CC0)
//   0x03 ctor bio4.exe+0x267F20 vtable bio4.exe+0x71BC80     0x04 ctor bio4.exe+0x2642C0 vtable bio4.exe+0x71B850
//   0x05 ctor bio4.exe+0x264310 vtable bio4.exe+0x71B874     0x06 ctor bio4.exe+0x2698E0 vtable bio4.exe+0x71BCC4
//   0x08 ctor bio4.exe+0x264360 vtable bio4.exe+0x71B898     0x09 ctor bio4.exe+0x2643B0 vtable bio4.exe+0x71B8BC
//   0x0A ctor bio4.exe+0x2643F0 vtable bio4.exe+0x71B8E0 (debris)
//   0x0B ctor bio4.exe+0x33E230 vtable bio4.exe+0x7251F4 (cEtcAnimProp below)
//   0x12 ctor bio4.exe+0x264440 vtable bio4.exe+0x71B904     0x13 ctor bio4.exe+0x264480 vtable bio4.exe+0x71B928
// (the id each ctor belongs to was read from the factory's jump table (read-only data) at bio4.exe+0x265040 / byte table at bio4.exe+0x2650E0; ids 0x0C-0x11 etc. have no class)
// The lid that falls on the Chief's House well is a cParts (cCoord, vtable at bio4.exe+0x71B5C4) hung off cModel::childParts_F4 of an object whose class vtable is at bio4.exe+0x71BC28; see scriptTask.h.
// NOTE: this Etc id is not the same as the cModel::id_100 byte (the lid prop logs id 0x2B there).

// Plain animated prop, e.g. the lid that falls on the well in the Chief's House (a heap object, at 0x63E67F0 in the run it was seen in, id_100 0x2B).
// Name is an estimate. Constructor function bio4.exe+0x33E230 (reached through the thunk bio4.exe+0x65A5), vtable (read-only data) at bio4.exe+0x7251F4:
//   slot 0 destructor function bio4.exe+0x33E410, slot 3 cCoord::matUpdate function bio4.exe+0x25CD90, slot 4 move function bio4.exe+0x33E430, slot 6 function bio4.exe+0x3376E0,
//   slots 7-9, 11, 12, 13, 15 are empty stub functions (bio4.exe+0x3376F0, bio4.exe+0x337700, bio4.exe+0x337710, bio4.exe+0x337720, bio4.exe+0x337730, bio4.exe+0x33E320, bio4.exe+0x33E330).
// move(): jump table on state byte +0x352 (states 1..6 -> vtable slots 8..13, all empty here), slot 6, then the
// motion update function bio4.exe+0x262920 (via the thunk bio4.exe+0x6C17) when Motion data is set, then copies Fix flags. It holds no logic of its own:
// the lid fall is a keyframe animation (45 frames) driven by cModel's motion clock at +0x1FC.
// Base is taken as cObj (size 0x32C): the constructor starts writing its own fields at 0x32C.
class cEtcAnimProp : public cObj
{
public:
	uint32_t zero_32C; // ctor sets 0
	uint32_t zero_330; // ctor sets 0
	float vec4_334[4]; // written by the function bio4.exe+0x33E350(a,b,c,d): each value multiplied by the double constant (read-only data) at bio4.exe+0x70DA08 (meaning unknown)
	uint8_t emunk_344[8];
	uint32_t pParentObj_34C; // ctor sets 0; when set, +0x154/+0x158 (invisible factors) are copied from it each move()
	uint8_t emunk_350[2];
	uint8_t state_352; // move() switch, 1..6
	uint8_t emunk_353;
	uint8_t flags_354; // ctor ORs 0x1C; bit0 = requests an extra call to the function bio4.exe+0x7450 once, bits 1/2/3/4 gate visibility in move()
	uint8_t emunk_355[3];
	uint32_t zero_358; // ctor sets 0
};
assert_size(cEtcAnimProp, 0x35C);
