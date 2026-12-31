#pragma once
#include "basic_types.h"

// Effect ("Esp") pool. Class and field names are estimates.
// Some effects only emit: the Del Lago crosshair entry emits five sprite objects (circle and 4 bars at +-15)
// on its 30FPS update, through bio4.exe+0x20B243 (emit) and bio4.exe+0x202FD4 (sprite allocation).
// Sprite objects are 0x168 bytes with their position at +0x34; move those to move what is drawn.
// Pool: entry pointer at bio4.exe+0x854A50, entry count at bio4.exe+0x854A54, stride 0xD0.
// Spawn: bio4.exe+0x216170 (wrapper function) -> bio4.exe+0x215B90 (fills the entry, keeps its pointer at [ebp+0x18]).
// Slot allocators: bio4.exe+0x207E90 (searches from the first entry), bio4.exe+0x207D90 (from the last),
// both reached through function bio4.exe+0x20B310, which writes +0x0..+0xC.
struct cEspEntry
{
	uint16_t m_field_0;
	uint8_t m_id_2; // effect id (0x35 = Del Lago harpoon crosshair, also water effects in that fight)
	uint8_t m_field_3;
	uint32_t m_field_4;
	uint32_t m_field_8;
	uint8_t m_field_C;
	uint8_t pad_D[3];
	uint8_t be_flag_10; // bit 0 = alive
	uint8_t m_field_11; // set to 0x10 on spawn
	uint8_t pad_12[6];
	void* m_pData_18; // spawn template
	void* m_pParent_1C;
	uint32_t m_ParentValue_20; // copied from parent +0xF8
	uint16_t m_field_24;
	uint8_t m_field_26;
	uint8_t m_SpawnFlags_27; // bit 1 = a position was passed to the spawn
	uint16_t m_field_28; // spawn argument, or template +0xA when it's -1
	uint8_t pad_2A[2];
	uint32_t m_Random_2C;
	Mtx m_mat_30; // translation follows m_pos_60, only on the 30 Hz step; not what is drawn for emitters
	Vec m_pos_60; // screen coordinates for the crosshair
	Vec m_vec_6C;
	uint8_t m_SpawnData_78[0x1C];
	uint8_t* m_pSpawnData_94;
	uint8_t pad_98[0x38];
};
assert_size(cEspEntry, 0xD0);

// Drawn sprite object, allocated for an emitter (see above). Used by the harpoon crosshair and the laser sight dot.
// Layout confirmed 2026-12-31 by decompiling the sprite update loop 0x5E5EB0 (manager *0xC53660,
// array +0xC5E0, count +0xC5E8, stride 0x168) and the animated-sprite vtable 0x00b15948
// ([0]=0x403215 ctor, [1]=0x40a02e Update (self-kill gate only - does NOT set size), [3]=0x4098c2 dtor).
struct cEspSprite
{
	void* m_vtable_0; // 0x00b15948 for animated sprites
	uint8_t emunk_4[0x05 - 0x04];
	uint8_t m_active_5; // bit0 = alive; the 0x5E5EB0 loop clears it (&0xfc) on kill
	uint8_t emunk_6[0x20 - 0x06];
	uint32_t m_flags_20; // bit 0x1000000 = dynamic (updated every tick, not just the 30 Hz step)
	uint32_t m_parent_24; // parent model node/object (NULL = root); crossbow bolt-flame = the bolt-tip node
	uint32_t m_kind_28; // effect/sprite kind id
	uint32_t m_worldid_2C;
	uint8_t emunk_30[0x34 - 0x30];
	Vec m_pos_34; // screen position for the crosshair, world position for the laser dot
	uint8_t emunk_40[0x64 - 0x40];
	float m_size_64; // set ONCE at allocation by the spawner (base byte x DAT_00c1ad30), NOT animated per frame
	uint8_t emunk_68[0x74 - 0x68];
	float m_width_74;
	float m_height_78;
	uint8_t emunk_7C[0xFB - 0x7C];
	uint8_t m_check_0FB; // == 0x08 in the 0x5E5EB0 loop (forces an update on non-30 Hz ticks)
	uint8_t emunk_0FC[0x168 - 0x0FC];
};
assert_size(cEspSprite, 0x168);
