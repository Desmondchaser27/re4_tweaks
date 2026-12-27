#pragma once
#include "basic_types.h"
#include "obj.h"

// "Etc" objects: props, effects and scripted scene objects created by the factory at 0x664D40
// (thiscall: ecx = table, args = (param, etcId); etcId 0..0x43, ids with no class fall to the default case at 0x66500F).
// All the classes share the base constructor 0x6632B0 (thunk 0x4089A9), whose vtable is 0xB1B794.
//
// Etc id -> class (constructor / vtable). Only ids whose case was read are listed.
//   0x00 ctor 0x664230 vtable 0xB1B808     0x01 ctor 0x664270 vtable 0xB1B82C
//   0x02 ctor 0x667D30 vtable 0xB1BC28 (insignia orb / effect family, dtor 0x667D80, slot-4 virtual 0x667CC0)
//   0x03 ctor 0x667F20 vtable 0xB1BC80     0x04 ctor 0x6642C0 vtable 0xB1B850
//   0x05 ctor 0x664310 vtable 0xB1B874     0x06 ctor 0x6698E0 vtable 0xB1BCC4
//   0x08 ctor 0x664360 vtable 0xB1B898     0x09 ctor 0x6643B0 vtable 0xB1B8BC
//   0x0A ctor 0x6643F0 vtable 0xB1B8E0 (debris)
//   0x0B ctor 0x73E230 vtable 0xB251F4 (cEtcAnimProp below)
//   0x12 ctor 0x664440 vtable 0xB1B904     0x13 ctor 0x664480 vtable 0xB1B928
// (the id each ctor belongs to was read from the factory's jump table at 0x665040 / byte table 0x6650E0; ids 0x0C-0x11 etc. have no class)
// The lid that falls on the Chief's House well is a cParts (cCoord, vtable 0xB1B5C4) hung off cModel::childParts_F4 of a class 0xB1BC28 object; see scriptTask.h.
// NOTE: this Etc id is not the same as the cModel::id_100 byte (the lid prop logs id 0x2B there).

// Plain animated prop, e.g. the lid that falls on the well in the Chief's House (object 0x63E67F0, id_100 0x2B).
// Name is an estimate. Constructor 0x73E230 (thunk 0x4065A5), vtable 0xB251F4:
//   slot 0 dtor 0x73E410, slot 3 cCoord::matUpdate 0x65CD90, slot 4 move 0x73E430, slot 6 0x7376E0,
//   slots 7-9, 11, 12, 13, 15 are empty stubs (0x7376F0, 0x737700, 0x737710, 0x737720, 0x737730, 0x73E320, 0x73E330).
// move(): jump table on state byte +0x352 (states 1..6 -> vtable slots 8..13, all empty here), slot 6, then the
// motion update 0x662920 (via thunk 0x406C17) when Motion data is set, then copies Fix flags. It holds no logic of its own:
// the lid fall is a keyframe animation (45 frames) driven by cModel's motion clock at +0x1FC.
// Base is taken as cObj (size 0x32C): the constructor starts writing its own fields at 0x32C.
class cEtcAnimProp : public cObj
{
public:
	uint32_t zero_32C; // ctor sets 0
	uint32_t zero_330; // ctor sets 0
	float vec4_334[4]; // written by 0x73E350(a,b,c,d): each value multiplied by the double at 0xB0DA08 (meaning unknown)
	uint8_t emunk_344[8];
	uint32_t pParentObj_34C; // ctor sets 0; when set, +0x154/+0x158 (invisible factors) are copied from it each move()
	uint8_t emunk_350[2];
	uint8_t state_352; // move() switch, 1..6
	uint8_t emunk_353;
	uint8_t flags_354; // ctor ORs 0x1C; bit0 = requests an extra call to 0x407450 once, bits 1/2/3/4 gate visibility in move()
	uint8_t emunk_355[3];
	uint32_t zero_358; // ctor sets 0
};
