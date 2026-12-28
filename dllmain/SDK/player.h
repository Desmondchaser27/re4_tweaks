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
// Address legend for the hex numbers in these comments: they are absolute virtual addresses in bio4.exe (the Steam 2007 / Ultimate HD exe these were read from), the
// same numbers a debugger shows. The image base is 0x400000, so the offset from the base is address - 0x400000 (function 0x677FE0 = bio4.exe+0x277FE0); the base is
// already included, never add it again. Windows and Wine/Proton load the exe at that base, so the numbers are the same on both. 0x40xxxx-0x9Fxxxx are code (functions; the
// small 0x40xxxx ones are mostly jump thunks to the real function); 0xB0xxxx-0xB2xxxx are read-only data (vtables, float/double constants, jump tables); 0xC0xxxx-0xC6xxxx are
// global variables and static tables. Numbers such as 0x62914D0 or 0x63E67F0 are heap objects seen in one run and change per run. "+0x1C" style numbers are offsets inside a struct.
// - The game's player pointer is a global variable (in the game's data at 0xC537D4) that holds the cPlayer*; PlayerPtr() reads it.
// - vtable (a table of function pointers in read-only data) at 0xB26404: slot 4 (move/update per tick) function 0x40E20A -> thunk -> function 0x763DE0 (confirmed address, size 1245 bytes, estimate of the role);
//   slot 21 (motion update) function 0x40274D -> function 0x754330 -> thunk 0x40889B -> function 0x680570 (model update; it uses the three CLOTH_INFO global structs at 0xC62E98 / 0xC63198 / 0xC62F58).
//   0x680570 calls the keyframe/pose functions 0x677FE0 and 0x674BA0 (also 0x676710), which are the cloth motion routines taking a CLOTH_INFO (cloth.h).
// - Leon's jacket and hair are cloth parts of the model (cParts cloth variant, model.h) at chain indices 66, 67, 69, 71, 73, 75, 77, 79, 81, 83, 85, 87, 88, 90,
//   92, 94, 96, 98, 100, 102, 104, 106, 108 and 109 (walk childParts_F4 then nextParts_F4; confirmed from pose differences at 30 vs 120 FPS).
//   The CLOTH_INFO global structs used (absolute addresses in the game's data) are at 0xC62E98 (Flag 0x100), 0xC62F58 (Flag 0x302, part ids 65 to 85) and 0xC63198 (Flag 0x100, part ids 29 and 30 = the side packs
//   on each side of the torso, confirmed from the Quarry logs). Parts 0-65 are the animated skeleton and match at all frame rates.
// - Leon's stop is the same at every frame rate: the jog motion ends and the idle motion starts (motion frame back to 0) with the root speed dropping to 0 in one tick (confirmed).
// - The primary motion record is Motion_1D8 (MOTION_INFO, cModel) and a second one is at +0x2A8 (pMotionB_2A8); both advance by 0.25 frames per tick at 120 FPS (confirmed).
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
	float m_Blend_550;
	int32_t m_SeId_554;
	cEm* m_pEm_558;
	cEm* m_pBoat_55C;
	cObj* m_pSpear_560;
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

