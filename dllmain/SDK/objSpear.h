#pragma once
#include <cstddef>
#include "basic_types.h"
#include "obj.h"

// The thrown harpoon in the Del Lago fight (cPlayer::m_pSpear_560, object id 0x1B). Class and field names are estimates.
// Thrown by bio4.exe+0x324DF0 (sets the velocity, routine 1.5), flies in bio4.exe+0x325980.
class cObjSpear : public cObj
{
public:
	uint8_t spearunk_32C[0x370 - 0x32C];
	Vec velocity_370; // units per 30 FPS frame, y loses 15 per frame
};
static_assert(offsetof(cObjSpear, velocity_370) == 0x370, "cObjSpear");
