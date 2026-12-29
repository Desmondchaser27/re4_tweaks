#pragma once
#include <cstddef>
#include "basic_types.h"
#include "em.h"

// Door entity (em id 0x51). Field names are estimates. Sized as the enemy manager slot, like cEmRack.
class cEmDoor : public cEm
{
public:
	uint8_t emunk_408[0x40C - 0x408];
	int32_t timer_40C; // tick count of the swing / settle (20) and short waits (7, 2)
	int32_t timer_410; // 1 tick wait
	uint8_t emunk_414[0xE08 - 0x414];
};
assert_size(cEmDoor, 0xE08);
static_assert(offsetof(cEmDoor, timer_40C) == 0x40C, "cEmDoor");
static_assert(offsetof(cEmDoor, timer_410) == 0x410, "cEmDoor");
