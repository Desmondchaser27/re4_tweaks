#pragma once
#include <cstddef>
#include "basic_types.h"
#include "em.h"

// The Del Lago boat (cPlayer::m_pBoat_55C). Class and field names are estimates. Sized as the enemy manager slot.
// Updated at bio4.exe+0x4EA33D..0x4EA373.
class cEmBoat : public cEm
{
public:
	uint8_t emunk_408[0x41C - 0x408];
	Vec swayAmp_41C; // multiplied by 0.96 every tick
	float swayPhase_428; // + pi/10 every tick
	uint8_t emunk_42C[4];
	float swayPhase_430; // + pi/9 every tick
	uint8_t emunk_434[0xE08 - 0x434];
};
assert_size(cEmBoat, 0xE08);
static_assert(offsetof(cEmBoat, swayAmp_41C) == 0x41C, "cEmBoat");
static_assert(offsetof(cEmBoat, swayPhase_430) == 0x430, "cEmBoat");
