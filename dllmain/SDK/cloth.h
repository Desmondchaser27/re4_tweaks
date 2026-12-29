#pragma once
#include "em.h"

// Address legend for the hex numbers in these comments. Addresses are written as bio4.exe+0x<offset>, the offset from the image base (the Steam 2007 / Ultimate HD exe
// they were read from), so they can be typed straight into a debugger or memory tool (x32dbg, Cheat Engine, ...). The offset stays correct whatever address the exe is loaded at, so it is the form to use. An absolute address is the offset plus the image base
// 0x400000 (the preferred base, used by Windows and Wine/Proton), e.g. bio4.exe+0x277FE0 = 0x677FE0, which is also what a disassembler or the re4_tweaks code shows. Offsets bio4.exe+0x1000 to +0x5FFFFF are code (functions; the small bio4.exe+0x1000 to +0xFFFF ones are mostly jump thunks to the real
// function); bio4.exe+0x700000 to +0x72FFFF are read-only data (vtables, float/double constants, jump tables); bio4.exe+0x800000 to +0x86FFFF are global variables and
// static tables. Heap objects seen in one run (for example 0x62914D0) are plain absolute addresses and change per run. "+0x1C" style numbers without bio4.exe are offsets
// inside a struct.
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
// bio4.exe+0x862E98 (Num 24, Flag 0x100), bio4.exe+0x862F58 (Num 21, Flag 0x302, Gravity_3C 15.0, Rate_40 0.75, part ids 65 to 85 with parent/child links, per-part
// max/wind lists) and bio4.exe+0x863198 (Num 2, Flag 0x100, Gravity_3C 25.0, Rate_40 0.70, part ids 29 and 30, no neighbours, Max 0.10, WindRate 0.1: Leon's side packs).
// All three are passed together by the function bio4.exe+0x354330 to the function bio4.exe+0x280570; which routine runs a given info depends on its layout (the packs use the pendulum variant in the function bio4.exe+0x277FE0,
// which keeps each part at a fixed rope length from its anchor and limits the cone angle against the hang direction cloth_anchor_134). The instance is passed to the cloth motion routine functions bio4.exe+0x274BA0, bio4.exe+0x276710 and bio4.exe+0x277FE0
// (args: cModel*/cEm*, CLOTH_INFO*, int), which run once per tick from the model motion update function bio4.exe+0x280570 (cPlayer vtable slot 21 -> function bio4.exe+0x354330).
// Per part (cParts cloth variant, see model.h) each tick: old = pos; pos += moved root delta * Move_rate; velocity y -= gravity * dt * (2 - dt)
// (2 - dt was a bug at 60/120 FPS, see FixClothPhysics); pos += velocity * dt; pos += wind vector (a global direction vector, 3 floats in the game's data at bio4.exe+0x806AF8); distance constraints
// to the neighbour parts; velocity = (pos - old) * damping / dt.
// The fields with a pointer are per-part lists indexed like pPtbl_54; when the list is null the single value (Gravity_3C, Rate_40) is used.
// Other instances: the merchant (cEm18) keeps one at em+0x664 (27 parts, damping 0.8, Stretchy_4C 0.05, Bundle_num_44 4), set up by bio4.exe+0x1B0D30 and run each tick by
// bio4.exe+0x1B0E30. Flag +0x198 bit 0 on a part (collision) multiplies its damping by 0.3 for that tick.
// The last loop of each motion routine turns each part's matrix (+0xC) toward pos (+0x15C) - anchor (+0x70); a child's anchor is its parent's position (pParent_18
// holds the parent's part id, 0xFF = none). The vector subtract calls of that step are at bio4.exe+0x276016, +0x277983 and +0x279385.
// Every caller reaches the routines through the jumps at bio4.exe+0xAAF1, +0xB285 and +0xD22E (hooked by ClothPhysicsFix to run them in 30 FPS steps);
// the similar routine at bio4.exe+0x279A20 (jump at +0x233D) has no callers. The root movement is taken from part 0 (world_70 - world_old_7C), or from
// model +0x3EC when bit 0 of +0x3E8 is set. Model be_flag bit 0x200000 asks for a reset to the rest pose (bio4.exe+0x274960).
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
	float WindSin_48; // wind phase: += rand * bio4.exe+0x806B20 * dt, then sin() is taken (confirmed), so it stays within -pi..pi; wind factor is (sin(phase + part offset) + 1)
	float Stretchy_4C; // 0.1 seen (estimate: how far parts may stretch beyond the rest length)
	float Move_rate_50; // 0.5 seen; scale of the root movement carried to the parts each tick (confirmed)
	cParts** pPtbl_54;
	cEm* pEm_at_58;
	uint32_t Flag_5C; // 0x1 skips part one-time setup (estimate), 0x20 skips the per part pass, 0x40 skips the wind phase update, 0x100 uses the fixed rate instead of the bio4.exe+0x70DB90 based one, 0x200 wind vector enabled (all estimates)
};
assert_size(CLOTH_INFO, 0x60);
