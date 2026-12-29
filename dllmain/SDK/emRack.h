#pragma once
#include "basic_types.h"
#include "em.h"

// Window racks: the bookcases pushed in front of windows (for example in the village cabin with Luis). Offsets as in etcObj.h: bio4.exe+0x<offset>.
// RTTI name cEmRack, vtable bio4.exe+0x714F54, constructor bio4.exe+0x1AFA00 (and a placement-new form at bio4.exe+0x1B0270),
// set up by the function bio4.exe+0x1D5270 (guess: ESetRack), looked up by bio4.exe+0x21CDE0 (getRoomEtcRack).
// move() (bio4.exe+0x1D56C0): damage check bio4.exe+0x1D48D0, then the r_no_0 table at bio4.exe+0x8006D8, then bio4.exe+0x1D4FD0.
// r_no_0 == 1 dispatches on r_no_1 (table bio4.exe+0x8006EC): 0 idle, 1 topple (bio4.exe+0x1D3FA0), 2 break (bio4.exe+0x1D4D20),
// 3 hit shake (bio4.exe+0x1D4120).
// Inherited fields it uses: hp_324 (set to 1000), m_DmgInfo_328 (m_Flag_4 = hit pending, m_Wep_6 = what hit it); cModel::type_101 is the rack type (1-5).
// Field names are estimates.
// The size is the enemy manager's slot size (m_blockSize_C of the cEmMgr at bio4.exe+0x7FCB04), which every cEm class is created in.
class cEmRack : public cEm
{
public:
	uint32_t zero_408;          // setup writes 0
	float shakeTime_40C;        // hit shake time left, in 30 FPS frames
	float toppleSpeed_410;      // radians per tick, added to the part angle while toppling
	float size_414;             // 0x414-0x41C: set from the rack type, used to build the hit boxes and collision (guess: dimensions)
	float size_418;
	float size_41C;
	YARARE_INFO yarare_420[4];  // hit boxes added at setup
	float unk_4F0;              // 1.0 for type 1, else 0; a hit starts the shake once it is <= 0
	uint32_t zero_4F4;          // setup writes 0
	void* pCollision_4F8;       // 0x4F8-0x500: created and switched on while the rack has hit points (guess: collision objects)
	void* pCollision_4FC;
	void* pCollision_500;
	uint8_t effectId_504;       // used by the hit, move and break effects; 0xFF = none
	uint8_t saveFlagNo_505;     // per-room flag number; if bit 0 of that flag is set, the rack starts with 0 hit points
	uint8_t emunk_506[0xDF8 - 0x506]; // not used by any rack function read so far
	uint8_t flags_DF8;          // setup writes 0; bits 0x10 / 0x20 are used by other classes' code too
	uint8_t emunk_DF9[0xE08 - 0xDF9];
};
assert_size(cEmRack, 0xE08);
