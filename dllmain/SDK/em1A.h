#pragma once
// cEm1A - the Zealot (castle Ganado crossbow wielder).
//
// Sized like every cEm class: created in the same cEmMgr (bio4.exe+0x7FCB04),
// whose m_blockSize_C is 0xE08 (verified in the binary), so the object is 0xE08.
//
// Identity (confirmed in-game 2027-01-01, in the in-game Em Manager and in a
// deployed EmMgrPtr() poll that logged 4179 Zealot lines):
//   - enemy type = em->type_101 (offset 0x101) == 7.  NOT offset 0x2 (that
//     returns 0xb1/0xb2 for real enemies - unrelated data).
//   - flags 0x2002077, routine "01 21 03 00", 37 parts (in-game Em Manager).
//   - EmMgrPtr() (Game.h) is a valid live pool from a background thread
//     (count=75 at the Ganado crossbow area); get(i) = array + i*0xE08.
//
// Relationship to the crossbow "ball of light" bug (see re4-bolt-flame skill):
//   The Zealot WIELDS the crossbow, but the crossbow itself is a SEPARATE model
//   (cObjAdaBow / "Wep50", a cObjWep derivative) - it is NOT one of the cEms in
//   this pool. The loaded-bolt flame "ball of light" was investigated on the
//   Zealot's own light block (cLightInfo at em+0x164, cModelState at em+0x30C,
//   both inherited from cModel) and NONE of it drove the visual:
//     - cLightInfo pLight_30[8]: all 8 pointers enable=0x00 / kind=0.
//     - cLightInfo Radius_70 (clamped to 200) and Size_64/68 (clamped to 100):
//       orb persisted in-game.
//     - cModelState m_LightPow_C: constant 1.000 (not growing).
//   So the orb is on the crossbow's OWN model light block (or a post-process
//   bloom pass), not on the Zealot. The crossbow object's cLightInfo/cModelState
//   have NOT yet been inspected - that is the top remaining suspect.
//
// No cEm1A-specific confirmed offsets beyond cEm/cModel; the rest is unverified
// gap (0xE08 slot, same as cEm18/cEmBoat/cEmDoor/cEmRack).
//
// NOTE: vtable / move function for cEm1A NOT yet confirmed (RTTI route is a
// dead-end on this stripped binary - see re4-bolt-flame skill). Do not fill the
// emunk_ gap with guesses.

#include <cstddef>
#include "basic_types.h"
#include "em.h"

class cEm1A : public cEm
{
public:
    // cEm ends at 0x408; cEm1A-specific region is unverified (same 0xE08 slot).
    // Inherited from cModel (already in model.h):
    //   LightInfo_164 (cLightInfo, +0x164) - per-model light block.
    //   State_30C     (cModelState, +0x30C) - m_LightFlag_4 / m_LightPow_C.
    uint8_t emunk_408[0xE08 - 0x408];
};

assert_size(cEm1A, 0xE08);
