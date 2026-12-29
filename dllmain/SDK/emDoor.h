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
	// Knocked down door (kicked barred door, e.g. room R201): routine bio4.exe+0x1CB190, state byte +0xFE
	// (1 = falling, 2 = landed, 3 = shake). ang_A0.x is the fall angle, ends at +/- pi/2
	float fallSpeed_414; // radians per 30 FPS tick, gains 1 degree per tick
	uint8_t emunk_418[0x845 - 0x418];
	uint8_t fallDir_845; // 1 = falls towards negative angles
	uint8_t emunk_846[0xE08 - 0x846];
};
assert_size(cEmDoor, 0xE08);
static_assert(offsetof(cEmDoor, timer_40C) == 0x40C, "cEmDoor");
static_assert(offsetof(cEmDoor, timer_410) == 0x410, "cEmDoor");
static_assert(offsetof(cEmDoor, fallSpeed_414) == 0x414, "cEmDoor");
static_assert(offsetof(cEmDoor, fallDir_845) == 0x845, "cEmDoor");
