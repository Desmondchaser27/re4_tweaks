#pragma once
#include "basic_types.h"
#include "em.h"
#include "obj.h"
#include "cMotBase.h"
#include "pl_wep.h"

enum LASER_TYPE
{
	LASER_LOW = 0x0,
	LASER_HIGH = 0x1,
};

class cPlayer;
typedef BOOL(__fastcall* cPlayer__subScrCheck_Fn)(cPlayer* thisptr, void* unused);
extern cPlayer__subScrCheck_Fn cPlayer__subScrCheck;

// cPlayer (Leon and the other player characters) notes. Estimates unless marked confirmed.
// Address legend for the hex numbers in these comments. Addresses are written as bio4.exe+0x<offset>, the offset from the image base (the Steam 2007 / Ultimate HD exe
// they were read from), so they can be typed straight into a debugger or memory tool (x32dbg, Cheat Engine, ...). The offset stays correct whatever address the exe is loaded at, so it is the form to use. An absolute address is the offset plus the image base
// 0x400000 (the preferred base, used by Windows and Wine/Proton), e.g. bio4.exe+0x277FE0 = 0x677FE0, which is also what a disassembler or the re4_tweaks code shows. Offsets bio4.exe+0x1000 to +0x5FFFFF are code (functions; the small bio4.exe+0x1000 to +0xFFFF ones are mostly jump thunks to the real
// function); bio4.exe+0x700000 to +0x72FFFF are read-only data (vtables, float/double constants, jump tables); bio4.exe+0x800000 to +0x86FFFF are global variables and
// static tables. Heap objects seen in one run (for example 0x62914D0) are plain absolute addresses and change per run. "+0x1C" style numbers without bio4.exe are offsets
// inside a struct.
// - The game's player pointer is a global variable (in the game's data at bio4.exe+0x8537D4) that holds the cPlayer*; PlayerPtr() reads it.
// - vtable (a table of function pointers in read-only data) at bio4.exe+0x726404: slot 4 (move/update per tick) function bio4.exe+0xE20A -> thunk -> function bio4.exe+0x363DE0 (confirmed address, size 1245 bytes, estimate of the role);
//   slot 21 (motion update) function bio4.exe+0x274D -> function bio4.exe+0x354330 -> thunk bio4.exe+0x889B -> function bio4.exe+0x280570 (model update; it uses the three CLOTH_INFO global structs at bio4.exe+0x862E98 / bio4.exe+0x863198 / bio4.exe+0x862F58).
//   bio4.exe+0x280570 calls the keyframe/pose functions bio4.exe+0x277FE0 and bio4.exe+0x274BA0 (also bio4.exe+0x276710), which are the cloth motion routines taking a CLOTH_INFO (cloth.h).
// - Leon's jacket and hair are cloth parts of the model (cParts cloth variant, model.h) at chain indices 66, 67, 69, 71, 73, 75, 77, 79, 81, 83, 85, 87, 88, 90,
//   92, 94, 96, 98, 100, 102, 104, 106, 108 and 109 (walk childParts_F4 then nextParts_F4; confirmed from pose differences at 30 vs 120 FPS).
//   The CLOTH_INFO global structs used (absolute addresses in the game's data) are at bio4.exe+0x862E98 (Flag 0x100), bio4.exe+0x862F58 (Flag 0x302, part ids 65 to 85) and bio4.exe+0x863198 (Flag 0x100, part ids 29 and 30 = the side packs
//   on each side of the torso, confirmed from the Quarry logs). Parts 0-65 are the animated skeleton and match at all frame rates.
// - Leon's stop is the same at every frame rate: the jog motion ends and the idle motion starts (motion frame back to 0) with the root speed dropping to 0 in one tick (confirmed).
// - The primary motion record is Motion_1D8 (MOTION_INFO, cModel) and a second one is at +0x2A8 (pMotionB_2A8); both advance by 0.25 frames per tick at 120 FPS (confirmed).
// - Gap jump (player action r_no_1 = 0x13, action table bio4.exe+0x8184B8 indexed by r_no_1): routine bio4.exe+0x3654F0. r_no_2: 0 start,
//   1 airborne, 2 land (confirmed). m_Work0_408 is its timer (+= deltaTime_70); while 5 <= timer < 15, pos.y += m_JumpAdjY_7B4 * 0.1 on every
//   tick, not scaled by frame time in the game (PlayerGapJumpFix). JumpFallInProgress_mb_808 is 1 while airborne (estimate).
// - Ladder climbing: routine bio4.exe+0x364620 (thiscall-free, cPlayer* as its argument; switch on byte +0xFE; role confirmed by a live sound trace, name is an estimate).
//   Sounds are queued while the motion frame (+0x290) is inside a narrow range, so on every tick of it: bank 6 cue 0x60/0x61 or bank 5 cue 2/3, then
//   bank 1 cue 0x2A. 16 such pairs up to about bio4.exe+0x364DB0; guarded by AnimFrameSoundFix (FrameRateFixes.cpp).
// - Ladder routine states: player r_no_1 (+0xFD) = 0x10; r_no_2 (+0xFE) going up: 1 get on, 2 climb (+0x428 loops), 3 get off at the top;
//   going down starts at 0xA (estimate). +0x448 is the height (pos.y) the current section starts from. Position comes from the
//   animation's root motion, so an added pos.x/z offset persists. The Bitores Mendez fight ladder (starts near 35682 / -8000 / -67716,
//   facing -z) has Leon off to his right in every version; LadderNudge_Update (FrameRateFixes.cpp) shifts him.
// - Ladder object: the routine does not read objLadder_66C; it climbs a sub-object of the global, GlobalPtr()->pOption_50 (global.h).
//   Its six slots +0x9c, +0xa0, +0xa4, +0xa8, +0xac, +0xb0 each hold a value V; the climb point for a section is pOption_50 + V, passed as
//   `this` to the per-section transform bio4.exe+0x25CD10 (reads this+0x1D8, calls bio4.exe+0x260F30). bio4.exe+0x25CD60 is the "section
//   done?" bool; bio4.exe+0x363240 is the conditional footstep-sound gate. Slot by state (decompilation): 0 -> +0x9c, 1 -> +0xa0 then +0xa4
//   (last), 2 -> +0xa4 (last), 0xA -> +0xa8, 0xB -> +0xac, 0xC -> +0xb0; i.e. [start-up, step-up, top, start-down, step-down, bottom].
//   +0x448 runs the section height, +0x428 the remaining-sections counter.
class cPlayer : public cEm
{
public:
	float m_Work0_408;
	float m_Work1_40C;
	float plunk_deltaTimeRelated_410;
	float plunk_field_414;
	float m_Work4_418;
	float plunk_field_41C;
	float plunk_field_420;
	float plunk_field_424;
	int32_t m_Work0_428;
	int32_t m_Work1_42C;
	int32_t m_Work2_430;
	int32_t m_Work3_434;
	int32_t m_Work4_438;
	float m_Work5_43C;
	int32_t m_Work6_440;
	int32_t m_Work7_444;
	float m_Fwork0_448;
	Vec m_VecWork0_44C;
	Vec m_VecWork1_458;
	uint32_t m_Flag_464;
	uint32_t stat_468;
	uint32_t* m_MotTbl_46C;
	uint32_t* m_MotTbl2_470;
	MOTION_INFO m_SubMot_474;
	float m_Frame_544;
	uint8_t plunk_field_548;
	uint8_t m_Hokan_549;
	uint8_t m_BbtnCnt_54A;
	float m_CmdTimer_54C;
	// Del Lago: vertical harpoon aim, stepped by the pad aim code (bio4.exe+0x4EF9D5..0x4EFC50).
	// Stick values it reads are at bio4.exe+0x85F788 / +0x85F78C, scaled by deltaTime while the spear is out
	float m_Blend_550;
	int32_t m_SeId_554;
	cEm* m_pEm_558;
	// Del Lago boat: +0x41C sway amplitude vector (x0.96 per tick), +0x428 / +0x430 sway phases
	// (+pi/10, +pi/9 per tick), updated at bio4.exe+0x4EA33D..0x4EA373
	cEm* m_pBoat_55C;
	cObj* m_pSpear_560; // the thrown harpoon, see objSpear.h
	// Also the sideways harpoon aim in the Del Lago fight
	float m_BoatPlDir_564;
	uint32_t m_GachaCtr_568;
	uint8_t m_SplashCtr_56C;
	uint8_t m_OCMode_56D;
	uint8_t m_EyeMode_56E;
	uint8_t m_BinoRno_56F;
	uint8_t m_ConDmFlag_570;
	uint8_t m_ConDm_Dummy_571;
	uint16_t m_ConDmTimer_572;
	Vec m_PosOldWater_574;
	YARARE_INFO m_Yarare_580[10];
	uint32_t m_pSatMask_788;
	void* pFuncAux_78C;
	struct PlEffRoom* m_pEffRoom_790;
	cEm* m_pBoss_794;
	uint32_t m_pBossRmf_798;
	Vec m_FallVec_79C;
	Vec m_JumpVec_7A8;
	// Ledge height difference of a gap jump (likely), see the gap jump note above
	float m_JumpAdjY_7B4;
	Vec m_ActCross_7B8;
	Vec m_ActNorm_7C4;
	uint32_t m_ActAttr_7D0;
	class cPlAlert* Alert_7D4;
	cPlWep* Wep_7D8;
	class cPlNeck* Neck_7DC;
	class cPlWaist* Waist_7E0;
	class cPlBody* Body_7E4;
	class cMental* Mental_7E8;
	class cPlForm* Form_7EC;
	class cPlPush* Push_7F0;
	cMotBase* MotBase_7F4;
	Vec pos_bak_7F8;
	LASER_TYPE laser_type_804;
	uint8_t JumpFallInProgress_mb_808;
	uint8_t pad_809[3];
	float m_invisi_rate_80C;
	uint32_t pc_func_810;

	BOOL subScrCheck()
	{
		return cPlayer__subScrCheck(this, nullptr);
	}
};
assert_size(cPlayer, 0x814);

enum LVADD
{
	LVADD_UPDATE = 0,
	LVADD_DIE = 1,
	LVADD_PL_DAMAGE = 2,
	LVADD_PL_BIG_DAMAGE = 3,
	LVADD_MISS_HANDGUN = 4,
	LVADD_MISS_SHOTGUN = 5,
	LVADD_MISS_GRENADE = 6,
	LVADD_MISS_SNIPER = 7,
	LVADD_MISS_MACHINEGUN = 8,
	LVADD_CRITICALHIT = 9,
	LVADD_RECOVERY = 0xA,
	LVADD_ESCAPEATTACK = 0xB,
	LVADD_EM_DAMAGE = 0xC,
	LVADD_EM_DIE = 0xD,
	LVADD_TIMECOUNT = 0xE,
	LVADD_NUM = 0xF
};

namespace bio4
{
	extern void(__cdecl* PlChangeData)();
};

