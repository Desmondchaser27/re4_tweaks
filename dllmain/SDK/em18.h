#pragma once
// cEm18 - the shop merchant.
//
// Sized like cEmBoat / cEmDoor / cEmRack: every cEm class is created in the same
// cEmMgr (bio4.exe+0x7FCB04), whose m_blockSize_C is 0xE08 (verified in the
// binary), so the merchant object is 0xE08 too.
//
// What's known (from the merchant knife-hit fix and the cloth work):
//   em+0x4B0  Be_flg - the "already hit" latch. The weapon-hit dispatch
//             (bio4.exe+0x373B0) skips a hit once bit 0x80 is set, but for the
//             merchant that bit is never set, so a single knife swing replays
//             the hurt sound once per 60 Hz frame. (Same field as em10.h
//             Be_flg_4B0; the merchant simply never gets the bit set.)
//   em+0x664  CLOTH_INFO - the merchant's coat: 27 parts, table bio4.exe+0xBFCE1C,
//             damping 0.8 / stretch 0.05 / 4 bundles / no wind. Set up once by
//             bio4.exe+0x1B0D30 and run every tick by bio4.exe+0x1B0E30, which
//             the merchant move (bio4.exe+0x82460) calls passing em+0x664.
//   The merchant dies in one knife hit: hp (cEm::hp_324) goes to 0 and the
//   state byte em+0xFC (cEm::Routine0) becomes Die (0x03).
//
// vtable bio4.exe+0xB0E344; move bio4.exe+0x82460; cloth vtable bio4.exe+0xB0EAC0.

#include <cstddef>
#include "basic_types.h"
#include "cloth.h"
#include "em.h"

class cEm18 : public cEm
{
public:
    // cEm ends at 0x408; cEm18-specific region starts here.
    uint8_t  emunk_408[0x4B0 - 0x408];
    uint32_t Be_flg_4B0; // bit 0x80 = "already hit" latch; never set for the merchant
    uint8_t  emunk_4B4[0x664 - 0x4B4];
    CLOTH_INFO cloth_664; // merchant coat (27 parts)
    uint8_t  emunk_6C4[0xE08 - 0x6C4];
};

assert_size(cEm18, 0xE08);
static_assert(offsetof(cEm18, Be_flg_4B0) == 0x4B0, "cEm18 Be_flg_4B0 offset changed");
static_assert(offsetof(cEm18, cloth_664) == 0x664, "cEm18 cloth_664 offset changed");
