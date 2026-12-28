#pragma once
#include "em.h"

// Address legend for the hex numbers in these comments: they are absolute virtual addresses in bio4.exe (the Steam 2007 / Ultimate HD exe these were read from), the
// same numbers a debugger shows. The image base is 0x400000, so the offset from the base is address - 0x400000 (function 0x677FE0 = bio4.exe+0x277FE0); the base is
// already included, never add it again. Windows and Wine/Proton load the exe at that base, so the numbers are the same on both. 0x40xxxx-0x9Fxxxx are code (functions; the
// small 0x40xxxx ones are mostly jump thunks to the real function); 0xB0xxxx-0xB2xxxx are read-only data (vtables, float/double constants, jump tables); 0xC0xxxx-0xC6xxxx are
// global variables and static tables. Numbers such as 0x62914D0 or 0x63E67F0 are heap objects seen in one run and change per run. "+0x1C" style numbers are offsets inside a struct.
struct CLOTH_AT_SET
{
	uint16_t Type_0;
	uint8_t P1_2;
	uint8_t P2_3;
	float Weight_4;
	float R_8;
	Vec Ofs1_C;
	Vec Ofs2_18;
};
assert_size(CLOTH_AT_SET, 0x24);

// Cloth/hair simulation settings, one per cloth group. Instances of this struct are static (global) variables in the game's data; Leon's three are at the addresses
// below (absolute addresses in bio4.exe, not offsets; the cPlayer code passes their addresses as pointers). Confirmed from logs of the running game:
// 0xC62E98 (Num 24, Flag 0x100), 0xC62F58 (Num 21, Flag 0x302, Gravity_3C 15.0, Rate_40 0.75, part ids 65 to 85 with parent/child links, per-part
// max/wind lists) and 0xC63198 (Num 2, Flag 0x100, Gravity_3C 25.0, Rate_40 0.70, part ids 29 and 30, no neighbours, Max 0.10, WindRate 0.1: Leon's side packs).
// All three are passed together by the function 0x754330 to the function 0x680570; which routine runs a given info depends on its layout (the packs use the pendulum variant in the function 0x677FE0,
// which keeps each part at a fixed rope length from its anchor and limits the cone angle against the hang direction cloth_anchor_134). The instance is passed to the cloth motion routine functions 0x674BA0, 0x676710 and 0x677FE0
// (args: cModel*/cEm*, CLOTH_INFO*, int), which run once per tick from the model motion update function 0x680570 (cPlayer vtable slot 21 -> function 0x754330).
// Per part (cParts cloth variant, see model.h) each tick: old = pos; pos += moved root delta * Move_rate; velocity y -= gravity * dt * (2 - dt)
// (2 - dt was a bug at 60/120 FPS, see FixClothPhysics); pos += velocity * dt; pos += wind vector (a global direction vector, 3 floats in the game's data at 0xC06AF8); distance constraints
// to the neighbour parts; velocity = (pos - old) * damping / dt.
// The fields with a pointer are per-part lists indexed like pPtbl_54; when the list is null the single value (Gravity_3C, Rate_40) is used.
struct CLOTH_INFO
{
	uint32_t Num_0;
	uint8_t* pCloth_4;
	uint8_t* pLeft_8;
	uint8_t* pRight_C;
	uint8_t* pUpLeft_10;
	uint8_t* pUpRight_14;
	uint8_t* pParent_18;
	uint8_t* pChild_1C;
	float* pGravity_20; // per part gravity (multiplies g * dt * factor); null -> Gravity_3C
	float* pRate_24; // per part damping factor k, applied once per tick as (pos - old) * k (0.5 to 0.75 seen); null -> Rate_40
	float* pMax_28;
	float* pWindSin_2C; // per part phase offset added to WindSin_48 before sin()
	float* pWindRate_30; // per part wind strength (scales the wind vector); null -> no per part wind
	CLOTH_AT_SET* pAtset_34;
	uint32_t At_num_38;
	float Gravity_3C; // 25.0 seen on Leon's jacket
	float Rate_40; // 0.5 seen
	uint32_t Bundle_num_44;
	float WindSin_48; // wind phase: += rand * 0xC06B20 * dt, then sin() is taken (confirmed), so it stays within -pi..pi; wind factor is (sin(phase + part offset) + 1)
	float Stretchy_4C; // 0.1 seen (estimate: how far parts may stretch beyond the rest length)
	float Move_rate_50; // 0.5 seen; scale of the root movement carried to the parts each tick (confirmed)
	cParts** pPtbl_54;
	cEm* pEm_at_58;
	uint32_t Flag_5C; // 0x1 skips part one-time setup (estimate), 0x20 skips the per part pass, 0x40 skips the wind phase update, 0x100 uses the fixed rate instead of the 0xB0DB90 based one, 0x200 wind vector enabled (all estimates)
};
assert_size(CLOTH_INFO, 0x60);
