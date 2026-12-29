#pragma once
#include <cstddef>
#include "basic_types.h"
#include "em.h"

// Ashley (and other companion characters). Only the hiding place fields are known; names are estimates.
// Declared on cEm: whether it derives from cPlayer is unknown, and these offsets mean something else on cPlayer.
// Routine bio4.exe+0x359470 switches on r_no_2_FE (jump table bio4.exe+0x359D58): 0xB lines up to climb in, 0xE / 0xF climb out.
class cSubChar : public cEm
{
public:
	uint8_t emunk_408[0x564 - 0x408];
	float enterStep_564; // sideways distance per tick while lining up
	uint8_t emunk_568[4];
	float exitTimer_56C;
	float enterTimer_570;
	uint8_t emunk_574[0xE08 - 0x574];
};
assert_size(cSubChar, 0xE08);
static_assert(offsetof(cSubChar, enterStep_564) == 0x564, "cSubChar");
static_assert(offsetof(cSubChar, enterTimer_570) == 0x570, "cSubChar");
