#pragma once
#include "basic_types.h"
#include "em.h"

// Weapon enemy (held weapon). RTTI ?AVcEmWep@@.
// vtable 0x00b14ef4 (bio4.exe+0xb14ef4-0x400000).
// The Zealot's crossbow is a cEmWep: held via Zealot +0x610,
// id_100 = 82, type_101 = 0. Confirmed 2027-01-02 (ESP / EmMgr walk).
// Slot stride in the EmMgr array is 0xE08 (same as cEm1A slots).
// The weapon's own cLightInfo (model+0x164) is dead: mask=0x2,
// Size=2000, Radius=4000, all 8 pLight enable=0 -- not the orb driver.
class cEmWep : public cEm
{
public:
	// Layout past cEm (0xE08) not yet mapped; fields used so far are
	// inherited: id_100, type_101, emListIndex_3A0.
};
