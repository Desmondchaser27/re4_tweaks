#include <limits>
#include <cmath>
#include <iostream>
#include <map>
#include <unordered_map>
#include <vector>
#include "dllmain.h"
#include "Game.h"
#include "Settings.h"
#include "SDK/emBoat.h"
#include "SDK/emDoor.h"
#include "SDK/emRack.h"
#include "SDK/em18.h"
#include "SDK/esp.h"
#include "SDK/etcObj.h"
#include "SDK/objSpear.h"
#include "SDK/scriptTask.h"
#include "SDK/subChar.h"

uint32_t ModelForceRenderAll_EndTick = 0;

// Called by AddOtModelPosRadius to check if model is in view of camera
bool(*collision_sphere_hexahedron)(void*, void*);
bool collision_sphere_hexahedron_Hook(void* a1, void* a2)
{
	if (ModelForceRenderAll_EndTick > GlobalPtr()->frameCounter_530C)
		return true;
	return collision_sphere_hexahedron(a1, a2);
}

void(*NowLoadingOff)();
void NowLoadingOff_Hook()
{
	NowLoadingOff();

	// Enable model hack for 1 tick after loading
	// Forces game to fully process all models (rendering etc)
	// Without this game could lag significantly when many newly-seen models are on screen
	// By forcing this processing for all models, it seems something is cached
	// which stops lag from occurring when the models are viewed later on
	// (by enabling this hack after load screen, the player will also view any perf drop from it as part of loading too :)
	if (re4t::cfg->bPrecacheModels)
		ModelForceRenderAll_EndTick = GlobalPtr()->frameCounter_530C + 1;
}

// QLOC dun goofed this one. This function is supposed to handle the opening of generic boxes/chests in the game.
// It handles both chests that are opening, and chests that are already open (if you save the game after opening one, for exemple.)
// Apparently they thought  it only handled chests that are opening, and applied GlobalPtr()->deltaTime_70 to correct the speed at higher fps,
// but they also applied it to the section of the function that sets up the position of boxes that are already open. This means that open chests would
// only by open half-way through at 60 fps, and even less at higher fps.
// Instead of hooking every single wrong multiplication here (there are many), we just temporarily 
// overwrite deltaTime_70 itself to 1 for the duration of the function, and restore it once it is done.
void(__cdecl* OpenBoxMain_orig)(int type, bool openedFlag, __int16 seId, int smdId0, int smdId1, int itemAtNo0);
void __cdecl OpenBoxMain_hook(int type, bool openedFlag, __int16 seId, int smdId0, int smdId1, int itemAtNo0)
{
	static float deltaTimeBackup = 1.0f;

	// Temporarily overwrite deltaTime_70 if openedFlag is set
	if (openedFlag)
	{
		deltaTimeBackup = GlobalPtr()->deltaTime_70;
		GlobalPtr()->deltaTime_70 = 1.0f;
	}

	OpenBoxMain_orig(type, openedFlag, seId, smdId0, smdId1, itemAtNo0);

	// Restore deltaTime_70
	if (openedFlag)
		GlobalPtr()->deltaTime_70 = deltaTimeBackup;
}

// The game's menu input code (hold-to-repeat for D-pad/stick/keys) only knows about 30 and 60 FPS.
// It checks for exactly 60 to pick a code path, and uses 10/20 frames (30/60 FPS) as the repeat delays.
// At 120 FPS it would fall into the 30FPS path with 20 frame delays, making menu movement 2-3x too fast.
static int __cdecl InputFrameRate_Hook()
{
	int fps = GetGameVariableFrameRate();
	return fps >= 120 ? 60 : fps; // 120FPS uses the 60FPS code path
}

// ----- Debug trace of the game's sound effect player (SndSePlay), enabled by VerboseLog -----
// Used to find game code that fires sounds on every frame instead of once, which gets worse as the frame rate goes up.
static uint8_t* SePlay_trampoline = nullptr;

static void __cdecl SePlay_Trace(const uint32_t* stack)
{
	// stack[0] = return address, stack[1] = SND_SE* argument
	const uint32_t* pse = (const uint32_t*)stack[1];
	if (!pse)
		return;

	// Walk the stack for likely return addresses (an address in the game's code with a call right before it), to see who
	// started the sound, since the direct caller is only the game's sound request dispatcher
	char callers[160] = "";
	int found = 0;
	// Never read past the top of this thread's stack
	const uint32_t* stackTop = (const uint32_t*)((NT_TIB*)NtCurrentTeb())->StackBase;
	for (int i = 2; i < 96 && found < 5 && (stack + i) < stackTop; i++)
	{
		uint32_t v = stack[i];
		if (v < 0x401000 || v > 0xB00000)
			continue;
		const uint8_t* p = (const uint8_t*)v;
		if (p[-5] == 0xE8 || p[-6] == 0xFF || p[-2] == 0xFF)
		{
			char tmp[16];
			sprintf_s(tmp, "%x ", v);
			strcat_s(callers, tmp);
			found++;
		}
	}

	spd::log()->info("[SeTrace] frame {} fps {} dt {:.3f} | se: {:#x} {:#x} {:#x} | via {}",
		GlobalPtr()->frameCounter_530C, GetGameVariableFrameRate(), GlobalPtr()->deltaTime_70, pse[0], pse[1], pse[2], callers);
}

static void __declspec(naked) SePlay_Stub()
{
	__asm
	{
		pushad
		pushfd
		lea eax, [esp + 0x24] // return address, then the arguments
		push eax
		call SePlay_Trace
		add esp, 4
		popfd
		popad
		jmp dword ptr[SePlay_trampoline]
	}
}

// Second trace: the game's sound request function (called by gameplay code, unlike SndSePlay which a sound thread runs)
static uint8_t* SeCall_trampoline = nullptr;

static void __cdecl SeCall_Trace(const uint32_t* stack)
{
	spd::log()->info("[SeCall] frame {} fps {} | caller {:x} | args {:#x} {:#x} {:#x} {:#x} {:#x} {:#x}",
		GlobalPtr()->frameCounter_530C, GetGameVariableFrameRate(), stack[0], stack[1], stack[2], stack[3], stack[4], stack[5], stack[6]);
}

static void __declspec(naked) SeCall_Stub()
{
	__asm
	{
		pushad
		pushfd
		lea eax, [esp + 0x24]
		push eax
		call SeCall_Trace
		add esp, 4
		popfd
		popad
		jmp dword ptr[SeCall_trampoline]
	}
}

// Sound request queue allocator hook.
// An animation event (footstep, door kick, etc.) queues its sound whenever the animation sits on the event's frame. At
// 120 FPS the animation only advances 0.25 of a frame per tick, so the same event is found on several ticks in a row and
// its sound is queued 2-3 times (very loud). The queue's slot allocator returns NULL when it can't give a slot, so every
// caller already handles that: refuse a request that comes from the same call chain as one accepted less than one
// animation frame (fps/30 ticks) ago.
static uint8_t* SeAlloc_trampoline = nullptr;
static uint8_t SeAlloc_suppress = 0;

struct SeAllocHistory
{
	uint32_t sig = 0;
	uint32_t frame = 0;
};
static SeAllocHistory s_seAllocHistory[64];

static uint8_t __cdecl SeAlloc_Filter(const uint32_t* stack)
{
	const uint32_t* stackTop = (const uint32_t*)((NT_TIB*)NtCurrentTeb())->StackBase;
	uint32_t calls[8] = {};
	char callers[200] = "";
	int found = 0;
	for (int i = 1; i < 128 && found < 8 && (stack + i) < stackTop; i++)
	{
		uint32_t v = stack[i];
		if (v < 0x401000 || v > 0xB00000)
			continue;
		const uint8_t* p = (const uint8_t*)v;
		if (p[-5] == 0xE8 || p[-6] == 0xFF || p[-2] == 0xFF)
		{
			calls[found++] = v;
			char tmp[16];
			sprintf_s(tmp, "%x ", v);
			strcat_s(callers, tmp);
		}
	}

	const uint32_t frame = (uint32_t)GlobalPtr()->frameCounter_530C;
	const uint32_t window = CurrentFrameRate() / 30; // ticks in one animation frame

	uint32_t sig = 2166136261u; // FNV-1a over the call chain
	for (int i = 0; i < found; i++)
		sig = (sig ^ calls[i]) * 16777619u;

	bool suppress = false;
	if (false && window > 2) // old chain based sound suppression, superseded by AnimEventRepeatFix
	{
		SeAllocHistory& h = s_seAllocHistory[sig & 63];
		if (h.sig == sig && frame >= h.frame && frame - h.frame < window)
			suppress = true;
		else
		{
			h.sig = sig;
			h.frame = frame;
		}
	}

	static constexpr bool kLogSeAlloc = true; // noisy, only active with VerboseLog while investigating sounds
	static int s_logged = 0;
	if (kLogSeAlloc && re4t::cfg->bVerboseLog && s_logged < 3000)
	{
		s_logged++;
		float motFrame = -1, seqFrame = -1;
		if (cPlayer* player = PlayerPtr())
		{
			motFrame = player->Motion_1D8.Mot_frame_24;
			seqFrame = player->Motion_1D8.Seq_frame_B8;
		}
		spd::log()->info("[SeAlloc] frame {} fps {} | {} | player mot {:.2f} seq {:.2f} | sig {:08x} | via {}",
			frame, GetGameVariableFrameRate(), suppress ? "SUPPRESSED" : "ok", motFrame, seqFrame, sig, callers);
	}

	return suppress ? 1 : 0;
}

static void __declspec(naked) SeAlloc_Stub()
{
	__asm
	{
		pushad
		pushfd
		lea eax, [esp + 0x24]
		push eax
		call SeAlloc_Filter
		add esp, 4
		mov byte ptr[SeAlloc_suppress], al
		popfd
		popad
		cmp byte ptr[SeAlloc_suppress], 0
		jne refuse
		jmp dword ptr[SeAlloc_trampoline]
	refuse:
		xor eax, eax
		ret
	}
}

static void SeAlloc_Install()
{
	// test byte ptr [Snd_ctrl_work.flags], 10h / jnz / mov eax, [push_idx] / imul eax, 0B00h
	auto pattern = hook::pattern("F6 05 ? ? ? ? 10 75 26 A1 ? ? ? ? 69 C0 00 0B 00 00");
	if (pattern.count_hint(1).empty())
	{
		spd::log()->info("{} -> pattern not found", __FUNCTION__);
		return;
	}

	uint8_t* func = pattern.get(0).get<uint8_t>(0);
	SeAlloc_trampoline = (uint8_t*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if (!SeAlloc_trampoline)
		return;

	memcpy(SeAlloc_trampoline, func, 7);
	SeAlloc_trampoline[7] = 0xE9;
	*(int32_t*)(SeAlloc_trampoline + 8) = int32_t((func + 7) - (SeAlloc_trampoline + 12));
	injector::MakeJMP(func, SeAlloc_Stub, true);
	spd::log()->info("{} -> sound request queue hook applied", __FUNCTION__);
}

// seq is the motion sequencer embedded in an enemy at +0x1D8; true when that enemy is a Ganado in one of the obstacle climb or jump routines.
static bool ClimbingGanado(const uint8_t* seq)
{
	const cModel* em = (const cModel*)(seq - offsetof(cModel, Motion_1D8));
	if (IsBadReadPtr(&em->guid_F8, 0x10))
		return false;
	const uint8_t r1 = em->r_no_1_FD;
	return IsGanado(em->id_100) && em->r_no_0_FC == 1 && (r1 == 60 || r1 == 61 || r1 == 63 || r1 == 67 || r1 == 68);
}

// Ganado climb collision fix.
// A Ganado climbing over an obstacle (routines 1.60 / 1.61 / 1.63 / 1.67) is carried by its animation's root motion. The world
// collision step that runs after every tick (0x40E2A0, called from the Ganado update at 0x45B333) pushes it back out of the obstacle.
// At 30 FPS each tick moves it about 25 units and it clears the obstacle; at 120 FPS each tick moves it a quarter as far and the
// push-back cancels nearly all of the movement, so it never gets over (60 FPS is affected the same way, less so). While the climb
// window is active (event flag 0x20000 in +0x4B0) skip that collision step for the enemy. 30 FPS is left exactly as it was.
typedef void(__fastcall* GanadoCollisionFn)(void*, void*, void*, int);
static GanadoCollisionFn GanadoCollisionOrig = nullptr;
static void __fastcall GanadoCollisionHook(void* mgr, void* edx, void* em, int arg)
{
	cEm10* ganado = (cEm10*)em;
	if (re4t::cfg->bFixEnemyBehaviorAtHigherFPS && GlobalPtr()->deltaTime_70 < 1.0f && em && !IsBadReadPtr(&ganado->Be_flg_4B0, 4) &&
		ClimbingGanado((uint8_t*)em + offsetof(cModel, Motion_1D8)) && (ganado->Be_flg_4B0 & 0x20000))
		return;
	GanadoCollisionOrig(mgr, edx, em, arg);
}
static void GanadoClimbCollisionFix()
{
	auto pattern = hook::pattern("6A 00 56 E8 ? ? ? ? D9 86 9C 00 00 00 51 D8 A6 18 01 00 00");
	if (pattern.count_hint(1).empty())
	{
		spd::log()->info("{} -> pattern not found", __FUNCTION__);
		return;
	}
	uint8_t* call = pattern.get(0).get<uint8_t>(3);
	GanadoCollisionOrig = (GanadoCollisionFn)(call + 5 + *(int32_t*)(call + 1));
	injector::MakeCALL(call, GanadoCollisionHook, true);
	spd::log()->info("{} -> Ganado climb collision skipped while climbing above 30 FPS", __FUNCTION__);
}

// Animation event repeat fix.
// The animation sequencer (0x65FC30) copies the current key's entry (+0xAC, includes the event id byte that footsteps, door
// kicks, hay pickups, enemy swings etc. consume and clear) into +0xB0 on EVERY tick. At 30 FPS the key changes every tick, so
// each event is seen once. At 60/120 FPS the key stays the same for 2/4 ticks, the event gets re-armed each of those ticks
// and its sound plays 2-4 times. Only copy it again when the key entry has changed since the last copy for that sequencer.
// Kick choice fix.
// A stunned Ganado offers Leon the forward kick while bit 30 of em+0x4B0 is set, and the roundhouse kick otherwise. The bit is
// cleared every tick and set again from an animation event bit in em+0x28B. AnimEventRepeatFix clears event bits on the ticks
// that repeat a key, so at 60/120 FPS the bit was mostly off and the roundhouse was offered. Test the sequencer's unfiltered
// copy of the key entry (+0xAC, so em+0x287) at these two sites instead, which matches what the game sees at 30 FPS.
template <uint8_t EventBit>
struct StunKickEventTest
{
	void operator()(injector::reg_pack& regs)
	{
		cEm10* em = (cEm10*)regs.esi;
		const cModel* model = (const cModel*)regs.esi;
		// +0x28B is the copy the game reads, +0x287 the unfiltered one. With the option off, keep the original test.
		const int32_t& key = re4t::cfg->bFixEnemyBehaviorAtHigherFPS ? model->Motion_1D8.Seq_AC : model->Motion_1D8.Seq_old_B0;
		const uint8_t events = uint8_t(uint32_t(key) >> 24);
		if (events & EventBit)
			em->Be_flg_4B0 |= 0x40000000;
	}
};

template <uint8_t EventBit>
static void StunKickEventFix(const char* patternStr)
{
	auto pattern = hook::pattern(patternStr);
	if (pattern.count_hint(1).empty())
	{
		spd::log()->info("{} -> pattern not found (event bit {:#x})", __FUNCTION__, EventBit);
		return;
	}
	// test byte ptr [esi+28Bh], bit / jz / or dword ptr [esi+4B0h], 40000000h
	injector::MakeInline<StunKickEventTest<EventBit>>(pattern.get(0).get<uint8_t>(0), pattern.get(0).get<uint8_t>(19));
	spd::log()->info("{} -> stunned enemy kick fix applied (event bit {:#x})", __FUNCTION__, EventBit);
}

// Last event armed by each sequencer, and whether the current tick repeats it.
struct AnimEventSlot { const uint8_t* seq; uint16_t events; uint16_t pos; uint32_t frame; bool repeat; };
static AnimEventSlot s_animEventSlots[64];
static AnimEventSlot& AnimEventSlotFor(const uint8_t* seq) { return s_animEventSlots[((uintptr_t)seq >> 4) & 63]; }

// Event sound repeat fix.
// The repeat fix below has to leave the high event byte (em+0x28B) set on repeat ticks, but many of its bits also trigger
// sounds (swings, footsteps, ...), which then play 2-4 times at 60/120 FPS. Each `test byte ptr [reg+28Bh], bit` / `jz` whose
// block queues a sound is replaced with a call that reports the bit as clear on repeat ticks. Other readers are unaffected.
static bool __cdecl EventSoundBitSet(uint32_t bit, const uint8_t* em)
{
	const MOTION_INFO& motion = ((const cModel*)em)->Motion_1D8;
	if (!((uint32_t(motion.Seq_old_B0) >> 24) & bit))
		return false;
	const uint8_t* seq = (const uint8_t*)&motion;
	const AnimEventSlot& slot = AnimEventSlotFor(seq);
	return !(re4t::cfg->bFixSoundRepeat && slot.seq == seq && slot.repeat);
}

static void EventSoundRepeatFix(uintptr_t queueFn)
{
	auto pattern = hook::pattern("F6 ? 8B 02 00 00 ?");
	uint8_t* thunks = (uint8_t*)VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if (!queueFn || !thunks)
		return;

	int applied = 0;
	pattern.for_each_result([&](hook::pattern_match match) {
		uint8_t* test = match.get<uint8_t>(0);
		const uint8_t reg = test[1] & 7;
		if ((test[1] & 0xF8) != 0x80 || reg == 4 || applied >= 256) // test r/m8, imm8 with a plain register base
			return;

		// Find the jz that skips the block (a few flag-neutral instructions may sit in between)
		uint8_t* block = nullptr;
		uint8_t* end = nullptr;
		for (uint8_t* p = test + 7; p < test + 20 && !block; p++)
		{
			if (p[0] == 0x74)
				block = p + 2, end = block + (int8_t)p[1];
			else if (p[0] == 0x0F && p[1] == 0x84)
				block = p + 6, end = block + *(int32_t*)(p + 2);
		}
		if (!block || end <= block || end > block + 0x200)
			return;

		bool playsSound = false;
		for (uint8_t* p = block; p + 5 <= end && !playsSound; p++)
			playsSound = p[0] == 0xE8 && uintptr_t(p + 5 + *(int32_t*)(p + 1)) == queueFn;
		if (!playsSound)
			return;

		// pushad / push reg / push bit / call EventSoundBitSet / add esp, 8 / test al, al / popad / ret
		uint8_t* t = thunks + applied * 32;
		uint8_t code[] = { 0x60, uint8_t(0x50 + reg), 0x6A, test[6], 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x08, 0x84, 0xC0, 0x61, 0xC3 };
		*(int32_t*)(code + 5) = int32_t((uint8_t*)&EventSoundBitSet - (t + 9));
		memcpy(t, code, sizeof(code));
		injector::MakeNOP(test, 7, true);
		injector::MakeCALL(test, t, true);
		applied++;
	});
	spd::log()->info("{} -> {} sound event checks guarded", __FUNCTION__, applied);
}

static void AnimEventRepeatFix()
{
	auto pattern = hook::pattern("8B 91 AC 00 00 00 89 91 B0 00 00 00 8B 91 A8 00 00 00");
	if (pattern.count_hint(1).empty())
	{
		spd::log()->info("{} -> pattern not found", __FUNCTION__);
		return;
	}

	struct AnimEventCopy
	{
		void operator()(injector::reg_pack& regs)
		{
			MOTION_INFO* motion = (MOTION_INFO*)regs.ecx;
			const uint8_t* seq = (const uint8_t*)motion;
			const uint32_t entry = motion->Seq_AC;
			regs.edx = entry; // what the original code leaves in edx

			// +0xAC: low word = position inside the animation in 1/64 frame units (changes every tick), high word = event bytes of
			// the current key. Events show up on several ticks of the same key, with gaps, so tick counting can't be used:
			// a given event is re-armed only once the animation has moved a whole frame (64 units) past where it was last
			// armed. This depends on the animation position only, so it holds at any frame rate.
			AnimEventSlot& slot = AnimEventSlotFor(seq);

			if (slot.seq == seq)
				slot.repeat = false;

			if (!re4t::cfg->bFixSoundRepeat)
			{
				motion->Seq_old_B0 = entry; // fix switched off: original behavior
				return;
			}

			const uint16_t events = uint16_t(entry >> 16);
			const uint16_t pos = uint16_t(entry);
			const uint32_t frame = (uint32_t)GlobalPtr()->frameCounter_530C;

			if (events == 0)
			{
				motion->Seq_old_B0 = entry; // nothing to arm
				return;
			}

			const bool sameEventStillActive = slot.seq == seq && slot.events == events && frame > slot.frame && frame - slot.frame <= 64 &&
				pos >= slot.pos && uint16_t(pos - slot.pos) < 0x40;
			static int s_traced = 0;
			if (re4t::cfg->bVerboseLog && s_traced < 2500)
			{
				s_traced++;
				spd::log()->info("[AnimEvent] frame {} seq {:p} pos {:#06x} events {:#06x} {}", frame, (void*)seq, pos, events, sameEventStillActive ? "SKIPPED" : "armed");
			}

			if (sameEventStillActive)
			{
				slot.repeat = true;
				// Keep the position updating but don't re-arm the one-shot event. Only the low event byte (em+0x28A, footsteps etc.) is
				// cleared; some consumers never clear it, so a stale value would replay its sound every tick.
				// The high byte (em+0x28B) is left alone: the game reads its bits as state windows on every tick of the key (climbing,
				// jumping, landing checks, kick prompts), as it sees them at 30 FPS. Sounds triggered by those bits are handled by
				// EventSoundRepeatFix.
				motion->Seq_old_B0 = pos | (uint32_t(events & 0xFF00) << 16);
				return;
			}

			slot.seq = seq;
			slot.events = events;
			slot.pos = pos;
			slot.frame = frame;
			slot.repeat = false;
			motion->Seq_old_B0 = entry;
		}
	}; injector::MakeInline<AnimEventCopy>(pattern.get(0).get<uint8_t>(0), pattern.get(0).get<uint8_t>(12));

	spd::log()->info("{} -> animation event repeat fix applied", __FUNCTION__);
}

// Hit sounds that are queued from code that runs on every tick of an attack's active window (door kick, player kick):
// at 120 FPS that window spans 3-4 ticks, so the sound is queued again each tick. Play it once per animation frame instead.
// Only these specific call sites are touched, so no other sound can be affected.
typedef int(__cdecl* SeQueueFn)(int, int, int, int, int, int);
template <int Site>
struct HitSoundOnce
{
	static inline SeQueueFn orig = nullptr;
	static inline uint32_t lastFrame = 0;
	static inline int lastCue = -1;
	static inline int onlyBank = -1; // -1 = guard every sound from this site, otherwise only this bank/cue (for call sites shared with other sounds)
	static inline int onlyCue = -1;

	static int __cdecl Hook(int a1, int a2, int a3, int a4, int a5, int a6)
	{
		if (onlyBank >= 0 && (a1 != onlyBank || a2 != onlyCue))
			return orig(a1, a2, a3, a4, a5, a6);

		const uint32_t frame = (uint32_t)GlobalPtr()->frameCounter_530C;
		const uint32_t window = CurrentFrameRate() / 30;
		if (re4t::cfg->bFixSoundRepeat && window > 1 && lastCue == a2 && frame > lastFrame && frame - lastFrame < window)
			return 0;
		lastFrame = frame;
		lastCue = a2;
		return orig(a1, a2, a3, a4, a5, a6);
	}

	static void Install(const char* name, const char* pat, int bank = -1, int cue = -1)
	{
		onlyBank = bank;
		onlyCue = cue;
		auto pattern = hook::pattern(pat);
		if (pattern.count_hint(1).empty())
		{
			spd::log()->info("HitSoundOnce {} -> pattern not found", name);
			return;
		}
		uint8_t* call = pattern.get(0).get<uint8_t>(0);
		orig = (SeQueueFn)injector::GetBranchDestination(call).as_int();
		injector::MakeCALL(call, Hook, true);
		spd::log()->info("HitSoundOnce {} -> applied", name);
	}
};

// Same idea for every other sound that is queued on each tick of a short stretch of an animation. A request is dropped when the
// same call site already queued the same sound from the same emitter within the last 30 FPS frame.
struct SiteGuardState { uintptr_t ret; uintptr_t emitter; uint32_t sound; uint32_t lastFrame; };
static SiteGuardState s_siteGuards[1024];
static SeQueueFn s_siteGuardOrig = nullptr;

static bool __cdecl SiteGuard_ShouldDrop(uintptr_t ret, int bank, int cue, uintptr_t emitter)
{
	if (!re4t::cfg->bFixSoundRepeat)
		return false;

	const uint32_t frame = (uint32_t)GlobalPtr()->frameCounter_530C;
	const uint32_t window = CurrentFrameRate() / 30;
	const uint32_t sound = (uint32_t(bank) << 16) | uint16_t(cue);
	// A hash collision only replaces the older entry, so the worst case is one sound that isn't filtered
	SiteGuardState& st = s_siteGuards[((ret >> 1) ^ (emitter >> 4) ^ (emitter >> 14)) & 1023];
	const bool drop = window > 1 && st.ret == ret && st.emitter == emitter && st.sound == sound &&
		frame > st.lastFrame && frame - st.lastFrame < window;
	if (!drop)
		st = { ret, emitter, sound, frame };
	return drop;
}

// Transparent: some callers pass more than six arguments, so the stack is left exactly as the caller built it. A dropped
// request returns 0 without running the queue function (the caller removes its own arguments).
static volatile uint8_t s_siteGuardDrop = 0;
static void __declspec(naked) SiteGuard_Stub()
{
	__asm
	{
		pushad
		pushfd
		mov eax, [esp + 0x24]      // return address
		mov ebx, [esp + 0x24 + 4]  // first argument (the bank)
		mov ecx, [esp + 0x24 + 8]  // second argument (the cue)
		mov edx, [esp + 0x24 + 12] // third argument (the emitter)
		push edx
		push ecx
		push ebx
		push eax
		call SiteGuard_ShouldDrop
		add esp, 16
		mov byte ptr[s_siteGuardDrop], al
		popfd
		popad
		cmp byte ptr[s_siteGuardDrop], 0
		jne dropped
		jmp dword ptr[s_siteGuardOrig]
	dropped:
		xor eax, eax
		ret
	}
}

// Redirects a sound queue call to the guard. Calls that another fix has already redirected are left alone.
static bool SiteGuard_Guard(uint8_t* call)
{
	if (!s_siteGuardOrig || *call != 0xE8 || (SeQueueFn)injector::GetBranchDestination(call).as_int() != s_siteGuardOrig)
		return false;
	injector::MakeCALL(call, SiteGuard_Stub, true);
	return true;
}

static void SiteGuard_Install(const char* name, const char* pat, int callOffset)
{
	auto pattern = hook::pattern(pat);
	int applied = 0;
	pattern.for_each_result([&](hook::pattern_match match) {
		applied += SiteGuard_Guard(match.get<uint8_t>(callOffset));
	});
	spd::log()->info("SiteGuard {} -> {} call site(s) guarded", name, applied);
}

// Most animation sounds are played by code of the form "if (motion frame is within 0.3 of N) play sound". At 30 FPS that is
// true on one tick, at 60/120 FPS on up to 2/3 ticks, so the sound repeats. Rather than listing each sound, find every pair
// of compares of the motion frame (+0x290) against two constants 0.6 apart, and guard the sound calls in the block they control.
struct FrameCompare { uint8_t* start; uint8_t* block; uint8_t* skip; double limit; };

// Decodes "fnstsw ax / test ah, mask / jcc", a few flag-neutral instructions after a compare. Some functions also branch on an
// earlier integer compare between the fnstsw and the test (the ladder sounds do), so one jne is stepped over there.
static bool ReadFrameCompareBranch(uint8_t* p, FrameCompare& cmp)
{
	for (int i = 0; i <= 8; i++, p++)
	{
		if (p[0] != 0xDF || p[1] != 0xE0)
			continue;
		uint8_t* test = p + 2;
		if (test[0] == 0x75)
			test += 2;
		else if (test[0] == 0x0F && test[1] == 0x85)
			test += 6;
		if (test[0] != 0xF6 || test[1] != 0xC4)
			return false;
		uint8_t* j = test + 3;
		if (j[0] == 0x74 || j[0] == 0x75 || j[0] == 0x7A || j[0] == 0x7B)
			cmp.block = j + 2, cmp.skip = cmp.block + (int8_t)j[1];
		else if (j[0] == 0x0F && (j[1] == 0x84 || j[1] == 0x85 || j[1] == 0x8A || j[1] == 0x8B))
			cmp.block = j + 6, cmp.skip = cmp.block + *(int32_t*)(j + 2);
		else
			return false;
		return true;
	}
	return false;
}

static void AnimFrameSoundFix()
{
	uint8_t* base = (uint8_t*)GetModuleHandle(nullptr);
	const IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
	const IMAGE_SECTION_HEADER* text = IMAGE_FIRST_SECTION(nt); // the code section comes first
	uint8_t* begin = base + text->VirtualAddress;
	uint8_t* end = begin + text->Misc.VirtualSize;
	uint8_t* imageEnd = base + nt->OptionalHeader.SizeOfImage;

	// Reads the constant operand of "fld/fcomp dword|qword ptr [address]"
	auto readLimit = [&](const uint8_t* insn, double& limit) {
		const uint8_t* address = *(uint8_t* const*)(insn + 2);
		if (address < base || address > imageEnd - 8)
			return false;
		limit = (insn[0] == 0xDD || insn[0] == 0xDC) ? *(const double*)address : *(const float*)address;
		return true;
	};

	std::vector<FrameCompare> compares;
	for (uint8_t* p = begin + 32; p < end - 64; p++)
	{
		// ModRM with a 32 bit displacement from a plain register, displacement 0x290
		if (*(uint32_t*)(p + 2) != 0x290 || (p[1] & 0xC0) != 0x80 || (p[1] & 7) == 4)
			continue;
		const uint8_t op = p[0], reg = (p[1] >> 3) & 7;
		FrameCompare cmp;
		if ((op == 0xD8 || op == 0xDC) && reg == 3) // fcomp [frame], the constant is loaded shortly before
		{
			for (int back = 6; back < 20; back++)
			{
				uint8_t* q = p - back;
				if ((q[0] != 0xD9 && q[0] != 0xDD) || q[1] != 0x05)
					continue;
				cmp.start = q;
				if (readLimit(q, cmp.limit) && ReadFrameCompareBranch(p + 6, cmp))
					compares.push_back(cmp);
				break;
			}
		}
		else if ((op == 0xD9 || op == 0xDD) && reg == 0) // fld [frame], then fcomp constant
		{
			for (int fwd = 6; fwd < 20; fwd++)
			{
				uint8_t* q = p + fwd;
				if ((q[0] != 0xD8 && q[0] != 0xDC) || q[1] != 0x1D)
					continue;
				cmp.start = p;
				if (readLimit(q, cmp.limit) && ReadFrameCompareBranch(q + 6, cmp))
					compares.push_back(cmp);
				break;
			}
		}
	}

	int applied = 0;
	for (size_t i = 0; i + 1 < compares.size(); i++)
	{
		const FrameCompare& first = compares[i];
		const FrameCompare& second = compares[i + 1];
		if (second.start < first.block || second.start > first.block + 12)
			continue;
		if (fabs(fabs(first.limit - second.limit) - 0.6) > 0.001)
			continue;
		if (second.skip <= second.block || second.skip > second.block + 0x800 || second.skip > end - 5)
			continue;
		for (uint8_t* call = second.block; call + 5 <= second.skip; call++)
			applied += SiteGuard_Guard(call);
	}
	spd::log()->info("{} -> {} sound call(s) guarded", __FUNCTION__, applied);
}

static void HitSoundOnce_Install()
{
	HitSoundOnce<0>::Install("door kick", "E8 ? ? ? ? 83 C4 18 80 BF FF 00 00 00 00");
	HitSoundOnce<1>::Install("player kick A", "E8 ? ? ? ? 83 C4 18 0F B6 C3 48");
	HitSoundOnce<2>::Install("player kick B", "E8 ? ? ? ? D9 E8 83 C4 18 D8 9E 90");
}

// Merchant (cEm18) knife-hit throttle.
// The shop merchant dies in a single knife hit, yet the weapon-hit dispatch (FUN_004373b0) re-fires for every tick the
// knife stays overlapping him - the log shows the death sound (bank 8, cue 0x0E) queued on 9 consecutive frames, every
// one of them on the already-dead enemy (hp=0, r_no_0_FC = cEm::Routine0::Die). The enemy object carries no RTTI (its
// [em-4] slot is null), so the class name can't be used to gate. Instead: for a given enemy, let the first hit of a
// swipe through and drop the redundant re-hits within one swipe's worth of frames. A legitimate separate attack on any
// enemy lands well outside that window, so this can't swallow a real hit.
typedef int(__thiscall* MerchantHitFn)(void* thisptr, int arg1, int arg2);
static MerchantHitFn MerchantHitOrig = nullptr;

struct MerchantHitSlot { uintptr_t em; uint32_t frame; };
static MerchantHitSlot s_merchantHit = { 0, 0 };
static int s_mhtDropped = 0;

// true = drop this redundant hit, false = let it through (first hit of the swipe)
static bool MerchantHitGate(void* em)
{
	if (!re4t::cfg->bFixSoundRepeat || !em)
		return false;
	const uint32_t frame = (uint32_t)GlobalPtr()->frameCounter_530C;
	const uint32_t window = (CurrentFrameRate() / 30) * 16;         // ~one knife swipe
	if (s_merchantHit.em == (uintptr_t)em && frame > s_merchantHit.frame && frame - s_merchantHit.frame < window)
	{
		s_mhtDropped++;                                           // redundant hit in the same swipe
		if (s_mhtDropped <= 3 || (s_mhtDropped & 31) == 0)
			spd::log()->info("[MHT] em={} frame={} -> DROP (redundant, total dropped {})", (void*)em, frame, s_mhtDropped);
		return true;
	}
	s_merchantHit = { (uintptr_t)em, frame };
	return false;
}

// Replaces the game's `CALL FUN_0042c570` (the hit handler). Entry: ECX = enemy, [ESP]=ret, [ESP+4]=arg1, [ESP+8]=arg2.
// Tail-calls the original on the first hit (so its `ret` returns to the game with the stack exactly as the game set it)
// and simply drops the redundant hits within one swipe. Naked because the game passes `this` in ECX (__thiscall).
static void __declspec(naked) MerchantHitThrottle()
{
	__asm
	{
		pushad
		mov  eax, ecx
		push eax
		call MerchantHitGate
		add  esp, 4
		test al, al
		popad
		jnz  L_mht_drop
		jmp  [MerchantHitOrig]
	L_mht_drop:
		ret
	}
}

static void MerchantHitThrottle_Install()
{
	// F6 86 B0 04 00 00 80  TEST [esi+0x4B0],0x80   the "already hit" latch
	// 75 0B                 JNZ <skip the hit>
	// 6A 08                 PUSH 0x8
	// 50                    PUSH EAX
	// E8 ? ? ? ?            CALL FUN_0042c570       hit handler -> death sound
	// 83 C4 08              ADD ESP,0x8
	auto pattern = hook::pattern("F6 86 B0 04 00 00 80 75 0B 6A 08 50 E8 ? ? ? ? 83 C4 08");
	if (pattern.count_hint(1).empty())
	{
		spd::log()->info("{} -> pattern not found", __FUNCTION__);
		return;
	}
	uint8_t* call = pattern.get(0).get<uint8_t>(12);
	MerchantHitOrig = (MerchantHitFn)injector::GetBranchDestination(call).as_int();
	injector::MakeCALL(call, MerchantHitThrottle, true);
	spd::log()->info("{} -> merchant (cEm18) knife hit throttled to one per swipe", __FUNCTION__);
}

// Must run after EventSoundRepeatFix, which looks for direct calls to the queue function
static void SoundRepeatGuards_Install()
{
	s_siteGuardOrig = HitSoundOnce<0>::orig; // the queue function's thunk, found through the door kick call
	AnimFrameSoundFix();

	// The sites below don't use the frame check that AnimFrameSoundFix looks for
	// Locked door rattle (bank 6, cue 0x5D), queued every tick of its animation window
	SiteGuard_Install("locked door", "6A 5D 6A 06 E8 ? ? ? ? 83 C4 18 C7 86 FC 00 00 00 01 05 00 00", 4);
	// The sound just before it in the same door routine (bank 1), also queued every tick
	SiteGuard_Install("locked door knock", "6A 01 E8 ? ? ? ? 83 C4 18 83 BE 34 08 00 00 00", 2);
	// Bank 8 cue 0x86 (emitter on the object, +0x94), queued on 3 frames in a row at 120 FPS during the merchant cloak scene
	SiteGuard_Install("bank 8 cue 0x86", "68 86 00 00 00 6A 08 E8 ? ? ? ?", 7);
}

// Trace (VerboseLog): who queues sounds, with their bank and cue. Transparent: it saves all registers, logs, and jumps to the
// original function with the stack untouched, so any number of arguments reaches it.
static uint8_t* SeQueueTrace_target = nullptr;

static void __cdecl SeQueueTrace_Log(const uint32_t* stack)
{
	// Only sounds queued again by the same caller within a few ticks of the previous request are logged
	struct Seen { uint32_t key; uint32_t frame; };
	static Seen seen[1024] = {};
	static int s_logged = 0;
	if (!re4t::cfg->bVerboseLog || s_logged >= 3000)
		return;

	const uint32_t ret = stack[0], bank = stack[1], cue = stack[2];
	const uint32_t frame = (uint32_t)GlobalPtr()->frameCounter_530C;
	uint32_t key = (ret * 31u + bank) * 31u + cue;
	Seen& e = seen[key & 1023];
	const bool repeat = e.key == key && frame > e.frame && frame - e.frame < 8;
	const uint32_t prev = e.frame;
	e = { key, frame };
	if (!repeat)
		return;
	s_logged++;

	char callers[120] = "";
	const uint32_t* stackTop = (const uint32_t*)((NT_TIB*)NtCurrentTeb())->StackBase;
	int found = 0;
	for (int i = 1; i < 64 && found < 5 && (stack + i) < stackTop; i++)
	{
		uint32_t v = stack[i];
		if (v < 0x401000 || v > 0xB00000) continue;
		const uint8_t* p = (const uint8_t*)v;
		if (p[-5] == 0xE8 || p[-6] == 0xFF || p[-2] == 0xFF) { char t[12]; sprintf_s(t, "%x ", v); strcat_s(callers, t); found++; }
	}
	spd::log()->info("[SeQueue] frame {} (prev {}) bank {} cue {:#x} | caller {:x} | via {}", frame, prev, bank, cue, ret, callers);
}

static void __declspec(naked) SeQueueTrace_Stub()
{
	__asm
	{
		pushad
		pushfd
		lea eax, [esp + 0x24]
		push eax
		call SeQueueTrace_Log
		add esp, 4
		popfd
		popad
		jmp dword ptr[SeQueueTrace_target]
	}
}

static void SeQueueTrace_Install()
{
	// HitSoundOnce already looked up the queue function's thunk (installed before this) and keeps the original address
	uint8_t* thunk = (uint8_t*)HitSoundOnce<0>::orig;
	if (!thunk || thunk[0] != 0xE9)
	{
		spd::log()->info("{} -> thunk not available", __FUNCTION__);
		return;
	}
	SeQueueTrace_target = (uint8_t*)injector::GetBranchDestination(thunk).as_int();
	injector::MakeJMP(thunk, SeQueueTrace_Stub, true);
	spd::log()->info("{} -> sound queue trace applied", __FUNCTION__);
}

// Debug: animation event test (thunk 0x40848b -> 0x5b9870, 37 callers). Logs every call that returns true.
typedef int(__cdecl* EventTest_t)(uint32_t a1, uint32_t a2);
static EventTest_t EventTest_orig = nullptr;

static int __cdecl EventTest_Hook(uint32_t a1, uint32_t a2)
{
	int r = EventTest_orig(a1, a2);

	static int s_logged = 0;
	if (r && re4t::cfg->bVerboseLog && s_logged < 3000)
	{
		s_logged++;
		float f1; memcpy(&f1, &a1, 4);
		float seq = -1, mot = -1;
		if (cPlayer* player = PlayerPtr())
		{
			mot = player->Motion_1D8.Mot_frame_24;
			seq = player->Motion_1D8.Seq_frame_B8;
		}
		char extra[160] = "";
		if (a1 > 0x10000 && !IsBadReadPtr((void*)(a1 + 0x90), 0x10))
		{
			const uint32_t* q = (const uint32_t*)(a1 + 0x90);
			float f[4]; memcpy(f, q, 16);
			sprintf_s(extra, "obj+0x90: %.3f %.3f %.3f %.3f", f[0], f[1], f[2], f[3]);
		}
		spd::log()->info("[EventTest] frame {} | caller {:x} | a1 {:#x} ({:.3f}) a2 {:#x} -> {} | player mot {:.2f} seq {:.2f} | {}",
			GlobalPtr()->frameCounter_530C, (uint32_t)_ReturnAddress(), a1, f1, a2, r, mot, seq, extra);
	}
	return r;
}

static void EventTest_Install()
{
	auto pattern = hook::pattern("55 8B EC 51 56 8B 75 08 8D 45 08 50 8D 8E 94 00 00 00 51");
	if (pattern.count_hint(1).empty())
	{
		spd::log()->info("{} -> pattern not found", __FUNCTION__);
		return;
	}

	uint8_t* func = pattern.get(0).get<uint8_t>(0);
	uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if (!tramp)
		return;

	memcpy(tramp, func, 5); // push ebp / mov ebp,esp / push ecx / push esi
	tramp[5] = 0xE9;
	*(int32_t*)(tramp + 6) = int32_t((func + 5) - (tramp + 10));
	EventTest_orig = (EventTest_t)tramp;
	injector::MakeJMP(func, EventTest_Hook, true);
	spd::log()->info("{} -> animation event test logging applied at {:p}", __FUNCTION__, (void*)func);
}

// Door entity (cEmDoor, em id 0x51): kicking or opening a door.
// The door's routines turn it by a fixed step per tick (pi/7 or pi/6 towards the target) and then settle it with a
// per-tick ease (0.3 of the remaining angle) over fixed tick counts (20 ticks, plus short waits of 7, 2 and 1 ticks).
// None of that was scaled for the frame rate, so at 60 FPS the swing and settle took half as long as at 30 FPS, and at 120
// FPS a quarter as long (the door seemed to jump from barely open to fully open).
struct DoorSwingStep_pi7
{
	void operator()(injector::reg_pack&)
	{
		float step = 0.4487989545f; // pi / 7
		if (re4t::cfg->bFixMovingGeometrySpeed)
			step *= GlobalPtr()->deltaTime_70;
		_asm {fld step}
	}
};

struct DoorSwingStep_pi6
{
	void operator()(injector::reg_pack&)
	{
		float step = 0.5235987902f; // pi / 6
		if (re4t::cfg->bFixMovingGeometrySpeed)
			step *= GlobalPtr()->deltaTime_70;
		_asm {fld step}
	}
};

struct DoorEase
{
	void operator()(injector::reg_pack&)
	{
		double factor = 0.3;
		if (re4t::cfg->bFixMovingGeometrySpeed)
			factor = 1.0 - std::pow(1.0 - factor, (double)GlobalPtr()->deltaTime_70);
		_asm {fmul factor}
	}
};

template<int32_t cEmDoor::* Timer, int Ticks>
struct DoorTimerInit
{
	void operator()(injector::reg_pack& regs)
	{
		int ticks = Ticks;
		if (re4t::cfg->bFixMovingGeometrySpeed)
		{
			float dt = GlobalPtr()->deltaTime_70;
			if (dt > 0.0f)
				ticks = int(float(Ticks) / dt + 0.5f);
		}
		((cEmDoor*)regs.esi)->*Timer = ticks;
	}
};

// The player's slow door push (routine 4.0.1, run by the door code) counts a 45 tick window (0x428 on the player) in which the
// action button cancels the push into a kick. At 30 FPS that is nearly the whole push animation, but the window was not scaled,
// so at 60/120 FPS it only covered the first half/quarter of the animation.
struct DoorPushCancelWindow
{
	void operator()(injector::reg_pack& regs)
	{
		int ticks = 0x2D;
		if (re4t::cfg->bFixMovingGeometrySpeed)
		{
			float dt = GlobalPtr()->deltaTime_70;
			if (dt > 0.0f)
				ticks = int(float(ticks) / dt + 0.5f);
		}
		((cPlayer*)regs.edi)->m_Work0_428 = ticks;
	}
};

template<typename Hook>
static int DoorHookAll(const char* pat, size_t len, uintptr_t lo, uintptr_t hi)
{
	int n = 0;
	auto pattern = hook::pattern(pat);
	for (size_t i = 0; i < pattern.size(); i++)
	{
		uintptr_t addr = (uintptr_t)pattern.get(i).get<uint8_t>(0);
		if (addr < lo || addr > hi)
			continue;
		injector::MakeInline<Hook>(addr, addr + len);
		n++;
	}
	return n;
}

// Thrown axes and similar (em 0x52): while the object flies, its orientation matrix is rotated by a fixed angle of 2*pi/10 (36 degrees)
// every tick, which is a spin of 3 turns per second at 30 FPS. The angle is read from a shared constant, so the three spin routines
// (0x5E1E36, 0x66FD35, 0x6FC1FC) are pointed at a variable that holds the angle scaled by the frame time instead.
static float s_thrownSpinStep = 0.62831855f;

void ThrownSpinFix_Update()
{
	const float dt = GlobalPtr()->deltaTime_70;
	s_thrownSpinStep = re4t::cfg->bFixEnemyPhysicsAtHigherFPS && dt > 0.0f ? 0.62831855f * dt : 0.62831855f;
}

static void ThrownSpinFix()
{
	// call to the axis-angle helper, then "flds <2*pi/10>; addl $8, %esp" in the spin routine
	auto pattern = hook::pattern("E8 ? ? ? ? D9 05 10 F5 B0 00 83 C4 08 8D");
	if (pattern.size() != 3)
	{
		spd::log()->info("{} -> pattern matches: {} / 3, not applied", __FUNCTION__, pattern.size());
		return;
	}
	for (size_t i = 0; i < pattern.size(); i++)
	{
		uint8_t* addr = pattern.get(i).get<uint8_t>(7);
		injector::WriteMemory<uint32_t>(addr, (uint32_t)&s_thrownSpinStep, true);
	}
	spd::log()->info("{} -> thrown object spin step scaled by frame time (3 sites)", __FUNCTION__);
}

// Window racks (cEmRack, the bookcases pushed in front of windows) while enemies attack them. Two per-tick assumptions:
//   - the hit shake (routine 1.3, function 0x5D4120) lasts a time-based 7 30 FPS frames, but re-rolls its jitter on every other tick,
//     so it rattled 2x / 4x faster at 60 / 120 FPS;
//   - the topple (routine 1.1, function 0x5D3FA0) adds its speed to the angle and 0.01 to the speed every tick. The 0.01 is scaled by dt^2,
//     which makes the stored speed a per-tick step, so no other instruction has to change.
static double s_rackFallAccel = 0.01;

// The ladder up to the upper floor in the Bitores Mendez fight: Leon climbs it too far to his right, and the get-off animation
// at the top carries him further right, so his arm grabs air. Not a frame rate bug (same path at 30 and 120 FPS). Shift him to
// his left (-x, he faces -z here): partway while getting on, the rest while getting off. Both follow the motion frame, so the
// shift is the same at every frame rate.
void LadderNudge_Update()
{
	static float applied = 0.0f;
	static bool active = false;

	cPlayer* pl = PlayerPtr();
	const uint8_t* b = (const uint8_t*)pl;
	// routine 1.16 is ladder climbing; sub-states going up: 1 get on, 2 climb, 3 get off at the top
	const uint8_t state = pl && b[0xFC] == 0 && b[0xFD] == 0x10 ? b[0xFE] : 0;
	if (state < 1 || state > 3)
	{
		active = false;
		return;
	}

	float* x = (float*)(b + 0x94);
	if (!active)
	{
		const float z = *(const float*)(b + 0x9C);
		const float height = *(const float*)(b + 0x448);
		if (state != 1 || std::fabs(*x - 35682.0f) > 200.0f || std::fabs(z + 67716.0f) > 300.0f || std::fabs(height + 8000.0f) > 10.0f)
			return;
		active = true;
		applied = 0.0f;
	}

	const float c_climbShift = 70.0f;
	const float c_topShift = 130.0f; // total at the top
	float t = *(const float*)(b + 0x290) / 20.0f;
	t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;

	float target = c_climbShift;
	if (state == 1)
		target = c_climbShift * t;
	else if (state == 3)
		target = c_climbShift + (c_topShift - c_climbShift) * t;

	if (target > applied)
	{
		*x -= target - applied;
		applied = target;
	}
}

void RackFix_Update()
{
	const float dt = GlobalPtr()->deltaTime_70;
	s_rackFallAccel = re4t::cfg->bFixMovingGeometrySpeed && dt > 0.0f ? 0.01 * dt * dt : 0.01;
}

static double(__cdecl* RackShakeRandom)() = nullptr;

struct RackShakeHook
{
	void operator()(injector::reg_pack& regs)
	{
		_asm { fstp st(0) } // the 0.0 the replaced code stores

		const float dt = GlobalPtr()->deltaTime_70;
		uint32_t ticksPerStep = 1;
		if (re4t::cfg->bFixMovingGeometrySpeed && dt > 0.0f && dt < 1.0f)
			ticksPerStep = (uint32_t)(1.0f / dt + 0.5f);

		const uint32_t frame = GlobalPtr()->frameCounter_530C;
		if (frame % ticksPerStep)
			return; // hold the pose until the next 30 FPS step

		float angle = 0.0f;
		if ((frame / ticksPerStep) & 1)
			angle = (float)((RackShakeRandom() + 1.0) * 0.02454369328916073);
		((cCoord*)regs.edi)->ang_A0.x = angle;
	}
};

static void RackFix()
{
	auto shake = hook::pattern("D9 9F A0 00 00 00 8B 0D ? ? ? ? F6 81 0C 53 00 00 01 74 27 E8 ? ? ? ? DD 05 ? ? ? ? DC C9 DE C1 D9 9F A0 00 00 00");
	auto fall = hook::pattern("D9 86 10 04 00 00 DC 05 ? ? ? ? D9 9E 10 04 00 00");
	if (shake.size() != 1 || fall.size() != 1)
	{
		spd::log()->info("{} -> pattern matches: shake {} / 1, fall {} / 1, not applied", __FUNCTION__, shake.size(), fall.size());
		return;
	}
	uint8_t* block = shake.get_first<uint8_t>(0);
	ReadCall(block + 21, RackShakeRandom);
	injector::MakeInline<RackShakeHook>(block, block + 42);
	injector::WriteMemory<uint32_t>(fall.get_first<uint8_t>(8), (uint32_t)&s_rackFallAccel, true);
	spd::log()->info("{} -> window rack shake and topple scaled by frame time", __FUNCTION__);
}

// Insignia puzzle in the Village Chief's house (the rotating orb, and the sliding door that opens once it is solved). Both are driven by a small
// per-tick state machine that never looks at the frame time:
//   - the door slide (function at 0x8CDF70) subtracts 2000/90 from the X position of four door parts every tick, for 91 ticks (3 seconds at 30 FPS);
//   - the orb turn (function at 0x8CE700) adds 4 degrees to its angle every tick until 90 degrees (about 0.75 seconds at 30 FPS).
// At 120 FPS both ran four times too fast. The slide step is a shared double constant, so the instruction reading it is pointed at a variable holding
// the step scaled by the frame time, and the tick counter is advanced only once per 1/dt ticks (the game adds one right after the hook, so the hook
// takes one back on the ticks that must not count). The orb's "+4 degrees" is an 8-bit immediate that is rewritten to 4 * dt (2 at 60 FPS, 1 at 120 FPS).
// The executable contains two copies of this puzzle code (0x8CDF70 / 0x8CE700 and 0x99AC50 / 0x99B1F0); both are patched.
static const double kPuzzleSlideStep = 22.22222137451172;
static const int kPuzzleCopies = 2;
static double s_puzzleSlideStep[kPuzzleCopies] = { kPuzzleSlideStep, kPuzzleSlideStep };
static uint32_t s_puzzleStatePtrAddr[kPuzzleCopies] = {}; // address of the pointer to the puzzle state block (INSIGNIA_PUZZLE_STATE)
static uint8_t* s_puzzleOrbStepImm[kPuzzleCopies] = {};
typedef void(__cdecl* PuzzleFn)();
static PuzzleFn s_puzzleSlideOrig[kPuzzleCopies] = {};
static PuzzleFn s_puzzleOrbOrig[kPuzzleCopies] = {};

template <int N>
static void __cdecl PuzzleSlide_Hook()
{
	static float phase = 0.0f;
	const float dt = GlobalPtr()->deltaTime_70;
	INSIGNIA_PUZZLE_STATE* state = s_puzzleStatePtrAddr[N] ? *(INSIGNIA_PUZZLE_STATE**)s_puzzleStatePtrAddr[N] : nullptr;
	if (re4t::cfg->bFixMovingGeometrySpeed && dt > 0.0f && dt < 1.0f && state && state->state_1 == 1)
	{
		s_puzzleSlideStep[N] = kPuzzleSlideStep * dt;
		const float prev = phase;
		phase += dt;
		if (std::floor(phase) <= std::floor(prev))
			state->slideTicks_10 -= 1;
	}
	else
	{
		s_puzzleSlideStep[N] = kPuzzleSlideStep;
		phase = 0.0f;
	}
	s_puzzleSlideOrig[N]();
}

template <int N>
static void __cdecl PuzzleOrb_Hook()
{
	const float dt = GlobalPtr()->deltaTime_70;
	uint8_t step = 4;
	if (re4t::cfg->bFixMovingGeometrySpeed && dt > 0.0f && dt < 1.0f)
		step = (uint8_t)std::max(1.0f, std::floor(4.0f * dt + 0.5f));
	if (*s_puzzleOrbStepImm[N] != step)
		injector::WriteMemory<uint8_t>(s_puzzleOrbStepImm[N], step, true);
	s_puzzleOrbOrig[N]();
}

static PuzzleFn PuzzleHookFunction(uint8_t* func, PuzzleFn hook)
{
	// the first 6 bytes (push ebp; mov ebp, esp; sub esp, imm8) hold no relative offsets, so they can be copied as they are
	uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if (!tramp)
		return nullptr;
	memcpy(tramp, func, 6);
	tramp[6] = 0xE9;
	*(int32_t*)(tramp + 7) = int32_t((func + 6) - (tramp + 11));
	injector::MakeJMP(func, hook, true);
	return (PuzzleFn)tramp;
}

static void PuzzleDoorFix()
{
	auto slide = hook::pattern("55 8B EC 83 EC 10 56 57 8B 3D ? ? ? ? 6A 20 E8 ? ? ? ? 8B F0 6A 21");
	auto step = hook::pattern("D9 81 94 00 00 00 8B 11 DC 25 ? ? ? ? 8B 42 0C D9 99 94 00 00 00 FF D0");
	auto orb = hook::pattern("55 8B EC 83 EC 70 A1 ? ? ? ? 33 C5 89 45 FC A1 ? ? ? ? 53 8D 58 08 0F B6 40 01 56 33 F6 2B C6 0F 84 ? ? ? ? 48 0F 85 ? ? ? ? 83 43 04 04");
	if (slide.size() != kPuzzleCopies || step.size() != kPuzzleCopies || orb.size() != kPuzzleCopies)
	{
		spd::log()->info("{} -> pattern matches: slide {} / step {} / orb {} (expected {} each), not applied", __FUNCTION__, slide.size(), step.size(), orb.size(), kPuzzleCopies);
		return;
	}
	// the matches come back in address order, so copy N of the slide, step and orb code belong together
	static const PuzzleFn slideHooks[kPuzzleCopies] = { PuzzleSlide_Hook<0>, PuzzleSlide_Hook<1> };
	static const PuzzleFn orbHooks[kPuzzleCopies] = { PuzzleOrb_Hook<0>, PuzzleOrb_Hook<1> };
	for (int i = 0; i < kPuzzleCopies; i++)
	{
		uint8_t* slideFn = slide.get(i).get<uint8_t>(0);
		s_puzzleStatePtrAddr[i] = *(uint32_t*)(slideFn + 10);
		injector::WriteMemory<uint32_t>(step.get(i).get<uint8_t>(10), (uint32_t)&s_puzzleSlideStep[i], true);
		s_puzzleSlideOrig[i] = PuzzleHookFunction(slideFn, slideHooks[i]);

		uint8_t* orbFn = orb.get(i).get<uint8_t>(0);
		s_puzzleOrbStepImm[i] = orbFn + 50;
		s_puzzleOrbOrig[i] = PuzzleHookFunction(orbFn, orbHooks[i]);
		spd::log()->info("{} -> insignia puzzle copy {}: slide {:p}, orb {:p} scaled by frame time", __FUNCTION__, i, (void*)slideFn, (void*)orbFn);
	}
}

// Well lids (Chief's House and Farm). Shooting the board that props up a well lid starts a scripted task that moves the lid one step, calls the game's
// wait(1) and repeats: a growing angle step (Chief's House) or a short bounce (Farm: the fall itself is already scaled by the frame time). The game's wait(1)
// means "until the next tick" at any frame rate (the timer for 1 is 0.00001, while longer waits count down with the frame time), so at 120 FPS the whole
// fall or bounce took a quarter of the time. The wait calls of the animation are redirected to a version that waits once per 1/dt ticks and, so the lid
// does not move at 30 Hz, blends the lid's angle from the previous step to the new one over those ticks (the script reads the angle back, so each step
// ends on the exact value). Functions: Chief's House 0x8CD7F0 (two copies, like the puzzle), Farm 0x8C9370.
typedef void(__cdecl* WaitFn)(int);
typedef cModel*(__cdecl* GetObjFn)(int);
typedef void(__cdecl* LidFn)(WellLidFarmTaskArg*);
struct WellLidSite { uint32_t ret; int angOff; int objId; bool idFromFarmArg; bool final; };
static WaitFn s_wellLidWait = nullptr;
static GetObjFn s_wellLidGetObj = nullptr;
static std::vector<WellLidSite> s_wellLidSites;
static WellLidFarmTaskArg* s_farmLidArg = nullptr; // argument block of the running Farm lid task
static LidFn s_farmLidOrig = nullptr;
static float s_wellLidPrev = std::numeric_limits<float>::quiet_NaN();

static void __cdecl FarmLid_Hook(WellLidFarmTaskArg* arg)
{
	s_farmLidArg = arg;
	s_farmLidOrig(arg);
}

static void __cdecl WellLidWait_Hook(int n)
{
	const uint32_t ret = *(uint32_t*)_AddressOfReturnAddress();
	const WellLidSite* site = nullptr;
	for (auto& s : s_wellLidSites)
		if (s.ret == ret) { site = &s; break; }
	const float dt = GlobalPtr()->deltaTime_70;
	int ticks = 1;
	if (re4t::cfg->bFixMovingGeometrySpeed && n == 1 && dt > 0.0f && dt < 1.0f)
		ticks = std::max(1, (int)std::floor(1.0f / dt + 0.5f));
	float* ang = nullptr;
	if (site && ticks > 1 && s_wellLidGetObj)
	{
		int id = site->objId;
		if (site->idFromFarmArg)
			id = s_farmLidArg ? s_farmLidArg->sceneObjIdLid_4 : -1;
		cModel* obj = id >= 0 ? s_wellLidGetObj(id) : nullptr; // the lid (its first child part holds the angle the script changes)
		cParts* part = obj ? obj->childParts_F4 : nullptr;
		if (part)
			ang = (float*)((uint8_t*)part + site->angOff);
	}
	if (!ang)
	{
		for (int i = 0; i < ticks; i++)
			s_wellLidWait(n);
		s_wellLidPrev = std::numeric_limits<float>::quiet_NaN();
		return;
	}
	const float a1 = *ang;
	const float a0 = std::isnan(s_wellLidPrev) ? a1 : s_wellLidPrev;
	for (int i = 1; i <= ticks; i++)
	{
		*ang = a0 + (a1 - a0) * (float)i / (float)ticks;
		s_wellLidWait(n);
	}
	s_wellLidPrev = site->final ? std::numeric_limits<float>::quiet_NaN() : a1;
}

// Redirects the wait calls at the given offsets of a lid function; all of them must be calls to the same wait function.
static bool WellLidPatchWaits(uint8_t* fn, const int* offs, int count, int angOff, int objId, bool idFromFarmArg)
{
	uint32_t dest = 0;
	for (int i = 0; i < count; i++)
	{
		if (fn[offs[i]] != 0xE8)
			return false;
		const uint32_t d = (uint32_t)injector::GetBranchDestination(fn + offs[i]).as_int();
		if (!dest) dest = d;
		else if (d != dest) return false;
	}
	if (s_wellLidWait && s_wellLidWait != (WaitFn)dest)
		return false;
	s_wellLidWait = (WaitFn)dest;
	for (int i = 0; i < count; i++)
	{
		s_wellLidSites.push_back({ (uint32_t)(fn + offs[i] + 5), angOff, objId, idFromFarmArg, i == count - 1 });
		injector::MakeCALL(fn + offs[i], WellLidWait_Hook, true);
	}
	return true;
}

// Hiding place lids (the garbage bins Ashley climbs into). Same kind of script as the well lids: move the lid's angle a fixed step, wait(1),
// repeat, so above 30 FPS it opened and slammed shut 2x/4x too fast. Each wait now lasts one 30 FPS frame, with the angle blended in between.
// The lid object differs per room and copy, but both functions keep it in esi. A third script of this kind (bio4.exe+0x4203D0) already
// scales its steps by the frame time and is left alone.
static void __cdecl HideLidWait(cModel* obj, int angOff, int n, uint32_t site)
{
	struct Prev { cParts* part; uint32_t site; float ang; ULONGLONG time; };
	static Prev s_prev = {};
	const float dt = GlobalPtr()->deltaTime_70;
	cParts* part = obj ? obj->childParts_F4 : nullptr;
	if (!re4t::cfg->bFixMovingGeometrySpeed || n != 1 || !(dt > 0.0f && dt < 1.0f) || !part)
	{
		s_wellLidWait(n);
		return;
	}
	const int ticks = std::max(1, (int)std::floor(1.0f / dt + 0.5f));
	float* ang = (float*)((uint8_t*)part + angOff);
	const float a1 = *ang;
	// the previous step only counts if it ended just now; otherwise it is left over from an earlier opening or closing
	const bool sameRun = s_prev.part == part && s_prev.site == site && GetTickCount64() - s_prev.time < 100;
	const float a0 = sameRun ? s_prev.ang : a1;
	for (int i = 1; i <= ticks; i++)
	{
		*ang = a0 + (a1 - a0) * (float)i / (float)ticks;
		s_wellLidWait(n);
	}
	s_prev = { part, site, a1, GetTickCount64() };
}

// Replacements for "call wait" inside the lid scripts: pass on the lid object (esi), the wait length and the call site.
static void __declspec(naked) HideLidWaitZ_Hook()
{
	__asm
	{
		push dword ptr [esp]     // call site
		push dword ptr [esp + 8] // n
		push 0xA8                // offset of cParts ang_A0.z
		push esi
		call HideLidWait
		add esp, 16
		ret
	}
}

static void __declspec(naked) HideLidWaitX_Hook()
{
	__asm
	{
		push dword ptr [esp]     // call site
		push dword ptr [esp + 8] // n
		push 0xA0                // cParts ang.x
		push esi
		call HideLidWait
		add esp, 16
		ret
	}
}

static void HideLidFix()
{
	struct Script { const char* pattern; int openWait; int closeWait; void(*hook)(); };
	const Script scripts[] = {
		{ "55 8B EC 56 6A 55 E8 ? ? ? ? 83 C4 04 6A 00 8B F0 83 4E 04 20 83 7D 08 00", 0x77, 0x11B, HideLidWaitZ_Hook },
		{ "55 8B EC 56 50 E8 ? ? ? ? 83 C4 04 6A 00 8B F0 83 4E 04 20 83 7D 08 00", 0x78, 0x11C, HideLidWaitX_Hook },
	};
	for (const Script& script : scripts)
	{
		auto pattern = hook::pattern(script.pattern);
		if (pattern.size() == 0)
			spd::log()->info("{} -> lid script not found, not applied", __FUNCTION__);
		for (size_t i = 0; i < pattern.size(); i++)
		{
			uint8_t* fn = pattern.get(i).get<uint8_t>(0);
			uint8_t* open = fn + script.openWait;
			uint8_t* close = fn + script.closeWait;
			const WaitFn wait = *open == 0xE8 ? (WaitFn)injector::GetBranchDestination(open).as_int() : nullptr;
			if (!wait || *close != 0xE8 || (WaitFn)injector::GetBranchDestination(close).as_int() != wait || (s_wellLidWait && s_wellLidWait != wait))
			{
				spd::log()->info("{} -> lid script at {:p}: unexpected wait call sites, not applied", __FUNCTION__, (void*)fn);
				continue;
			}
			s_wellLidWait = wait;
			injector::MakeCALL(open, script.hook, true);
			injector::MakeCALL(close, script.hook, true);
			spd::log()->info("{} -> lid script {:p}: waits scaled by frame time", __FUNCTION__, (void*)fn);
		}
	}
}

// Ashley climbing into and out of a hiding place (cSubChar routine at bio4.exe+0x359470, switch on +0xFE). Two of its states move her a
// fixed distance on EVERY tick while a timer that counts with deltaTime runs, so above 30 FPS she went 2x/4x too far:
//   - climbing out (state 0xF) moves 200 / n forward per tick for n 30 FPS ticks, which left her far in front of the bin;
//   - lining up to climb in (state 0xB) moves a tenth of the sideways distance per tick for 10 ticks.
// The game's timer starts at n + 1 - dt, so the step is scaled by dt * n / (n + 1 - dt) to cover exactly the 30 FPS distance.
static double s_ashleyExitDist = 200.0;
static double s_ashleyEnterScale = 0.1;

static double HideStepScale(int n)
{
	const double dt = GlobalPtr()->deltaTime_70;
	if (!re4t::cfg->bFixEnemyBehaviorAtHigherFPS || !(dt > 0.0 && dt < 1.0) || n <= 1)
		return 1.0;
	return dt * n / (n + 1 - dt);
}

typedef void(__fastcall* AshleyExitTimerFn)(float* timer, void* unused, int ticks);
static AshleyExitTimerFn s_ashleyExitTimer = nullptr;
static void __fastcall AshleyExitTimer_Hook(float* timer, void* unused, int ticks)
{
	s_ashleyExitDist = 200.0 * HideStepScale(ticks);
	s_ashleyExitTimer(timer, unused, ticks);
}

typedef float(__fastcall* AshleyEnterDistFn)(void* sub, void* unused, int arg);
static AshleyEnterDistFn s_ashleyEnterDist = nullptr;
static float __fastcall AshleyEnterDist_Hook(void* sub, void* unused, int arg)
{
	s_ashleyEnterScale = 0.1 * HideStepScale(10);
	return s_ashleyEnterDist(sub, unused, arg);
}

static void AshleyHideMoveFix()
{
	auto timer = hook::pattern("0F B7 96 94 02 00 00 83 C4 20 83 EA 03 52 8D 8E 6C 05 00 00 E8");
	auto exitDist = hook::pattern("8D 46 0C DC 3D ? ? ? ? 50 D9 5D F8");
	auto enter = hook::pattern("6A 08 8B CE E8 ? ? ? ? DC 0D ? ? ? ? D9 9E 64 05 00 00");
	if (timer.size() != 1 || exitDist.size() != 1 || enter.size() != 1)
	{
		spd::log()->info("{} -> pattern matches: {} {} {} (expected 1 each), not applied", __FUNCTION__, timer.size(), exitDist.size(), enter.size());
		return;
	}
	uint8_t* timerCall = timer.get(0).get<uint8_t>(20);
	s_ashleyExitTimer = (AshleyExitTimerFn)injector::GetBranchDestination(timerCall).as_int();
	injector::MakeCALL(timerCall, AshleyExitTimer_Hook, true);
	injector::WriteMemory<uint32_t>(exitDist.get(0).get<uint8_t>(5), (uint32_t)&s_ashleyExitDist, true);

	uint8_t* distCall = enter.get(0).get<uint8_t>(4);
	s_ashleyEnterDist = (AshleyEnterDistFn)injector::GetBranchDestination(distCall).as_int();
	injector::MakeCALL(distCall, AshleyEnterDist_Hook, true);
	injector::WriteMemory<uint32_t>(enter.get(0).get<uint8_t>(11), (uint32_t)&s_ashleyEnterScale, true);
	spd::log()->info("{} -> Ashley hiding place movement scaled by frame time", __FUNCTION__);
}

// Player gap jump fix (player action 0x13, routine at bio4.exe+0x3654F0).
// Between ticks 5 and 15 (30 FPS ticks; its own timer at +0x408 counts with deltaTime) the game moves Leon by a tenth of the height
// difference between the two ledges (+0x7B4) on EVERY tick, so above 30 FPS he rose or fell 2x/4x too far and was snapped onto the
// ledge at landing. Scale each step by deltaTime (1 at 30 FPS, so no change there).
static void PlayerGapJumpFix()
{
	// fld dword ptr [esi+7B4h] / fmul qword ptr [0.1] / fadd dword ptr [esi+98h] / fstp dword ptr [esi+98h]
	auto pattern = hook::pattern("D9 86 B4 07 00 00 DC 0D ? ? ? ? D8 86 98 00 00 00 D9 9E 98 00 00 00");
	if (pattern.count_hint(1).empty())
	{
		spd::log()->info("{} -> pattern not found", __FUNCTION__);
		return;
	}

	struct GapJumpHeightStep
	{
		void operator()(injector::reg_pack& regs)
		{
			cPlayer* pl = (cPlayer*)regs.esi;
			const float scale = re4t::cfg->bFixMovingGeometrySpeed ? GlobalPtr()->deltaTime_70 : 1.0f;
			pl->pos_94.y += pl->m_JumpAdjY_7B4 * 0.1f * scale;
		}
	}; injector::MakeInline<GapJumpHeightStep>(pattern.get(0).get<uint8_t>(0), pattern.get(0).get<uint8_t>(24));

	spd::log()->info("{} -> gap jump height step scaled by frame time", __FUNCTION__);
}

static void WellLidFix()
{
	// Chief's House: the wait calls after the first wait loop (which only waits for the trigger)
	auto lid = hook::pattern("55 8B EC 83 EC 08 53 56 57 6A 31 E8 ? ? ? ? 6A 30 8B F8 E8 ? ? ? ? 8B F0 B8 20 00 00 00");
	if (lid.size() < 1 || lid.size() > 2)
		spd::log()->info("{} -> Chief's House lid: pattern matches {} (expected 1 or 2), not applied", __FUNCTION__, lid.size());
	else
	{
		static const int kWaitSites[] = { 0x16B, 0x227, 0x24E, 0x273, 0x298 };
		for (size_t c = 0; c < lid.size(); c++)
		{
			uint8_t* fn = lid.get(c).get<uint8_t>(0);
			if (fn[20] != 0xE8 || !WellLidPatchWaits(fn, kWaitSites, 5, offsetof(cCoord, ang_A0.z), 0x30, false))
			{
				spd::log()->info("{} -> Chief's House lid copy {} at {:p}: unexpected wait call sites, not applied", __FUNCTION__, c, (void*)fn);
				continue;
			}
			if (!s_wellLidGetObj)
				s_wellLidGetObj = (GetObjFn)injector::GetBranchDestination(fn + 20).as_int();
			spd::log()->info("{} -> Chief's House lid copy {}: {:p}, waits scaled by frame time", __FUNCTION__, c, (void*)fn);
		}
	}

	// Farm: the four waits of the bounce at the end (the fall before them is already scaled by the frame time)
	auto farm = hook::pattern("55 8B EC 51 53 56 8B 75 08 8B 06 57 50 E8 ? ? ? ? 8B 4E 04 51 8B F8 E8 ? ? ? ? D9 05");
	if (farm.size() != 1)
		spd::log()->info("{} -> Farm lid: pattern matches {} (expected 1), not applied", __FUNCTION__, farm.size());
	else
	{
		uint8_t* fn = farm.get_first<uint8_t>(0);
		static const int kFarmWaitSites[] = { 0x238, 0x25F, 0x284, 0x2A9 };
		GetObjFn getObj = (GetObjFn)injector::GetBranchDestination(fn + 13).as_int();
		if (s_wellLidGetObj && s_wellLidGetObj != getObj)
			spd::log()->info("{} -> Farm lid: unexpected object lookup, not applied", __FUNCTION__);
		else if (!WellLidPatchWaits(fn, kFarmWaitSites, 4, offsetof(cCoord, ang_A0.x), -1, true))
			spd::log()->info("{} -> Farm lid at {:p}: unexpected wait call sites, not applied", __FUNCTION__, (void*)fn);
		else
		{
			s_wellLidGetObj = getObj;
			// the first 6 bytes (push ebp; mov ebp, esp; push ecx; push ebx; push esi) hold no relative offsets, so they can be copied as they are
			uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
			if (tramp)
			{
				memcpy(tramp, fn, 6);
				tramp[6] = 0xE9;
				*(int32_t*)(tramp + 7) = int32_t((fn + 6) - (tramp + 11));
				s_farmLidOrig = (LidFn)tramp;
				injector::MakeJMP(fn, FarmLid_Hook, true);
				spd::log()->info("{} -> Farm lid: {:p}, bounce waits scaled by frame time", __FUNCTION__, (void*)fn);
			}
		}
	}
}

// Character cloth and hair (Leon's jacket, hair and side packs, the merchant's coat, and every other model that uses the cloth motion routines).
// The routines move each cloth part by one step per tick, written for 30 ticks a second: gravity, wind, damping, the pulls between neighbouring parts,
// rope snaps and cone limits all act once per step, and scaling the single terms by the frame time did not give the 30 FPS look. So above 30 FPS the cloth
// is simulated in 30 FPS steps with the original math (deltaTime 1):
//  - a step is only kept once per 30 FPS frame (with the wind phase and the root position the next step's movement is measured from),
//  - the routine also runs on the ticks in between, only to pose the model; that step's result is thrown away,
//  - each part's drawn hang direction goes from the previous kept step to the last one, so it moves every tick, one 30 FPS frame behind.
//    (Drawing a guessed next step instead made Leon's side packs jitter: their rope snaps react very differently to a partly moved model.)
struct ClothPart
{
	const cParts* part;
	const cParts* parent; // part it hangs off, or null
	float prevDir[3]; // direction from the anchor in the previous kept step
	float keptDir[3]; // same for the last kept step
	float shownPos[3]; // position as drawn by the last call
	uint32_t shownCall = 0; // call that drew it
	bool known = false;
};

struct ClothState
{
	uint32_t guid = 0;
	uint32_t frame = 0; // game frame of the last call
	uint32_t call = 0;
	float elapsed = 0.0f; // time since the last kept step, in 30 FPS frames
	Vec rootPos = {}; // root part position at the last kept step
	float carried[3] = {}; // movement given by the model (+0x3EC) since the last kept step
	std::vector<ClothPart> parts;
};

static std::map<std::pair<const cModel*, const CLOTH_INFO*>, ClothState> clothStates;
static ClothState* clothCur = nullptr; // cloth being posed by the running motion routine
static float clothBlend = 1.0f;
static bool clothKeep = true;

static cParts* ClothGetPart(cModel* model, CLOTH_INFO* info, uint8_t id)
{
	if (info->pPtbl_54)
		return info->pPtbl_54[id];
	// cModel::getPartsPtr
	typedef cParts*(__fastcall* GetParts_t)(cModel*, void*, int);
	return ((GetParts_t)0x402BEE)(model, nullptr, id);
}

typedef void(__cdecl* ClothVecSub_t)(float*, float*, float*);
static ClothVecSub_t ClothVecSub_orig = nullptr;

// the pose step of the motion routines: out = pos - anchor, the direction each part's matrix is turned to
static void __cdecl ClothPoseDir_Hook(float* pos, float* anchor, float* out)
{
	ClothVecSub_orig(pos, anchor, out); // direction from the simulated anchor
	if (!clothCur)
		return;

	const cParts* self = (const cParts*)((uint8_t*)pos - offsetof(cParts, cloth_pos_15C));
	ClothPart* pose = nullptr;
	for (ClothPart& p : clothCur->parts)
	{
		if (p.part == self)
		{
			pose = &p;
			break;
		}
	}
	if (!pose)
		return;

	// a child hangs off its parent's position: move its anchor to where the parent is drawn (parents come first in the list)
	for (const ClothPart& p : clothCur->parts)
	{
		if (p.part == pose->parent && p.shownCall == clothCur->call)
		{
			memcpy(anchor, p.shownPos, sizeof(p.shownPos));
			break;
		}
	}

	if (clothKeep || !pose->known)
	{
		memcpy(pose->prevDir, pose->known ? pose->keptDir : out, sizeof(pose->prevDir));
		memcpy(pose->keptDir, out, sizeof(pose->keptDir));
		pose->known = true;
	}

	// blend the direction, and the length separately so it doesn't shrink while turning
	float dir[3];
	float prevLength = 0.0f, keptLength = 0.0f, dirLength = 0.0f;
	for (int i = 0; i < 3; i++)
	{
		dir[i] = pose->prevDir[i] + (pose->keptDir[i] - pose->prevDir[i]) * clothBlend;
		prevLength += pose->prevDir[i] * pose->prevDir[i];
		keptLength += pose->keptDir[i] * pose->keptDir[i];
		dirLength += dir[i] * dir[i];
	}
	prevLength = sqrtf(prevLength);
	const float length = prevLength + (sqrtf(keptLength) - prevLength) * clothBlend;
	const float scale = dirLength > 0.0f ? length / sqrtf(dirLength) : 1.0f;
	for (int i = 0; i < 3; i++)
	{
		out[i] = dir[i] * scale;
		pose->shownPos[i] = anchor[i] + out[i];
	}
	pose->shownCall = clothCur->call;
}

typedef void(__cdecl* ClothMove_t)(cModel*, CLOTH_INFO*, int, int);
static ClothMove_t ClothMove_orig[3] = {};

// carryArg: which argument makes the routine use the model's own movement (+0x3EC) instead of the root part's; -1 = no argument needed
static void ClothMove(ClothMove_t orig, int carryArg, cModel* model, CLOTH_INFO* info, int a3, int a4)
{
	const float dt = GlobalPtr()->deltaTime_70;
	const auto key = std::make_pair((const cModel*)model, (const CLOTH_INFO*)info);
	if (!re4t::cfg->bFixClothPhysics || !(dt > 0.0f) || dt >= 1.0f || !info->Num_0)
	{
		clothStates.erase(key);
		orig(model, info, a3, a4);
		return;
	}

	const uint32_t frame = GlobalPtr()->frameCounter_530C;

	// drop the state of cloth that is no longer running
	if (clothStates.size() > 64)
	{
		for (auto it = clothStates.begin(); it != clothStates.end();)
			it = frame - it->second.frame > 1 ? clothStates.erase(it) : std::next(it);
	}

	ClothState& state = clothStates[key];

	// 0x200000: the game asks the routine to reset the cloth to its rest pose (the caller clears the flag, so this step has to be kept)
	const bool reset = (model->be_flag_4 & 0x200000) != 0;
	bool fresh = reset || state.parts.size() != info->Num_0 || state.guid != model->guid_F8 || frame - state.frame > 1;
	for (uint32_t i = 0; !fresh && i < info->Num_0; i++)
		fresh = state.parts[i].part != ClothGetPart(model, info, info->pCloth_4[i]);
	if (fresh)
	{
		state = ClothState();
		state.guid = model->guid_F8;
		state.parts.resize(info->Num_0);
		for (uint32_t i = 0; i < info->Num_0; i++)
		{
			state.parts[i].part = ClothGetPart(model, info, info->pCloth_4[i]);
			const uint8_t parent = info->pParent_18 ? info->pParent_18[i] : 0xFF;
			state.parts[i].parent = parent != 0xFF ? ClothGetPart(model, info, parent) : nullptr;
		}
		if (re4t::cfg->bVerboseLog)
			spd::log()->info("ClothMove: new cloth, model {:p}, info {:p}, {} parts{}", (void*)model, (void*)info, info->Num_0, reset ? " (reset)" : "");
	}
	state.frame = frame;
	state.call++;

	state.elapsed += dt;
	const bool keep = fresh || state.elapsed >= 0.999f;
	if (keep)
	{
		state.elapsed = fresh ? 0.0f : fmodf(state.elapsed, 1.0f);
		if (state.elapsed >= 0.999f || state.elapsed < 0.001f)
			state.elapsed = 0.0f;
	}

	// root movement: the routine takes it from the root part (position - old position), so give it the whole movement since the last kept step
	cParts* root = model->childParts_F4;
	const Vec rootOld = root->world_old_7C;
	if (!fresh)
		root->world_old_7C = state.rootPos;

	float* carry = &((cEm*)model)->rootMove_3EC.x; // +0x3EC on the model
	float carryOld[3];
	const bool carried = (carryArg < 0 || (uint8_t)(carryArg == 3 ? a3 : a4)) && (((const cEm*)model)->flags_3E8 & 1);
	if (carried)
	{
		memcpy(carryOld, carry, sizeof(carryOld));
		for (int i = 0; i < 3; i++)
		{
			state.carried[i] += carry[i];
			carry[i] = state.carried[i];
		}
	}

	// cloth state of each part: velocity, position, old position, limits and collision flags
	const size_t partStart = offsetof(cParts, cloth_vel_150);
	static_assert(offsetof(cParts, cloth_vel_150) == 0x150 && offsetof(cParts, cloth_unk_19A) == 0x19A, "cParts cloth layout");
	struct PartState { uint8_t data[offsetof(cParts, cloth_unk_19A) + 2 - offsetof(cParts, cloth_vel_150)]; };
	static std::vector<PartState> saved;
	const float windPhase = info->WindSin_48;
	if (!keep)
	{
		saved.resize(info->Num_0);
		for (uint32_t i = 0; i < info->Num_0; i++)
			memcpy(saved[i].data, (const uint8_t*)state.parts[i].part + partStart, sizeof(PartState));
	}

	clothCur = &state;
	clothKeep = keep;
	clothBlend = state.elapsed;

	GlobalPtr()->deltaTime_70 = 1.0f;
	orig(model, info, a3, a4);
	GlobalPtr()->deltaTime_70 = dt;
	clothCur = nullptr;

	root->world_old_7C = rootOld;
	if (carried)
		memcpy(carry, carryOld, sizeof(carryOld));

	if (keep)
	{
		state.rootPos = root->world_70;
		memset(state.carried, 0, sizeof(state.carried));
	}
	else
	{
		for (uint32_t i = 0; i < info->Num_0; i++)
			memcpy((uint8_t*)state.parts[i].part + partStart, saved[i].data, sizeof(PartState));
		info->WindSin_48 = windPhase;
	}
}

static void __cdecl ClothMove0_Hook(cModel* model, CLOTH_INFO* info, int a3, int a4) { ClothMove(ClothMove_orig[0], 3, model, info, a3, a4); }
static void __cdecl ClothMove1_Hook(cModel* model, CLOTH_INFO* info, int a3, int a4) { ClothMove(ClothMove_orig[1], -1, model, info, a3, a4); }
static void __cdecl ClothMove2_Hook(cModel* model, CLOTH_INFO* info, int a3, int a4) { ClothMove(ClothMove_orig[2], 4, model, info, a3, a4); }

static void ClothPhysicsFix()
{
	// the pose step of each motion routine: call of the vector subtract
	static const uint32_t poseSites[3] = { 0x676016, 0x677983, 0x679385 };
	// every caller goes through these jumps to the motion routines (0x674BA0, 0x676710, 0x677FE0); the similar 0x679A20 has no callers
	static const uint32_t thunks[3] = { 0x40AAF1, 0x40B285, 0x40D22E };
	static const uint32_t routines[3] = { 0x674BA0, 0x676710, 0x677FE0 };
	static const ClothMove_t hooks[3] = { ClothMove0_Hook, ClothMove1_Hook, ClothMove2_Hook };

	int pose = 0, motion = 0;
	for (int i = 0; i < 3; i++)
	{
		const uint32_t a = thunks[i];
		if (*(const uint8_t*)a != 0xE9 || a + 5 + *(const int32_t*)(a + 1) != routines[i] || *(const uint8_t*)poseSites[i] != 0xE8)
			continue;
		ClothVecSub_orig = (ClothVecSub_t)(poseSites[i] + 5 + *(const int32_t*)(poseSites[i] + 1));
		injector::MakeCALL(poseSites[i], ClothPoseDir_Hook, true);
		pose++;
		ClothMove_orig[i] = (ClothMove_t)routines[i];
		injector::MakeJMP(a, hooks[i], true);
		motion++;
	}

	spd::log()->info("{} -> {} motion routine(s) and {} pose site(s) patched", __FUNCTION__, motion, pose);
}

// Animation transitions (bio4.exe 0x65F070): when a model changes animation, each part is blended from the old pose toward the new one for
// Hokan_frame_C4 ticks, counting Hokan_cnt_C5 down once per tick, so transitions ran 2x/4x too fast at 60/120 FPS (Leon's hips settling after a run
// stop jerked his side packs). Above 30 FPS the count now drops once per 30 FPS frame, and each tick in between blends by a part of that step.
static float motionBlend = 1.0f; // share of the new pose taken this tick

static void __stdcall MotionBlendStep(MOTION_INFO* info)
{
	const float dt = GlobalPtr()->deltaTime_70;
	const int total = info->Hokan_frame_C4;
	if (!(dt > 0.0f) || dt >= 1.0f || !total)
	{
		info->Hokan_cnt_C5--;
		motionBlend = float(total - info->Hokan_cnt_C5) / float(total);
		return;
	}

	// time spent in the current step
	struct Step { uint32_t frame; uint8_t count; float elapsed; };
	static std::map<const MOTION_INFO*, Step> steps;
	const uint32_t frame = GlobalPtr()->frameCounter_530C;
	if (steps.size() > 256)
	{
		for (auto it = steps.begin(); it != steps.end();)
			it = frame - it->second.frame > 1 ? steps.erase(it) : std::next(it);
	}
	Step& step = steps[info];
	if (frame - step.frame > 1 || step.count != info->Hokan_cnt_C5)
		step.elapsed = 0.0f;
	step.frame = frame;

	// the count stays above 0 until the step's last tick, as the blend only runs while it is
	const int number = total - info->Hokan_cnt_C5 + 1;
	if (number >= total) // last step ends on the new pose
		motionBlend = dt >= 1.0f - step.elapsed ? 1.0f : dt / (1.0f - step.elapsed);
	else
		motionBlend = 1.0f - powf(1.0f - float(number) / float(total), dt);

	step.elapsed += dt;
	if (step.elapsed >= 0.999f)
	{
		info->Hokan_cnt_C5--;
		step.elapsed = step.elapsed >= 1.001f ? step.elapsed - 1.0f : 0.0f;
	}
	step.count = info->Hokan_cnt_C5;
}

static void __declspec(naked) MotionBlendCountStub()
{
	// replaces "dec byte ptr[edx + 0xC5]" (edx = MOTION_INFO)
	__asm
	{
		pushad
		push edx
		call MotionBlendStep
		popad
		ret
	}
}

static void __declspec(naked) MotionBlendShareStub()
{
	// replaces "fstp dword ptr[ebp - 0xE4]", the share worked out from the whole counts
	__asm
	{
		fstp st(0)
		fld motionBlend
		fstp dword ptr[ebp - 0xE4]
		ret
	}
}

static void MotionBlendFix()
{
	const uint8_t* count = (const uint8_t*)0x65F0BC;
	const uint8_t* share = (const uint8_t*)0x65F0F0;
	if (count[0] != 0xFE || count[1] != 0x8A || share[0] != 0xD9 || share[1] != 0x9D)
	{
		spd::log()->info("{} -> animation blend code not found", __FUNCTION__);
		return;
	}
	injector::MakeCALL(0x65F0BC, MotionBlendCountStub, true);
	injector::MakeNOP(0x65F0C1, 1);
	injector::MakeCALL(0x65F0F0, MotionBlendShareStub, true);
	injector::MakeNOP(0x65F0F5, 1);
	spd::log()->info("{} -> animation transitions scaled by frame time", __FUNCTION__);
}

// Del Lago harpoon aim: while the spear is out the stick values arrive multiplied by deltaTime.
// No STA_PL_SPEAR_SET check here: the aim code runs before the game sets it for the frame
static float HarpoonStickDelta()
{
	return re4t::cfg->bFixTurningSpeed ? float(GlobalPtr()->deltaTime_70) : 1.0f;
}

// Fixed per-tick aim steps used for button input (and by stick values within +-15), one instance per load site
template <int N> struct HarpoonAimStep
{
	static inline float* src;
	void operator()(injector::reg_pack& regs)
	{
		float step = *src * HarpoonStickDelta();
		_asm {fld step}
	}
};

// The aim code takes stick values within +-15 as "no analog input"; full tilt is only 15 at 120FPS
struct HarpoonAimWindowY
{
	void operator()(injector::reg_pack& regs)
	{
		regs.ecx = int(float(int(regs.eax)) / HarpoonStickDelta()) + 15;
		regs.ebx = 2;
	}
};

struct HarpoonAimWindowX
{
	static inline int* src;
	void operator()(injector::reg_pack& regs)
	{
		regs.edx = int(float(*src) / HarpoonStickDelta()) + 15;
	}
};

// Del Lago boat sway: phase steps (pi/10, pi/9) and a 0.96 amplitude decay, all applied once per tick
template <int N> struct BoatSwayStep
{
	static inline double* src;
	void operator()(injector::reg_pack& regs)
	{
		double step = *src;
		if (re4t::cfg->bFixMovingGeometrySpeed)
			step *= GlobalPtr()->deltaTime_70;
		_asm {fadd step}
	}
};

struct BoatSwayDecay
{
	static inline float* src;
	void operator()(injector::reg_pack& regs)
	{
		float decay = *src;
		if (re4t::cfg->bFixMovingGeometrySpeed)
			decay = std::pow(decay, float(GlobalPtr()->deltaTime_70));
		_asm {fld decay}
	}
};

// Thrown harpoon flight: gravity and velocity are applied once per tick
static float HarpoonFlightDelta()
{
	return re4t::cfg->bFixMovingGeometrySpeed ? float(GlobalPtr()->deltaTime_70) : 1.0f;
}

struct HarpoonGravity
{
	static inline double* src;
	void operator()(injector::reg_pack& regs)
	{
		double gravity = *src * HarpoonFlightDelta();
		_asm {fsub gravity}
	}
};

// Replaces the game's vector add (pos, velocity, out) at that call site only
static void __cdecl HarpoonMove(const Vec* pos, const Vec* velocity, Vec* out)
{
	const float dt = HarpoonFlightDelta();
	out->x = pos->x + velocity->x * dt;
	out->y = pos->y + velocity->y * dt;
	out->z = pos->z + velocity->z * dt;
}

template <typename T> static void HookFpuLoad(uint8_t* addr)
{
	T::src = *(decltype(T::src)*)(addr + 2);
	injector::MakeInline<T>(addr, addr + 6);
}

// The crosshair effect spawned by the aim code is only an emitter: on its next 30FPS step it creates the sprite
// that is actually drawn. Move that sprite to the current aim position on every tick
namespace HarpoonSprite
{
	static float aim[2];
	static cEspEntry** pool;
	static uint32_t* poolCount;
	static cEspEntry* emitters[4];
	static uint32_t nextEmitter = 0;

	struct Sprite { float* pos; float offset[2]; float written[2]; };
	static Sprite sprites[20]; // 5 per emitter (circle and 4 bars), up to 4 emitters
	static uint32_t nextSprite = 0;

	static uint8_t* created = nullptr;
	static bool capture = false;

	static void Place(Sprite& spr)
	{
		for (int i = 0; i < 2; i++)
			spr.pos[i] = spr.written[i] = aim[i] + spr.offset[i];
	}

	// Every tick the aim code runs
	static void Follow(const float* pos)
	{
		aim[0] = pos[0];
		aim[1] = pos[1];
		for (Sprite& spr : sprites)
		{
			if (!spr.pos)
				continue;
			// The sprite is gone and its slot reused if the position isn't what we left there
			if (spr.pos[0] != spr.written[0] || spr.pos[1] != spr.written[1])
				spr.pos = nullptr;
			else
				Place(spr);
		}
	}

	static void Reset()
	{
		for (Sprite& spr : sprites)
			spr.pos = nullptr;
		for (cEspEntry*& e : emitters)
			e = nullptr;
	}

	// Object allocator called by the effect emitter
	static int(__cdecl* Alloc_orig)(uint8_t**, int);
	static int __cdecl Alloc_hook(uint8_t** out, int type)
	{
		const int ret = Alloc_orig(out, type);
		if (ret && capture)
			created = *out;
		return ret;
	}

	// Effect emit call, parent is the emitting effect entry
	static int(__cdecl* Emit_orig)(int, cEspEntry*, int, int, int, int, float, int, int, int);
	static int __cdecl Emit_hook(int a1, cEspEntry* parent, int a3, int a4, int a5, int a6, float a7, int a8, int a9, int a10)
	{
		bool ours = false;
		for (cEspEntry* e : emitters)
			ours = ours || (e && e == parent);
		capture = ours && parent->m_id_2 == 0x35;
		created = nullptr;

		const int ret = Emit_orig(a1, parent, a3, a4, a5, a6, a7, a8, a9, a10);

		if (capture && created)
		{
			Sprite& spr = sprites[nextSprite++ % 20];
			spr.pos = &((cEspSprite*)created)->m_pos_34.x;
			spr.offset[0] = spr.pos[0] - parent->m_pos_60.x;
			spr.offset[1] = spr.pos[1] - parent->m_pos_60.y;

			Place(spr); // the emitter's position can be a few ticks old
		}
		capture = false;
		return ret;
	}
}

// The pad aim code spawns the red crosshair effect every tick, but the effect lives for one 30FPS step,
// so copies pile up at higher framerates. Spawn it once per 30FPS step instead
static int(__cdecl* HarpoonCrosshair_orig)(int, int, const float*, int, int, int, int, int, int, int);
static int __cdecl HarpoonCrosshair_hook(int a1, int a2, const float* a3, int a4, int a5, int a6, int a7, int a8, int a9, int a10)
{
	static float elapsed = 0.0f;
	static uint32_t lastFrame = 0;

	const uint32_t frame = GlobalPtr()->frameCounter_530C;
	elapsed += GlobalPtr()->deltaTime_70;
	const bool started = frame - lastFrame > 1;
	if (started || !re4t::cfg->bFixTurningSpeed)
		elapsed = 1.0f; // just started aiming
	lastFrame = frame;

	using namespace HarpoonSprite;
	if (started)
		Reset();
	if (pool)
		Follow(a3);

	if (elapsed < 1.0f)
		return 0;

	elapsed -= 1.0f;
	if (!pool || GlobalPtr()->deltaTime_70 >= 1.0f)
		return HarpoonCrosshair_orig(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);

	// Remember the new emitter, so its sprite can be picked out when it gets created
	static std::vector<bool> wasAlive;
	const uint32_t count = *poolCount;
	wasAlive.assign(count, false);
	for (uint32_t i = 0; i < count; i++)
		wasAlive[i] = ((*pool)[i].be_flag_10 & 3) == 1;

	const int ret = HarpoonCrosshair_orig(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);

	for (uint32_t i = 0; i < count; i++)
	{
		cEspEntry* e = &(*pool)[i];
		if (!wasAlive[i] && (e->be_flag_10 & 3) == 1 && e->m_id_2 == 0x35)
			emitters[nextEmitter++ % 4] = e;
	}
	return ret;
}

// The laser sight dot is a new effect sprite on every tick, and each one stays visible for one 30FPS step,
// so at higher framerates a moving dot leaves a trail of copies. Hide the previous one when a new one is made
static int(__cdecl* LaserDot_orig)(int, int, int, uint8_t**, int);
static float* LaserDotEndPoint;
static int __cdecl LaserDot_hook(int a1, int a2, int a3, uint8_t** out, int a5)
{
	static cEspSprite* prev = nullptr;
	static float prevPos[3];
	static uint32_t lastFrame = 0;

	const uint32_t frame = GlobalPtr()->frameCounter_530C;
	// The slot may have been reused if the position differs from what the game put there
	if (prev && frame - lastFrame <= 1 && memcmp(&prev->m_pos_34, prevPos, sizeof(prevPos)) == 0)
	{
		prev->m_width_74 = 0.0f;
		prev->m_height_78 = 0.0f;
	}
	prev = nullptr;
	lastFrame = frame;

	const int ret = LaserDot_orig(a1, a2, a3, out, a5);
	if (ret == 1 && re4t::cfg->bFixTurningSpeed && GlobalPtr()->deltaTime_70 < 1.0f)
	{
		prev = (cEspSprite*)*out;
		memcpy(prevPos, LaserDotEndPoint, sizeof(prevPos)); // copied into the sprite's position after this call
	}
	return ret;
}

static void LaserDotFix()
{
	auto spawn = hook::pattern("6A 01 8D 45 E8 50 6A 00 6A 50 6A 00 E8 ? ? ? ? 83 C4 14 83 F8 01");
	auto endPoint = hook::pattern("68 ? ? ? ? 68 ? ? ? ? 8B CB E8 ? ? ? ? 8B 0D ? ? ? ? 0F B6 91 C0 4F 00 00");
	if (spawn.size() == 1 && endPoint.size() == 1)
	{
		LaserDotEndPoint = *endPoint.get_first<float*>(1);
		auto call = spawn.get_first<uint8_t>(12);
		ReadCall(call, LaserDot_orig);
		InjectHook(call, LaserDot_hook);
	}

	spd::log()->info("{} -> {} spawn and {} end point match(es)", __FUNCTION__, spawn.size(), endPoint.size());
}

static void HarpoonFix()
{
	auto winY = hook::pattern("8D 48 0F BB 02 00 00 00 83 F9 1E");
	auto winX = hook::pattern("8B 15 ? ? ? ? 83 C2 0F 83 FA 1E 0F 87 C1 00 00 00");
	auto stepY = hook::pattern("F7 02 00 00 00 80 75 1D D9 05 ? ? ? ? EB 5D A1 ? ? ? ? F7 00 00 00 00 80 74 08 D9 05 ? ? ? ? EB 48 D9 05");
	auto stepX = hook::pattern("84 C0 74 08 D9 05 ? ? ? ? EB 06 D9 05 ? ? ? ? D9 5D 08 D9 86 64 05 00 00");
	auto sway = hook::pattern("D9 05 ? ? ? ? D9 1C 24 53 53 E8 ? ? ? ? D9 86 28 04 00 00 DC 05 ? ? ? ? 8D 55 C0 52 8D 45 CC D9 9E 28 04 00 00 50 D9 86 30 04 00 00 DC 05");

	if (winY.size() == 1 && winX.size() == 1 && stepY.size() == 1 && stepX.size() == 1)
	{
		uint8_t* wy = winY.get_first<uint8_t>(0);
		injector::MakeInline<HarpoonAimWindowY>(wy, wy + 8);

		uint8_t* wx = winX.get_first<uint8_t>(0);
		HarpoonAimWindowX::src = *(int**)(wx + 2);
		injector::MakeInline<HarpoonAimWindowX>(wx, wx + 9);

		uint8_t* y = stepY.get_first<uint8_t>(0);
		HookFpuLoad<HarpoonAimStep<0>>(y + 8);
		HookFpuLoad<HarpoonAimStep<1>>(y + 29);
		HookFpuLoad<HarpoonAimStep<2>>(y + 37);

		uint8_t* x = stepX.get_first<uint8_t>(0);
		HookFpuLoad<HarpoonAimStep<3>>(x + 4);
		HookFpuLoad<HarpoonAimStep<4>>(x + 12);

		spd::log()->info("{} -> harpoon aim speed fix applied", __FUNCTION__);
	}
	else
		spd::log()->error("{} -> aim patterns found {}/{}/{}/{} times, not patching", __FUNCTION__,
			winY.size(), winX.size(), stepY.size(), stepX.size());

	if (sway.size() == 1)
	{
		uint8_t* a = sway.get_first<uint8_t>(0);
		HookFpuLoad<BoatSwayDecay>(a);
		HookFpuLoad<BoatSwayStep<0>>(a + 22);
		HookFpuLoad<BoatSwayStep<1>>(a + 48);
		spd::log()->info("{} -> boat sway fix applied", __FUNCTION__);
	}
	else
		spd::log()->error("{} -> boat sway pattern found {} times, not patching", __FUNCTION__, sway.size());

	auto flight = hook::pattern("D9 86 74 03 00 00 53 DC 25 ? ? ? ? 57 8D BE 94 00 00 00 57 8D 86 70 03 00 00 D9 9E 74 03 00 00 50 57 E8");
	if (flight.size() == 1)
	{
		uint8_t* a = flight.get_first<uint8_t>(0);
		HarpoonGravity::src = *(double**)(a + 9);
		injector::MakeInline<HarpoonGravity>(a + 7, a + 13);
		InjectHook(a + 35, HarpoonMove);
		spd::log()->info("{} -> thrown harpoon speed fix applied", __FUNCTION__);
	}
	else
		spd::log()->error("{} -> thrown harpoon pattern found {} times, not patching", __FUNCTION__, flight.size());

	auto cross = hook::pattern("6A 00 51 6A 35 6A 00 6A 06 6A 0F 6A 00 50 6A FF 6A 00 E8");
	if (cross.size() == 1)
	{
		uint8_t* call = cross.get_first<uint8_t>(18);
		ReadCall(call, HarpoonCrosshair_orig);
		InjectHook(call, HarpoonCrosshair_hook);
		spd::log()->info("{} -> harpoon crosshair fix applied", __FUNCTION__);

		auto poolPat = hook::pattern("8B 0D ? ? ? ? 8B 15 ? ? ? ? 8B C1 69 C0 D0 00 00 00");
		auto alloc = hook::pattern("0F B6 56 01 52 8D 45 BC 50 E8");
		auto emit = hook::pattern("52 51 57 56 E8 ? ? ? ? 83 C4 28 85 C0");
		if (poolPat.size() >= 1 && alloc.size() == 1 && emit.size() == 1)
		{
			using namespace HarpoonSprite;
			poolCount = *poolPat.get(0).get<uint32_t*>(2);
			pool = *poolPat.get(0).get<cEspEntry**>(8);
			ReadCall(alloc.get_first<uint8_t>(9), Alloc_orig);
			InjectHook(alloc.get_first<uint8_t>(9), Alloc_hook);
			ReadCall(emit.get_first<uint8_t>(4), Emit_orig);
			InjectHook(emit.get_first<uint8_t>(4), Emit_hook);
			spd::log()->info("{} -> harpoon crosshair smoothing applied", __FUNCTION__);
		}
		else
			spd::log()->error("{} -> crosshair sprite patterns found {}/{}/{} times, not smoothing", __FUNCTION__,
				poolPat.size(), alloc.size(), emit.size());
	}
	else
		spd::log()->error("{} -> crosshair pattern found {} times, not patching", __FUNCTION__, cross.size());
}

// A door kicked off its hinges (the barred door before the Garrador, room R201) gains 1 degree of fall speed and turns by
// that speed every tick, so it was flat almost at once above 30 FPS. This replaces the fall step of the routine.
struct DoorFallStep
{
	void operator()(injector::reg_pack& regs)
	{
		cEmDoor* door = (cEmDoor*)regs.esi;
		const float dt = re4t::cfg->bFixMovingGeometrySpeed ? float(GlobalPtr()->deltaTime_70) : 1.0f;
		const float dir = door->fallDir_845 ? -1.0f : 1.0f;
		const float accel = dir * 0.0174532925f;

		door->fallSpeed_414 += accel * dt;
		// The second term keeps the angle on the 30 FPS curve (it is 0 at 30 FPS)
		door->ang_A0.x += (door->fallSpeed_414 + accel * (1.0f - dt) * 0.5f) * dt;

		if (door->ang_A0.x * dir > 1.57079637f)
		{
			door->ang_A0.x = dir * 1.57079637f;
			door->r_no_2_FE++;
		}
	}
};

static void DoorFallFix()
{
	// cmp byte [esi+845h],0 / fld [esi+414h] / je / fsub [1 degree]
	auto pattern = hook::pattern("80 BE 45 08 00 00 00 D9 86 14 04 00 00 74 39 DC 25");
	if (pattern.size() != 1)
	{
		spd::log()->error("{} -> pattern found {} times, not patching", __FUNCTION__, pattern.size());
		return;
	}

	uint8_t* start = pattern.get_first<uint8_t>(0);
	injector::MakeInline<DoorFallStep>(start, start + 0x8B);
	spd::log()->info("{} -> falling door scaled by frame time", __FUNCTION__);
}

static void DoorSpeedFix()
{
	// Anchor: the swing's pi/7 step load. The door routines span about 0x5C4F80 - 0x5CC400, with this at 0x5CAC38
	auto anchorPat = hook::pattern("D9 05 ? ? ? ? D9 1C 24 83 EC 08 D9 45 EC D9 5C 24 04 D9 86 A4 00 00 00");
	if (anchorPat.size() != 1)
	{
		spd::log()->error("{} -> anchor pattern found {} times, not patching", __FUNCTION__, anchorPat.size());
		return;
	}
	const uintptr_t anchor = (uintptr_t)anchorPat.get_first<uint8_t>(0);
	const uintptr_t lo = anchor - 0x5CB8 - 0x10;
	const uintptr_t hi = anchor + 0x17C8 + 0x10;

	int nStep = 0, nEase = 0, nTimer = 0;

	injector::MakeInline<DoorSwingStep_pi7>(anchor, anchor + 6);
	nStep++;

	auto pi6 = hook::pattern("D9 5D EC D9 05 B0 DA B0 00 EB");
	if (pi6.size() == 1)
	{
		injector::MakeInline<DoorSwingStep_pi6>(pi6.get_first<uint8_t>(3), pi6.get_first<uint8_t>(9));
		nStep++;
	}

	nEase += DoorHookAll<DoorEase>("DC 0D 08 E8 B0 00", 6, lo, hi);

	nTimer += DoorHookAll<DoorTimerInit<&cEmDoor::timer_40C, 20>>("C7 86 0C 04 00 00 14 00 00 00", 10, lo, hi);
	nTimer += DoorHookAll<DoorTimerInit<&cEmDoor::timer_40C, 7>>("C7 86 0C 04 00 00 07 00 00 00", 10, lo, hi);
	nTimer += DoorHookAll<DoorTimerInit<&cEmDoor::timer_40C, 2>>("C7 86 0C 04 00 00 02 00 00 00", 10, lo, hi);
	nTimer += DoorHookAll<DoorTimerInit<&cEmDoor::timer_410, 1>>("C7 86 10 04 00 00 01 00 00 00", 10, lo, hi);
	nTimer += DoorHookAll<DoorPushCancelWindow>("C7 87 28 04 00 00 2D 00 00 00", 10, lo, hi);

	spd::log()->info("{} -> door speed fix applied ({} swing steps, {} eases, {} timers)", __FUNCTION__, nStep, nEase, nTimer);
}

// Sound request queue consumer hook (replaces the allocator hook above, which could not tell sounds apart).
// Each tick the game plays and clears every request queued that tick. At 120 FPS an animation event finds its frame on
// several ticks in a row, so the same sound (same bank and cue) is queued again on the next 1-3 ticks. Drop a request
// only if the same sound from the same emitter (see below) was played less than one animation frame (fps/30 ticks) ago on an EARLIER tick.
// Different sounds, and the same sound queued several times on the same tick, always play.
static void(__cdecl* SeConsume_orig)(SE_REQUEST* entry) = nullptr;

// Recently played requests, as a hash of the whole 0x2C byte queue entry, and which tick they played on
struct SeConsumeRecord
{
	uint32_t hash = 0;
	uint32_t bankCue = 0;
	uint32_t frame = 0;
};
static SeConsumeRecord s_seConsumeRing[256];
static uint32_t s_seConsumeRingPos = 0;

// Trace only (VerboseLog): logs every sound request as it is played, with the sound ids, to see what repeats per tick.
static void __cdecl SeConsume_Hook(SE_REQUEST* entry)
{
	static int s_logged = 0;
	if (re4t::cfg->bVerboseLog && entry && s_logged < 6000)
	{
		s_logged++;
		spd::log()->info("[SePlayed] frame {} bank {} cue {:#x} emitter {:#010x} param {:#x}", (uint32_t)GlobalPtr()->frameCounter_530C,
			entry->bank_8, entry->cue_A, entry->emitter_10, entry->param_C);
	}
	SeConsume_orig(entry);
}

static void SeConsume_Install()
{
	// push esi / call SePlay / add esp,4 / xor ecx,ecx / mov [esi],cx / inc edi / cmp edi,40h / jl
	auto pattern = hook::pattern("56 E8 ? ? ? ? 83 C4 04 33 C9 66 89 0E 47 83 FF 40 7C");
	if (pattern.size() != 1)
	{
		spd::log()->error("{} -> pattern found {} times, not patching", __FUNCTION__, pattern.size());
		return;
	}

	uint8_t* call = pattern.get_first<uint8_t>(1);
	ReadCall(call, SeConsume_orig);
	InjectHook(call, SeConsume_Hook);
	spd::log()->info("{} -> sound request consume hook applied", __FUNCTION__);
}

static void SePlay_InstallTrace()
{
	auto pattern = hook::pattern("55 8B EC 83 EC 30 A1 ? ? ? ? 33 C5 89 45 FC 56 8B 75 08 8B 46 04");
	if (pattern.count_hint(1).empty())
		return;

	uint8_t* func = pattern.get(0).get<uint8_t>(0);

	// Trampoline: the 6 bytes we overwrite (push ebp / mov ebp,esp / sub esp,30h), then a jump back after them
	SePlay_trampoline = (uint8_t*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if (!SePlay_trampoline)
		return;
	memcpy(SePlay_trampoline, func, 6);
	SePlay_trampoline[6] = 0xE9;
	*(int32_t*)(SePlay_trampoline + 7) = int32_t((func + 6) - (SePlay_trampoline + 11));

	injector::MakeJMP(func, SePlay_Stub, true);

	spd::log()->info("{} -> sound effect trace installed", __FUNCTION__);

	// SeCall: push ebp / mov ebp,esp / push esi / push 58h
	auto pattern2 = hook::pattern("55 8B EC 56 6A 58 68 ? ? ? ? E8 ? ? ? ? 66 8B 45 08 8B 4D 0C");
	if (!pattern2.count_hint(1).empty())
	{
		uint8_t* func2 = pattern2.get(0).get<uint8_t>(0);
		SeCall_trampoline = (uint8_t*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
		if (SeCall_trampoline)
		{
			memcpy(SeCall_trampoline, func2, 6);
			SeCall_trampoline[6] = 0xE9;
			*(int32_t*)(SeCall_trampoline + 7) = int32_t((func2 + 6) - (SeCall_trampoline + 11));
			injector::MakeJMP(func2, SeCall_Stub, true);
			spd::log()->info("{} -> sound request trace installed", __FUNCTION__);
		}
	}

}

// Dead enemy dissolve (the sink): every tick the body is moved down by a fixed 6.0 and its fade is lowered by a fixed
// amount, while the timers around them already use deltaTime. The sink then lasts the right time but goes 2x (60) and
// 4x (120) too far, which also shows on slopes. Every enemy type has its own copy of this code. Each "fsubl [constant]"
// is pointed at a copy of the constant that gets multiplied by deltaTime every frame.
struct CorpseConst
{
	uint32_t origAddr;
	double base;
	double scaled;
};
static CorpseConst s_corpseConsts[16];
static int s_corpseConstCount = 0;

void CorpseSinkFix_Update()
{
	const double dt = re4t::cfg->bFixEnemyPhysicsAtHigherFPS ? GlobalPtr()->deltaTime_70 : 1.0;
	for (int i = 0; i < s_corpseConstCount; i++)
		s_corpseConsts[i].scaled = s_corpseConsts[i].base * dt;
}

static int CorpseSinkFix_Patch(const char* name, const char* pattern, int operandOffset)
{
	auto pat = hook::pattern(pattern);
	int patched = 0;
	for (size_t i = 0; i < pat.size(); i++)
	{
		uint8_t* operand = pat.get(i).get<uint8_t>(operandOffset);
		const uint32_t orig = *(uint32_t*)operand;

		CorpseConst* c = nullptr;
		for (int k = 0; k < s_corpseConstCount; k++)
			if (s_corpseConsts[k].origAddr == orig)
				c = &s_corpseConsts[k];
		if (!c)
		{
			if (s_corpseConstCount >= 16)
				continue;
			c = &s_corpseConsts[s_corpseConstCount++];
			c->origAddr = orig;
			c->base = *(const double*)(uintptr_t)orig;
			c->scaled = c->base;
		}

		injector::WriteMemory<uint32_t>(operand, (uint32_t)(uintptr_t)&c->scaled, true);
		patched++;
	}
	spd::log()->info("{} -> {}: {} site(s) scaled by deltaTime", __FUNCTION__, name, patched);
	return patched;
}

static void CorpseSinkFix()
{
	// y -= 6.0 ; (flds 0x98(%esi) ; fsubl [6.0] ; fstps 0x98(%esi))
	CorpseSinkFix_Patch("corpse sink", "D9 86 98 00 00 00 DC 25 18 E5 B0 00 D9 9E 98 00 00 00", 8);
	// fade -= amount ; (fsubl [amount] ; fstps 8(%ebp) ; flds 8(%ebp) ; fsts fade(%esi) ; fcompl [0.1])
	CorpseSinkFix_Patch("corpse fade", "DC 25 ? ? ? ? D9 5D 08 D9 45 08 D9 96 ? ? ? ? DC 1D 18 D7 B0 00", 2);
}

// Enemy slope/ground physics (sub-function of the enemy update, called once per tick for every enemy). It smooths several
// values with fixed per-tick factors (x * 0.9 + y * 0.1 and similar) and adds the result to the body position, so at 60
// and 120 FPS bodies and ragdolls slide down slopes 4x to 16x too far. Run it once per 30 FPS step like the game does at 30.
static void(__fastcall* EmSlopeMove_orig)(void* thisPtr, void* edx) = nullptr;

// The slope step is computed once per 30 FPS step, but applied in equal parts over every tick of that step, otherwise bodies
// jump forward once every few ticks while their limbs lag behind (visible as flicker above 30 FPS).
struct EmSlopePending
{
	void* em;
	float d[3];
	int left;
};
static EmSlopePending s_emSlopePending[256];


static EmSlopePending& EmSlopePendingFor(void* em)
{
	return s_emSlopePending[((uintptr_t)em >> 4) & 255];
}


// Ranges the slope routine moves or smooths
static const size_t kSlopeRadiiStart = offsetof(cModel, atari_2B4) + offsetof(cAtariInfo, m_radius_C);
static const size_t kSlopeRadiiSize = offsetof(cAtariInfo, m_hokan_24) - offsetof(cAtariInfo, m_radius_C);
static const size_t kSlopeSpdOff = offsetof(cEm10, Slope_spd_754);
static const size_t kSlopeTimersOff = offsetof(cEm10, Slope_timer_798);
static const size_t kSlopeTimersSize = offsetof(cEm10, Atk_wait_7A8) - offsetof(cEm10, Slope_timer_798);
static_assert(offsetof(cModel, atari_2B4) + offsetof(cAtariInfo, m_radius_C) == 0x2C0, "slope radii");
static_assert(offsetof(cAtariInfo, m_hokan_24) - offsetof(cAtariInfo, m_radius_C) == 0x18, "slope radii size");
static_assert(offsetof(cEm10, Slope_spd_754) == 0x754 && offsetof(cEm10, Slope_timer_798) == 0x798 && offsetof(cEm10, Atk_wait_7A8) == 0x7A8, "slope fields");

static void __fastcall EmSlopeMove_Hook(void* thisPtr, void* edx)
{
	if (!re4t::cfg->bFixEnemyPhysicsAtHigherFPS)
	{
		EmSlopeMove_orig(thisPtr, edx);
		return;
	}
	const int interval = CurrentFrameRate() / 30;
	if (interval > 1 && (GlobalPtr()->frameCounter_530C % interval) != 0)
	{
		// Not a 30 FPS step. The routine also tilts the body's rotation matrix to the slope, and that matrix is rebuilt from the body
		// angle every tick, so skipping the call makes the pose (joints, limbs) pop between tilted and not tilted every few ticks.
		// Run it anyway so the tilt is applied every tick, then put back everything it moves or smooths (position, slide values, timer).
		uint8_t* b = (uint8_t*)thisPtr;
		uint8_t pos[sizeof(Vec)], slide[kSlopeRadiiSize], smooth754[sizeof(float)], timer[kSlopeTimersSize];
		memcpy(pos, b + offsetof(cCoord, pos_94), sizeof(pos));
		memcpy(slide, b + kSlopeRadiiStart, sizeof(slide));
		memcpy(smooth754, b + kSlopeSpdOff, sizeof(smooth754));
		memcpy(timer, b + kSlopeTimersOff, sizeof(timer));
		EmSlopeMove_orig(thisPtr, edx);
		memcpy(b + offsetof(cCoord, pos_94), pos, sizeof(pos));
		memcpy(b + kSlopeRadiiStart, slide, sizeof(slide));
		// +0x468 (the slope tilt smoothing) is left running every tick like the game does: it ramps for a few ticks and is pulled back
		// on the 30 FPS step, and the limbs follow that ramp smoothly. Holding it constant makes the legs jitter.
		memcpy(b + kSlopeSpdOff, smooth754, sizeof(smooth754));
		memcpy(b + kSlopeTimersOff, timer, sizeof(timer));

		EmSlopePending& pend = EmSlopePendingFor(thisPtr);
		if (pend.em == thisPtr && pend.left > 0)
		{
			float* p = &((cCoord*)thisPtr)->pos_94.x;
			p[0] += pend.d[0]; p[1] += pend.d[1]; p[2] += pend.d[2];
			pend.left--;
		}
		return;
	}

	// The routine counts a timer down by deltaTime_70 on every call (the slide stops when the timer reaches 0). Since it now runs only
	// once per 30 FPS step, give it the whole step as its delta time, or the timer runs 2x/4x too slowly and bodies slide too long.
	const float savedDelta = GlobalPtr()->deltaTime_70;
	if (interval > 1)
		GlobalPtr()->deltaTime_70 = savedDelta * interval;
	float p0[3];
	memcpy(p0, &((cCoord*)thisPtr)->pos_94, sizeof(p0));
	EmSlopeMove_orig(thisPtr, edx);
	GlobalPtr()->deltaTime_70 = savedDelta;

	if (interval > 1)
	{
		// keep only the first part of the step now, the rest follows on the next ticks
		float* p = &((cCoord*)thisPtr)->pos_94.x;
		EmSlopePending& pend = EmSlopePendingFor(thisPtr);
		pend.em = thisPtr;
		pend.left = interval - 1;
		for (int i = 0; i < 3; i++)
		{
			pend.d[i] = (p[i] - p0[i]) / interval;
			p[i] = p0[i] + pend.d[i];
		}
	}

}

static void EmSlopeMoveFix()
{
	auto pattern = hook::pattern("E8 ? ? ? ? E8 ? ? ? ? 8B CE E8 ? ? ? ? 8B CE E8 ? ? ? ? 8B CE E8 ? ? ? ? E8");
	if (pattern.size() != 1)
	{
		spd::log()->info("{} -> enemy slope physics fix NOT applied (pattern matches: {})", __FUNCTION__, pattern.size());
		return;
	}

	uint8_t* call = pattern.get(0).get<uint8_t>(12);
	// the call goes straight to the function (not through a jump thunk)
	EmSlopeMove_orig = (void(__fastcall*)(void*, void*))injector::GetBranchDestination(call).as_int();
	InjectHook(call, EmSlopeMove_Hook, HookType::Call);
	spd::log()->info("{} -> enemy slope physics runs once per 30 FPS step", __FUNCTION__);
}

// The door routines (about 0x5C4F80 - 0x5CC400) already have their own deltaTime scaling (DoorSpeedFix), do not scale them twice.
static bool IsDoorCode(uintptr_t addr)
{
	return addr >= 0x5C0000 && addr < 0x5D0000;
}

// Some callers of the two turn helpers already multiply their step by deltaTime (Ashley's follow turns among them), so scaling it again
// made them turn 4x too slowly at 120 FPS. Look for that multiply in the 0x40 bytes before the call:
// "fld [reg+70h]" then fmul by memory, or "fmul [reg+70h]". If yaw (+0xA4) is stored after it, the multiply was for the yaw, not the step.
static bool IsStepAlreadyScaled(uintptr_t retAddr)
{
	const uint8_t* const end = (const uint8_t*)retAddr - 5; // the call instruction
	for (const uint8_t* p = end - 0x40; p + 3 <= end; p++)
	{
		bool scaled = p[0] == 0xD8 && p[1] >= 0x48 && p[1] <= 0x4F && p[1] != 0x4C && p[1] != 0x4D && p[2] == 0x70;
		if (!scaled && p[0] == 0xD9 && p[1] >= 0x40 && p[1] <= 0x47 && p[1] != 0x44 && p[1] != 0x45 && p[2] == 0x70)
		{
			for (const uint8_t* m = p + 3; m <= p + 11 && m + 2 <= end; m++)
				scaled |= (m[0] == 0xD8 || m[0] == 0xDC) && (m[1] == 0x0D || m[1] == 0x4D);
		}
		if (!scaled)
			continue;

		bool storesYaw = false;
		for (const uint8_t* m = p; m + 6 <= end; m++)
			storesYaw |= m[0] == 0xD9 && m[1] >= 0x90 && m[1] <= 0x9F && *(const uint32_t*)(m + 2) == 0xA4;
		if (!storesYaw)
			return true;
	}
	return false;
}

// Shared "turn towards a target" helper (0x6CF8C0, cdecl: from position, to position, current yaw, maximum step; returns the yaw change
// limited to +-maximum step). Enemies and NPCs call it once per tick with a fixed maximum step (pi/32 and others), so they turned
// 2x/4x faster at 60/120 FPS. Scale the step by deltaTime. A limit of pi or more means "no limit" (the caller wants the angle), keep those.
static float(__cdecl* TurnStep_orig)(float*, float*, float, float) = nullptr;

static float __cdecl TurnStep_Hook(float* from, float* to, float yaw, float maxStep)
{
	const float dt = GlobalPtr()->deltaTime_70;
	if (re4t::cfg->bFixEnemyBehaviorAtHigherFPS && dt > 0.0f && dt < 1.0f && maxStep > 0.0f && maxStep < 3.0f && !IsDoorCode((uintptr_t)_ReturnAddress()) && !IsStepAlreadyScaled((uintptr_t)_ReturnAddress()))
		maxStep *= dt;
	return TurnStep_orig(from, to, yaw, maxStep);
}

static void TurnStepFix()
{
	// the tail is what tells it apart from the two similar helpers right before it; the function starts 0x3F bytes earlier
	auto pat = hook::pattern("D8 65 10 D9 5D 0C D9 45 0C D9 1C 24 E8 ? ? ? ? D9 5D 0C 83 C4 04 D9 EE");
	if (pat.size() != 1)
	{
		spd::log()->info("{} -> pattern matches: {}, not applied", __FUNCTION__, pat.size());
		return;
	}
	uint8_t* func = pat.get(0).get<uint8_t>(0) - 0x3F;
	if (memcmp(func, "\x55\x8B\xEC\x8B\x45\x0C", 6) != 0)
	{
		spd::log()->info("{} -> unexpected function start, not applied", __FUNCTION__);
		return;
	}
	// trampoline: the first 6 bytes (push ebp / mov ebp,esp / mov eax,[ebp+0Ch]) and a jump back into the function
	uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	memcpy(tramp, func, 6);
	tramp[6] = 0xE9;
	*(int32_t*)(tramp + 7) = (int32_t)((func + 6) - (tramp + 11));
	TurnStep_orig = (float(__cdecl*)(float*, float*, float, float))tramp;
	injector::MakeJMP(func, TurnStep_Hook);
	spd::log()->info("{} -> enemy/NPC turn step scaled by deltaTime", __FUNCTION__);
}

// Angle approach helper (0x6CF990, cdecl: from, to, maximum; returns the wrapped difference limited to +-maximum). Enemies use it with
// from = 0 once per tick on a difference they already multiplied by 0.3 and with a fixed maximum (pi/20 for the approach turn), then add
// the result to their yaw: an eased turn that closes 30% of the gap each tick, so it ran 4x too fast at 120 FPS. Scale the result by
// deltaTime. A maximum of pi or more means the caller only wants the wrapped angle, keep those.
static float(__cdecl* AngleApproach_orig)(float, float, float) = nullptr;

static float __cdecl AngleApproach_Hook(float from, float to, float maxStep)
{
	const uintptr_t caller = (uintptr_t)_ReturnAddress();
	const float result = AngleApproach_orig(from, to, maxStep);
	const float dt = GlobalPtr()->deltaTime_70;
	if (re4t::cfg->bFixEnemyBehaviorAtHigherFPS && dt > 0.0f && dt < 1.0f && maxStep > 0.0f && maxStep < 3.0f && !IsDoorCode(caller) && !IsStepAlreadyScaled(caller))
		return result * dt;
	return result;
}

static void AngleApproachFix()
{
	auto pat = hook::pattern("55 8B EC D9 45 0C D8 65 08 D9 5D 0C D9 EE D9 45 0C D8 D1 DF E0 DD D9 D9 05 ? ? ? ? F6 C4 05");
	if (pat.size() != 1)
	{
		spd::log()->info("{} -> pattern matches: {}, not applied", __FUNCTION__, pat.size());
		return;
	}
	uint8_t* func = pat.get(0).get<uint8_t>(0);
	// trampoline: the first 6 bytes (push ebp / mov ebp,esp / fld [ebp+0Ch]) and a jump back into the function
	uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	memcpy(tramp, func, 6);
	tramp[6] = 0xE9;
	*(int32_t*)(tramp + 7) = (int32_t)((func + 6) - (tramp + 11));
	AngleApproach_orig = (float(__cdecl*)(float, float, float))tramp;
	injector::MakeJMP(func, AngleApproach_Hook);
	spd::log()->info("{} -> enemy eased turn scaled by deltaTime", __FUNCTION__);
}

// Flickering lights (torches, fires) change once per tick, so they flicker 2x / 4x faster at 60 / 120 FPS. Two sources:
//   - light move Id 1 (bio4.exe+0x251290) adds a new random offset to the light colour on every tick;
//   - light move Id 5 (bio4.exe+0x251700) and an effect routine (bio4.exe+0x2F6EB0) read the next brightness from a byte
//     table on every tick (cFlickerSeq).
// Both now change once per 30 FPS step.
static uint32_t FlickerTicksPerStep()
{
	const float dt = GlobalPtr()->deltaTime_70;
	if (!re4t::cfg->bFixMovingGeometrySpeed || !(dt > 0.0f) || dt >= 1.0f)
		return 1;
	return (uint32_t)(1.0f / dt + 0.5f);
}

static uint8_t(__cdecl* FlickerRandom)() = nullptr;

struct LightJitterRandomHook
{
	void operator()(injector::reg_pack& regs)
	{
		const uint32_t ticks = FlickerTicksPerStep();
		if (ticks == 1)
		{
			regs.eax = FlickerRandom();
			return;
		}

		// keep each light's random value for the whole step (esi = cLight)
		static std::unordered_map<uint32_t, std::pair<uint32_t, uint8_t>> held;
		const uint32_t step = GlobalPtr()->frameCounter_530C / ticks;
		auto it = held.find(regs.esi);
		if (it == held.end() || it->second.first != step)
			it = held.insert_or_assign(regs.esi, std::make_pair(step, FlickerRandom())).first;
		regs.eax = it->second.second;
	}
};

typedef uint8_t(__fastcall* FlickerSeqNext_t)(cFlickerSeq* seq, void* unused);
static FlickerSeqNext_t FlickerSeqNext_orig = nullptr;

static uint8_t __fastcall FlickerSeqNext_Hook(cFlickerSeq* seq, void* unused)
{
	const uint32_t ticks = FlickerTicksPerStep();
	uint8_t* const cursor = seq->cursor_4;
	const uint8_t value = FlickerSeqNext_orig(seq, unused);

	// only move on at the last tick of a step, the earlier ticks just look at the next value
	if (ticks > 1 && GlobalPtr()->frameCounter_530C % ticks != ticks - 1)
		seq->cursor_4 = cursor;
	return value;
}

static void LightFlickerFix()
{
	auto jitter = hook::pattern("0F BE 7E 7C E8 ? ? ? ? 0F B6 C0");
	auto lightSeq = hook::pattern("8D 4E 78 E8 ? ? ? ? 3C FF");
	auto espSeq = hook::pattern("8D 4E 13 E8 ? ? ? ? 3C FF");
	if (jitter.size() != 1 || lightSeq.size() != 1 || espSeq.size() != 1)
	{
		spd::log()->info("{} -> pattern matches: {} {} {} / 1 1 1, not applied", __FUNCTION__, jitter.size(), lightSeq.size(), espSeq.size());
		return;
	}

	uint8_t* jitterCall = jitter.get(0).get<uint8_t>(4);
	ReadCall(jitterCall, FlickerRandom);
	injector::MakeInline<LightJitterRandomHook>(jitterCall, jitterCall + 5);

	uint8_t* lightCall = lightSeq.get(0).get<uint8_t>(3);
	uint8_t* espCall = espSeq.get(0).get<uint8_t>(3);
	ReadCall(lightCall, FlickerSeqNext_orig);
	InjectHook(lightCall, FlickerSeqNext_Hook, HookType::Call);
	InjectHook(espCall, FlickerSeqNext_Hook, HookType::Call);

	spd::log()->info("{} -> light flicker runs in 30 FPS steps", __FUNCTION__);
}

// "Find its id": the bolt-flame is one of many dynamic sprites in the shared update pool.
// No inline hook (they crash). Instead, a background thread periodically reads the sprite
// pool from known globals and logs each dynamic sprite's vtable + state. The user can
// correlate the log timestamps with crossbow fire events to identify the flame's vtable.
#include <thread>
#include <atomic>

static std::atomic<bool> g_boltFlameTraceRunning{false};

static void BoltFlameTraceThread()
{
	g_boltFlameTraceRunning = true;
	int lastActive = -1;
	uint64_t startTick = GetTickCount64();
	uint64_t lastLog = 0;
	uint64_t lastDiag = 0;

	while (g_boltFlameTraceRunning.load())
	{
		// Read list base from global 0xc53660
		uint32_t listBase = *(uint32_t*)0xc53660;
		uint32_t arrayBase = 0;
		int count = -1;
		if (listBase)
		{
			arrayBase = *(uint32_t*)(listBase + 0xc5e0);
			count = *(int*)(listBase + 0xc5e8);
		}

		uint64_t t = GetTickCount64() - startTick;

		// DIAG: dump the raw pointers/count every ~2s so the log shows
		// WHICH guard is failing (listBase null? arrayBase null? count 0? >200?
		// or all fine but 0 active sprites?).
		if (t - lastDiag >= 2000)
		{
			int active = 0;
			if (arrayBase && count > 0 && count <= 4096)
			{
				for (int i = 0; i < count; i++)
					if (*(uint32_t*)(arrayBase + i * 0x168)) active++;
			}
			spd::log()->info("[BoltFlameTrace] DIAG listBase={:#010x} arrayBase={:#010x} count={} active={}",
				listBase, arrayBase, count, active);
			lastDiag = t;
		}

		if (arrayBase && count > 0 && count <= 4096)
		{
			int active = 0;
			for (int i = 0; i < count; i++)
			{
				uint8_t* sprite = (uint8_t*)(arrayBase + i * 0x168);
				if (*(uint32_t*)sprite) active++;  // vtable != 0
			}

			// Snapshot every ~200ms, and always when the active set changes
			// (sprite created/destroyed). Continuous age/size per sprite lets us
			// separate a state-reuse bug (age does NOT reset on reload) from a
			// rate bug (age resets to ~0 but climbs ~4x too fast at 120 FPS).
			if (t - lastLog >= 200 || active != lastActive)
			{
				spd::log()->info("[BoltFlameTrace] t={}ms active={} total={}", t, active, count);
				for (int i = 0; i < count; i++)
				{
					uint8_t* sprite = (uint8_t*)(arrayBase + i * 0x168);
					uint32_t vtable = *(uint32_t*)sprite;
					if (!vtable) continue;
					uint32_t parent = *(uint32_t*)(sprite + 0x24);
					uint32_t kind   = *(uint32_t*)(sprite + 0x28);
					uint32_t dyn    = *(uint32_t*)(sprite + 0x20) & 0x1000000 ? 1 : 0;
					float  age     = *(float*)(sprite + 0x58);
					float  w       = *(float*)(sprite + 0x74);
					float  h       = *(float*)(sprite + 0x78);
					spd::log()->info("  [{}] vt={:#010x} par={:#010x} kind={:#06x} dyn={} age={:.3f} {}x{}",
						i, vtable, parent, kind, dyn, age, (int)w, (int)h);
				}
				lastLog = t;
				lastActive = active;
			}
		}
		Sleep(50); // poll every 50ms
	}
}

static void TraceBoltFlame()
{
	if (!re4t::cfg->bTraceBoltFlame)
		return;
	spd::log()->info("[BoltFlameTrace] starting background trace thread");
	std::thread(BoltFlameTraceThread).detach();
}

// ---- bFixBoltFlame: clamp the crossbow loaded-bolt flame to its initial size ----
//
// The crossbow's loaded-bolt "flame" sprite is reused on reload (fire -> ready)
// instead of being re-initialized, so it keeps its grown size (the "ball of
// light", up to ~516x620) rather than resetting to its initial ~70x200. We don't
// have a clean inline hook for the EST/derived-vtable re-init (inline hooks
// mid-function crash), so a watchdog clamps any pooled bolt-flame back to its
// initial size the moment it has grown. The flame's identity is the "growing"
// sprite group (kinds 0x0237/0x023a/0x023e/0x0240/0x0243, initial 70x200).
//
// Sprite pool (confirmed): mgr = *0xC53660; arrayBase = mgr+0xC5E0;
// count = mgr+0xC5E8; stride = 0x168. Sprite fields: +0x28 kind (u32),
// +0x74 width (float), +0x78 height (float).
static constexpr float BoltFlameInitW = 70.0f;
static constexpr float BoltFlameInitH = 200.0f;
static std::atomic<bool> g_boltFlameFixRunning{false};
static std::atomic<uint32_t> g_boltFlameFixes{0};

static bool IsBoltFlameKind(uint32_t kind)
{
	switch (kind)
	{
	case 0x00000237:
	case 0x0000023a:
	case 0x0000023e:
	case 0x00000240:
	case 0x00000243:
		return true;
	default:
		return false;
	}
}

static void BoltFlameFixThread()
{
	g_boltFlameFixRunning = true;
	uintptr_t logCounter = 0;

	while (g_boltFlameFixRunning)
	{
		uintptr_t mgr = *(uintptr_t*)0xC53660;
		if (mgr && mgr > 0x10000)
		{
			uint32_t count = *(uint32_t*)(mgr + 0xC5E8);
			uintptr_t arr = *(uintptr_t*)(mgr + 0xC5E0);
			if (arr && arr > 0x10000 && count > 0 && count < 0x400)
			{
				uint8_t* base = (uint8_t*)arr;
				for (uint32_t i = 0; i < count; ++i)
				{
					uint8_t* s = base + i * 0x168;
					uint32_t kind = *(uint32_t*)(s + 0x28);
					if (!IsBoltFlameKind(kind))
						continue;

					float w = *(float*)(s + 0x74);
					float h = *(float*)(s + 0x78);
					// Only clamp a GROWN flame (the bug). A correctly-sized
					// flame (70x200) is left alone so we never fight a
					// legitimate first-bolt sprite.
					if (w > BoltFlameInitW + 1.0f || h > BoltFlameInitH + 1.0f)
					{
						*(float*)(s + 0x74) = BoltFlameInitW;
						*(float*)(s + 0x78) = BoltFlameInitH;
						uint32_t n = ++g_boltFlameFixes;
						if ((logCounter++ & 0x3F) == 0)
							spd::log()->info("[BoltFlameFix] clamped flame {} {}x{} -> {}x{}", i, w, h, BoltFlameInitW, BoltFlameInitH);
						if (n == 1 || (n & 0xFF) == 0)
							spd::log()->info("[BoltFlameFix] total resets: {}", n);
					}
				}
			}
		}
		Sleep(10); // poll every 10ms
	}
}

static void FixBoltFlame()
{
	if (!re4t::cfg->bFixBoltFlame)
		return;
	spd::log()->info("[BoltFlameFix] starting watchdog (initial size {}x{})", BoltFlameInitW, BoltFlameInitH);
	std::thread(BoltFlameFixThread).detach();
}

void re4t::init::FrameRateFixes()
{
	// DEBUG: isolate the bolt-flame's sprite id (vtable) by logging dynamic sprites' vtable + size
	TraceBoltFlame();

	// Fix: clamp the crossbow loaded-bolt flame back to its initial size on reload
	FixBoltFlame();

	// Fix the speed of falling items
	{
		// Treasure (emItem_R1_Drop) (Items from bird nests are handled by another function that already has deltaTime_70 applied to it)
		{
			auto pattern = hook::pattern("DC 25 ? ? ? ? 6A ? 83 EC ? 8D BE ? ? ? ? D9 9E ? ? ? ? B9");
			struct emItem_R1_Drop_hook
			{
				void operator()(injector::reg_pack& regs)
				{
					double vanillaSub = 10.0;
					
					if (re4t::cfg->bFixFallingItemsSpeed)
					{
						double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;

						// How many frames to wait until newSub is subtracted from pEm->Spd_62C.y.
						// On 30 fps, subtract every frame. On 60 fps, subtract every two frames, etc.
						int interval = (int)std::round(CurrentFrameRate() / 30);

						// Interval must be at least 1
						if (interval < 1)
							interval = 1;

						// Only apply the speed changes if the frame interval has passed
						if (GlobalPtr()->frameCounter_530C % interval == 0)
						{
							_asm {fsub newSub}
						}
					}
					else
					{
						_asm {fsub vanillaSub}
					}
				}
			}; injector::MakeInline<emItem_R1_Drop_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));
		}

		// Falling door locks (cObj12::fallMove, might affect a few other falling things too)
		{
			// Ajust the speed of the Y axis
			auto pattern = hook::pattern("DC 25 ? ? ? ? 50 8D 56 ? 52 50 D9 1E E8 ? ? ? ? C7 46");
			struct cObj12__fallMove_hook
			{
				void operator()(injector::reg_pack& regs)
				{
					double vanillaSub = 20.0;

					if (re4t::cfg->bFixFallingItemsSpeed)
					{
						double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;

						int interval = (int)std::round(CurrentFrameRate() / 30);

						// Interval must be at least 1
						if (interval < 1)
							interval = 1;

						// Only apply the speed changes if the frame interval has passed
						if (GlobalPtr()->frameCounter_530C % interval == 0)
						{
							_asm {fsub newSub}
						}
					}
					else
					{
						_asm {fsub vanillaSub}
					}
				}
			}; injector::MakeInline<cObj12__fallMove_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

			// Ajust the speed of all axis. Seems to be indepent from the calculation above.
			struct cObj12__setFall_hook
			{
				void operator()(injector::reg_pack& regs)
				{
					double vanillaMulti = 10.0;

					if (re4t::cfg->bFixFallingItemsSpeed)
					{
						double newMulti = GlobalPtr()->deltaTime_70 * vanillaMulti;
						_asm {fmul newMulti}
					}
					else
					{
						_asm {fmul vanillaMulti}
					}
				}
			}; 
			
			// First 3
			pattern = hook::pattern("DC 0D ? ? ? ? E8 ? ? ? ? 66 89 87");
			pattern.count(3).for_each_result([&](hook::pattern_match match) {
				injector::MakeInline<cObj12__setFall_hook>(match.get<uint32_t>(0), match.get<uint32_t>(6));
			});

			// 4, 5
			pattern = hook::pattern("DC 0D ? ? ? ? E8 ? ? ? ? 8B ? ? 66 89 ? ? E8 ? ? ? ? D8");
			pattern.count(2).for_each_result([&](hook::pattern_match match) {
				injector::MakeInline<cObj12__setFall_hook>(match.get<uint32_t>(0), match.get<uint32_t>(6));
			});

			// Last
			pattern = hook::pattern("DC 0D ? ? ? ? E8 ? ? ? ? 8D 54 76");
			injector::MakeInline<cObj12__setFall_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));
		}
	}

	// Fix the speed of opening drawers/boxes/cabinets/etc
	{
		// r104_openShelf_main, r129_openShelf_main_mb, r12a_openShelf_main_mb
		auto pattern = hook::pattern("DC 35 ? ? ? ? 6A ? 6A ? 6A ? 6A ? 6A ? 6A ? D9 5D ? E8 ? ? ? ? 83 C4 ? BF ? ? ? ? EB");
		struct r104_r129_r12a_openShelf_main_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaDiv = 30.0;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newDiv = vanillaDiv / GlobalPtr()->deltaTime_70;
					_asm {fdiv newDiv}
				}
				else
				{
					_asm {fdiv vanillaDiv}
				}
			}
		};

		pattern.count(3).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r104_r129_r12a_openShelf_main_hook>(match.get<uint32_t>(0), match.get<uint32_t>(6));
		});

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 04 4F 75 DE 5F 5E 8B E5 5D C3");
		struct r104_r129_r12a_openShelf_main_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					// The dec asm instruction later will set up the flag to get out of the loop when regs.edi is decreased to 0.
					// We replace the timer here with our own float, and when the loop should end, we make regs.edi "1", so the dec
					// instruction gets us out of the loop.
					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.edi = 1;
					}
					else
					{
						regs.edi = 30;
					}
				}
			}
		};

		pattern.count(3).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r104_r129_r12a_openShelf_main_hook_new_timer>(match.get<uint32_t>(0), match.get<uint32_t>(5));
		});

		// r106_openShelf_main, r128_openShelf_main_mb, r507_openShelf_main_mb
		pattern = hook::pattern("DD 05 ? ? ? ? 6A ? DC F9 6A ? 6A ? 6A ? 6A ? 6A ? D9 C9 D9");
		struct r106_r128_r507_openShelf_main_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = 30.0;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newNum = vanillaNum / GlobalPtr()->deltaTime_70;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		};

		pattern.count(3).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r106_r128_r507_openShelf_main_hook>(match.get<uint32_t>(0), match.get<uint32_t>(6));
		});

		pattern = hook::pattern("D9 45 ? D8 80 ? ? ? ? D9 98 ? ? ? ? E8 ? ? ? ? 83 C4 ? 4B 75 ? 5B 5F");
		struct r106_r128_r507_openShelf_main_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.ebx = 1;
					}
					else
					{
						regs.ebx = 30;
					}
				}
			}
		};

		pattern.count(3).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r106_r128_r507_openShelf_main_hook_new_timer>(match.get<uint32_t>(15), match.get<uint32_t>(20));
		});

		// r20d_openShelf_main
		pattern = hook::pattern("DC 25 ? ? ? ? D9 98 ? ? ? ? 8B 87");
		struct r20d_openShelf_main_hook_pos
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaSub = 0.07400000095367432;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;
					_asm {fsub newSub}
				}
				else
				{
					_asm {fsub vanillaSub}
				}
			}
		}; injector::MakeInline<r20d_openShelf_main_hook_pos>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		struct r20d_openShelf_main_hook_neg
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaSub = -0.07400000095367432;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;
					_asm {fsub newSub}
				}
				else
				{
					_asm {fsub vanillaSub}
				}
			}
		}; injector::MakeInline<r20d_openShelf_main_hook_neg>(pattern.count(1).get(0).get<uint32_t>(24), pattern.count(1).get(0).get<uint32_t>(30));

		struct r20d_openShelf_main_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.ebx = 1;
					}
					else
					{
						regs.ebx = 30;
					}
				}
			}
		}; injector::MakeInline<r20d_openShelf_main_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(36), pattern.count(1).get(0).get<uint32_t>(41));

		// r20e_openShelf_main
		pattern = hook::pattern("DD 05 ? ? ? ? D9 80 ? ? ? ? 6A 01 D8 C1 D9 98");
		struct r20e_openShelf_main_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = 0.07400000095367432;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		}; injector::MakeInline<r20e_openShelf_main_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		struct r20e_openShelf_main_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.ebx = 1;
					}
					else
					{
						regs.ebx = 30;
					}
				}
			}
		}; injector::MakeInline<r20e_openShelf_main_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(40), pattern.count(1).get(0).get<uint32_t>(45));

		// r104_openBox_main, r129_openBox_main_mb, r12a_openBox_main_mb, r200_openBox_main, r22e_openBox_main_mb
		pattern = hook::pattern("DC 05 ? ? ? ? D9 98 ? ? ? ? E8 ? ? ? ? 83 C4 ? 4F 75 ? 5F 5E 5D C3");
		struct r104_r129_r12a_r200_r22e_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 0.05666666850447655;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;
					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		};

		struct r104_r129_r12a_r200_r22e_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.edi = 1;
					}
					else
					{
						regs.edi = 30;
					}
				}
			}
		};

		pattern.count(5).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r104_r129_r12a_r200_r22e_hook>(match.get<uint32_t>(0), match.get<uint32_t>(6));
			injector::MakeInline<r104_r129_r12a_r200_r22e_hook_new_timer>(match.get<uint32_t>(12), match.get<uint32_t>(17));
		});

		// r202_openBox_main, r20e_openBox_main
		pattern = hook::pattern("D9 05 ? ? ? ? 57 51 8D 45 ? D9 1C ? 50 8D 4D");
		struct r202_r20e_openBox_main_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = 0.033333335;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		}; injector::MakeInline<r202_r20e_openBox_main_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("D9 05 ? ? ? ? 57 51 8D 55 ? D9 1C ? 52 8D 45"); // r20e_openBox_main
		injector::MakeInline<r202_r20e_openBox_main_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 10 4F 75 DD 5F 8B 4D FC 33 CD 5E E8 ? ? ? ? 8B E5 5D C3");
		struct r202_r20e_openBox_main_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.edi = 1;
					}
					else
					{
						regs.edi = 30;
					}
				}
			}
		}; 

		pattern.count(2).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r202_r20e_openBox_main_hook_new_timer>(match.get<uint32_t>(0), match.get<uint32_t>(5));
		});

		// r326_openBox_main, r51b_openBox_main_mb
		pattern = hook::pattern("D9 05 ? ? ? ? 51 8D 45 ? D9 1C ? 50 8D 4D ? 51 E8 ? ? ? ? D9 05 ? ? ? ? 83 C4");
		struct r326_r51b_openBox_main_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = 0.033333335;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		};
		
		pattern.count(2).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r326_r51b_openBox_main_hook>(match.get<uint32_t>(0), match.get<uint32_t>(6));
			injector::MakeInline<r326_r51b_openBox_main_hook>(match.get<uint32_t>(23), match.get<uint32_t>(29));
		});

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 04 FF 4D C8 75 9F 8B 4D FC 5F 5E 33 CD 5B E8 ? ? ? ? 8B E5 5D C3");
		struct r326_r51b_openBox_main_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						*(uint32_t*)(regs.ebp - 0x38) = 1;
					}
					else
					{
						*(uint32_t*)(regs.ebp - 0x38) = 30;
					}
				}
			}
		};

		pattern.count(2).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r326_r51b_openBox_main_hook_new_timer>(match.get<uint32_t>(0), match.get<uint32_t>(5));
		});

		// r20d_openDrawer_main 
		pattern = hook::pattern("D9 05 ? ? ? ? 53 51 8D 45 ? D9 1C ? 50 8D 4D");
		struct r20d_openDrawer_main_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = 0.033333335;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		}; injector::MakeInline<r20d_openDrawer_main_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 04 4B 75 CD 5B 8B 4D FC 5F 33 CD 5E E8 ? ? ? ? 8B E5");
		struct r20d_openDrawer_main_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.ebx = 1;
					}
					else
					{
						regs.ebx = 30;
					}
				}
			}
		}; injector::MakeInline<r20d_openDrawer_main_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(5));

		// r107_openKiln_main
		pattern = hook::pattern("DC 35 ? ? ? ? 6A ? 6A ? 6A ? 6A ? 6A ? 6A ? D9");
		struct r107_openKiln_main_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaDiv = 30.0;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newDiv = vanillaDiv / GlobalPtr()->deltaTime_70;
					_asm {fdiv newDiv}
				}
				else
				{
					_asm {fdiv vanillaDiv}
				}
			}
		}; injector::MakeInline<r107_openKiln_main_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("8B 87 ? ? ? ? D8 80 ? ? ? ? D9 98 ? ? ? ? E8 ? ? ? ? 83 C4 ? 4B 75 ? 5B");
		struct r107_openKiln_main_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.ebx = 1;
					}
					else
					{
						regs.ebx = 30;
					}
				}
			}
		}; injector::MakeInline<r107_openKiln_main_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(18), pattern.count(1).get(0).get<uint32_t>(23));

		// r315_TanaOpen, r515_TanaOpen
		pattern = hook::pattern("D9 05 ? ? ? ? 83 C4 ? D9 5D ? 83 FE ? 75 ? D9 05 ? ? ? ? D9 5D ? BF");
		struct r315_r515_TanaOpen_hook_1_pos
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = 26.666666;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		};

		struct r315_r515_TanaOpen_hook_1_neg
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = -26.666666;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		};

		pattern.count(2).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r315_r515_TanaOpen_hook_1_pos>(match.get<uint32_t>(0), match.get<uint32_t>(6));
			injector::MakeInline<r315_r515_TanaOpen_hook_1_neg>(match.get<uint32_t>(17), match.get<uint32_t>(23));
		});

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 08 4F 75 DE 5F 5E 5D C3");
		struct r315_r515_TanaOpen_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.edi = 1;
					}
					else
					{
						regs.edi = 30;
					}
				}
			}
		};

		pattern.count(2).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r315_r515_TanaOpen_hook_new_timer>(match.get<uint32_t>(0), match.get<uint32_t>(5));
		});

		// sub_7B49E0 (secret compartment in r50f's box)
		pattern = hook::pattern("DC 25 ? ? ? ? D9 9E ? ? ? ? 6A ? E8 ? ? ? ? 83");
		struct sub_7B49E0_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaSub = 0.05166666582226753;

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;
					_asm {fsub newSub}
				}
				else
				{
					_asm {fsub vanillaSub}
				}
			}
		}; injector::MakeInline<sub_7B49E0_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		struct sub_7B49E0_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixCompartmentsOpeningSpeed)
				{
					// Set up new timer
					static float timer = 30.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 30.0f; // Reset timer
						regs.edi = 1;
					}
					else
					{
						regs.edi = 30;
					}
				}
			}
		}; injector::MakeInline<sub_7B49E0_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(14), pattern.count(1).get(0).get<uint32_t>(19));

		// OpenBoxMain
		pattern = hook::pattern("E8 ? ? ? ? 83 C4 18 5D E9 ? ? ? ? 3D ? ? ? ? 75 1A 6A FF 6A 36");
		ReadCall(injector::GetBranchDestination(pattern.count(1).get(0).get<uint32_t>(0)).as_int(), OpenBoxMain_orig);
		InjectHook(injector::GetBranchDestination(pattern.count(1).get(0).get<uint32_t>(0)).as_int(), OpenBoxMain_hook, HookType::Jump);
	}

	// Walls/etc/etc
	{
		// r20d_moveWall
		auto pattern = hook::pattern("DC 35 ? ? ? ? 6A ? D9 5D ? E8 ? ? ? ? 83 C4 ? A3");
		struct r20d_moveWall_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaDiv = 90.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newDiv = vanillaDiv / GlobalPtr()->deltaTime_70;
					_asm {fdiv newDiv}
				}
				else
				{
					_asm {fdiv vanillaDiv}
				}
			}
		}; injector::MakeInline<r20d_moveWall_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 04 47 89 7D E8");
		struct r20d_moveWall_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					// Set up new timer
					static float timer = 0.0f;

					if (timer < 90.0f)
					{
						timer += GlobalPtr()->deltaTime_70;
						regs.edi = 1;
					}
					else
					{
						timer = 0.0f; // Reset timer
						regs.edi = 91;
					}
				}
			}
		}; injector::MakeInline<r20d_moveWall_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(5));

		// r20e_moveCrestDoor
		pattern = hook::pattern("DC 05 ? ? ? ? D9 9E ? ? ? ? E8 ? ? ? ? 83 C4 04 4F 75 E1 A1");
		struct r20e_moveCrestDoor_opening_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 40.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;
					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		}; injector::MakeInline<r20e_moveCrestDoor_opening_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		struct r20e_moveCrestDoor_opening_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					// Set up new timer
					static float timer = 75.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 75.0f; // Reset timer
						regs.edi = 1;
					}
					else
					{
						regs.edi = 75;
					}
				}
			}
		}; injector::MakeInline<r20e_moveCrestDoor_opening_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(12), pattern.count(1).get(0).get<uint32_t>(17));

		pattern = hook::pattern("DC 05 ? ? ? ? D9 5D ? D9 81 ? ? ? ? DE D9");
		struct r20e_moveCrestDoor_closing_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 15.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;

					// Applying deltaTime twice was the only way I managed to make the 240fps speed match the 30fps one. Not sure why.
					newAdd *= GlobalPtr()->deltaTime_70;

					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		}; injector::MakeInline<r20e_moveCrestDoor_closing_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("DC 05 ? ? ? ? D9 5D ? D9 86 ? ? ? ? D9 81");
		injector::MakeInline<r20e_moveCrestDoor_closing_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		// r20e_moveArmorStatue
		pattern = hook::pattern("DD 05 ? ? ? ? 09 46 ? D8 F9 09 47");
		struct r20e_moveArmorStatue_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = 90.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newNum = vanillaNum / GlobalPtr()->deltaTime_70;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		}; injector::MakeInline<r20e_moveArmorStatue_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 04 4B 75 CA 8B 96 ? ? ? ? D9 05 ? ? ? ? D9 92");
		struct r20e_moveArmorStatue_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					// Set up new timer
					static float timer = 90.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 90.0f; // Reset timer
						regs.ebx = 1;
					}
					else
					{
						regs.ebx = 90;
					}
				}
			}
		}; injector::MakeInline<r20e_moveArmorStatue_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(5));

		// r21b_DoorOpen
		pattern = hook::pattern("DC 25 ? ? ? ? D9 9E ? ? ? ? E8 ? ? ? ? D9 05 ? ? ? ? 83 C4 ? D8 96");
		struct r21b_DoorOpen_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaSub = 60.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;

					_asm {fsub newSub}
				}
				else
				{
					_asm {fsub vanillaSub}
				}
			}
		}; injector::MakeInline<r21b_DoorOpen_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		// r21b_GetDragonBall
		pattern = hook::pattern("DC 25 ? ? ? ? D9 1E E8 ? ? ? ? D9 05 ? ? ? ? 83 C4");
		struct r21b_GetDragonBall_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaSub = 50.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;

					_asm {fsub newSub}
				}
				else
				{
					_asm {fsub vanillaSub}
				}
			}
		}; injector::MakeInline<r21b_GetDragonBall_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		// R31bExecFallRoom
		pattern = hook::pattern("33 C5 89 45 ? 53 8B 5D ? 8B 04 9D");
		struct R31bExecFallRoom_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				// Code we overwrote
				regs.eax ^= regs.ebp;
				*(uint32_t*)(regs.ebp - 0x4) = regs.eax;

				// The speed of the falling room is passed as an argument to this function, so we just manipulate it at the start.
				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					*(float*)(regs.ebp + 0xC) *= GlobalPtr()->deltaTime_70;
				}
			}
		}; injector::MakeInline<R31bExecFallRoom_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(5));

		// cR31CDoor::close 
		pattern = hook::pattern("D9 05 ? ? ? ? 80 48 ? ? 8B 46 ? 80 48 ? ? D9 5E");
		struct cR31CDoor__close_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = -60.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		}; injector::MakeInline<cR31CDoor__close_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));	
		
		// r327_DoorOpen
		pattern = hook::pattern("DC 05 ? ? ? ? D9 9E ? ? ? ? E8 ? ? ? ? D9 05 ? ? ? ? 83 C4 ? D8 96");
		struct r327_DoorOpen_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 40.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;
					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		}; injector::MakeInline<r327_DoorOpen_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		// r501_openCover_mb
		pattern = hook::pattern("DC 35 ? ? ? ? D9 5D ? D9 80 ? ? ? ? D9 C9 DC 0D ? ? ? ? DE E9 D9 98");
		struct r501_openCover_mb_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaDiv = 25.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newDiv = vanillaDiv / GlobalPtr()->deltaTime_70;
					_asm {fdiv newDiv}
				}
				else
				{
					_asm {fdiv vanillaDiv}
				}
			}
		}; injector::MakeInline<r501_openCover_mb_hook>(pattern.count(2).get(0).get<uint32_t>(0), pattern.count(2).get(0).get<uint32_t>(6));

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 04 4F 75 DE 8B 86 ? ? ? ? D9");
		struct r501_openCover_mb_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					// Set up new timer
					static float timer = 25.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 25.0f; // Reset timer
						regs.edi = 1;
					}
					else
					{
						regs.edi = 25;
					}
				}
			}
		}; injector::MakeInline<r501_openCover_mb_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(5));

		// cR50fDoor::open
		pattern = hook::pattern("DC 05 ? ? ? ? D9 98 ? ? ? ? 8B 4E ? D9 46 ? D8 46 ? D9 81 ? ? ? ? D8 D9 DF E0 F6 C4 ? 75 ? D9 99 ? ? ? ? FE 46 ? 5E");
		struct cR50fDoor__open_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 40.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;
					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		}; injector::MakeInline<cR50fDoor__open_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		// cR50fDoor::close
		pattern = hook::pattern("D9 05 ? ? ? ? 50 D9 5E 1C 6A 00 6A 00 05 ? ? ? ? 50 6A 26 E8");
		struct cR50fDoor__close_hook_1
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = -40.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;
					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		}; injector::MakeInline<cR50fDoor__close_hook_1>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("DC 25 ? ? ? ? D9 5D FC D9 45 FC D9 56 1C D8 80 ? ? ? ? D9 98");
		struct cR50fDoor__close_hook_2
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaSub = 10.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;

					int interval = (int)std::round(CurrentFrameRate() / 30);

					// Interval must be at least 1
					if (interval < 1)
						interval = 1;

					// Only apply the speed changes if the frame interval has passed
					if (GlobalPtr()->frameCounter_530C % interval == 0)
					{
						_asm {fsub newSub}
					}
				}
				else
				{
					_asm {fsub vanillaSub}
				}
			}
		}; injector::MakeInline<cR50fDoor__close_hook_2>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));
		
		// R50fExecCageMain_mb
		pattern = hook::pattern("DE CA D9 C9 DC 35 ? ? ? ? DE E9 D9 5D ? D9");
		struct R50fExecCageMain_mb_hook_1
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaDiv = 20.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newDiv = vanillaDiv / GlobalPtr()->deltaTime_70;
					_asm {fdiv newDiv}
				}
				else
				{
					_asm {fdiv vanillaDiv}
				}
			}
		}; 
		
		injector::MakeInline<R50fExecCageMain_mb_hook_1>(pattern.count(6).get(0).get<uint32_t>(4), pattern.count(6).get(0).get<uint32_t>(10));
		injector::MakeInline<R50fExecCageMain_mb_hook_1>(pattern.count(6).get(1).get<uint32_t>(4), pattern.count(6).get(1).get<uint32_t>(10));
		injector::MakeInline<R50fExecCageMain_mb_hook_1>(pattern.count(6).get(2).get<uint32_t>(4), pattern.count(6).get(2).get<uint32_t>(10));

		pattern = hook::pattern("89 75 ? 83 FE ? 0F 8C ? ? ? ? 8B 0D ? ? ? ? 6A");
		struct R50fExecCageMain_mb_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// Code we overwrote
				*(uint32_t*)(regs.ebp - 0x2C) = regs.esi;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					// Set up new timer
					static float timer = 0.0f;

					timer += GlobalPtr()->deltaTime_70;

					if (timer < 20.0f)
					{
						regs.ef |= (1 << regs.sign_flag); // The sign flag prevents the loop from breaking
					}
					else
					{
						timer = 0.0f; // Reset timer
					}
				}
				else if ((int)regs.esi < 20)
				{
					regs.ef |= (1 << regs.sign_flag);
				}
			}
		}; injector::MakeInline<R50fExecCageMain_mb_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		// r405_em_set (Door opening)
		pattern = hook::pattern("DC 05 ? ? ? ? 6A 01 D9 98 ? ? ? ? E8 ? ? ? ? 83 C4 08");
		struct r405_em_set_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 120.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;
					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		}; injector::MakeInline<r405_em_set_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		struct r405_em_set_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					// Set up new timer
					static float timer = 25.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 25.0f; // Reset timer
						regs.esi = 1;
					}
					else
					{
						regs.esi = 25;
					}
				}
			}
		}; injector::MakeInline<r405_em_set_hook_new_timer>(pattern.count(1).get(0).get<uint32_t>(14), pattern.count(1).get(0).get<uint32_t>(19));

		// r502_OpenCloseCover, r108_openCover
		pattern = hook::pattern("DC 05 ? ? ? ? 8B 15 ? ? ? ? 83 C4 ? D9 5D ? D9 45");
		struct r108_r502_Cover_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 10.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;
					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		};

		pattern.count(3).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<r108_r502_Cover_hook>(match.get<uint32_t>(0), match.get<uint32_t>(6));
		});

		// sub_7A32B0 (r502's gate)
		pattern = hook::pattern("DC 25 ? ? ? ? 68 ? ? ? ? D9 98 ? ? ? ? E8");
		struct sub_7A32B0_hook_1
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaSub = 132.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;

					_asm {fsub newSub}
				}
				else
				{
					_asm {fsub vanillaSub}
				}
			}
		}; injector::MakeInline<sub_7A32B0_hook_1>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("DC 05 ? ? ? ? 68 ? ? ? ? D9 98 ? ? ? ? E8");
		struct sub_7A32B0_hook_2
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 132.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;
					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		}; injector::MakeInline<sub_7A32B0_hook_2>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("E8 ? ? ? ? 83 C4 ? 4E 75 ? 8B 0D ? ? ? ? 8B 91 ? ? ? ? 56 52 E8");
		struct sub_7A32B0_hook_new_timer
		{
			void operator()(injector::reg_pack& regs)
			{
				// code we replaced
				bio4::SceSleep(1);

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					// Set up new timer
					static float timer = 25.0f;

					timer -= GlobalPtr()->deltaTime_70;

					if (timer <= 0.0f)
					{
						timer = 25.0f; // Reset timer
						regs.esi = 1;
					}
					else
					{
						regs.esi = 25;
					}
				}
			}
		};

		pattern.count(2).for_each_result([&](hook::pattern_match match) {
			injector::MakeInline<sub_7A32B0_hook_new_timer>(match.get<uint32_t>(0), match.get<uint32_t>(5));
		});

		// r305_ShutterCtrl
		pattern = hook::pattern("B9 ? ? ? ? F7 F9 C7 45 ? ? ? ? ? 81 C2 ? ? ? ? 89");
		struct r305_ShutterCtrl_hook_1
		{
			void operator()(injector::reg_pack& regs)
			{
				int vanillaNum = 30;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					int newNum = CurrentFrameRate();

					regs.ecx = newNum;
				}
				else
				{
					regs.ecx = vanillaNum;
				}
			}
		}; injector::MakeInline<r305_ShutterCtrl_hook_1>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(5));

		pattern = hook::pattern("81 C2 ? ? ? ? 89 55 DC E9 ? ? ? ? 80 B9 ? ? ? ? ? 74 08 8B 81");
		struct r305_ShutterCtrl_hook_2
		{
			void operator()(injector::reg_pack& regs)
			{
				int vanillaAdd = 180;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					int newAdd = (int)std::round((float)vanillaAdd / GlobalPtr()->deltaTime_70);

					regs.edx += newAdd;
				}
				else
				{
					regs.edx += vanillaAdd;
				}
			}
		}; injector::MakeInline<r305_ShutterCtrl_hook_2>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		// cR305Shutter::open 
		pattern = hook::pattern("DC 05 ? ? ? ? D9 98 ? ? ? ? 8B 4E 04 D9 46 14");
		struct cR305Shutter__open_hook
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaAdd = 200.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newAdd = GlobalPtr()->deltaTime_70 * vanillaAdd;

					_asm {fadd newAdd}
				}
				else
				{
					_asm {fadd vanillaAdd}
				}
			}
		}; injector::MakeInline<cR305Shutter__open_hook>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		// cR305Shutter::close
		pattern = hook::pattern("D9 05 ? ? ? ? 8B 46 30 D9 5E 18 6A 00 50 E8 ? ? ? ? 8B");
		struct cR305Shutter__close_hook_1
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaNum = -40.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newNum = GlobalPtr()->deltaTime_70 * vanillaNum;

					_asm {fld newNum}
				}
				else
				{
					_asm {fld vanillaNum}
				}
			}
		}; injector::MakeInline<cR305Shutter__close_hook_1>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));

		pattern = hook::pattern("DC 25 ? ? ? ? D9 5E ? D9 81 ? ? ? ? D9 46 ? DE D9 DF E0 F6 C4 ? 0F 85 ? ? ? ? D9 46 ? D9 99");
		struct cR305Shutter__close_hook_2
		{
			void operator()(injector::reg_pack& regs)
			{
				double vanillaSub = 40.0;

				if (re4t::cfg->bFixMovingGeometrySpeed)
				{
					double newSub = GlobalPtr()->deltaTime_70 * vanillaSub;

					int interval = (int)std::round(CurrentFrameRate() / 30);

					// Interval must be at least 1
					if (interval < 1)
						interval = 1;

					// Only apply the speed changes if the frame interval has passed
					if (GlobalPtr()->frameCounter_530C % interval == 0)
					{
						_asm {fsub newSub}
					}
				}
				else
				{
					_asm {fsub vanillaSub}
				}
			}
		}; injector::MakeInline<cR305Shutter__close_hook_2>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(6));
	}

	// Fix character backwards turning speed
	// (SmoothAnalogTurning in ControllerTweaks.cpp changes the pattern match counts here)
	// is pl_R1_Crouch even used in the game anywhere? I suspect it's leftover code from RE3.5
	{
		struct TurnSpeedSubtract
		{
			void operator()(injector::reg_pack& regs)
			{
				float cPlayer__SPEED_WALK_TURN = 0.04188790545f; // game calcs this on startup, always seems to be same value
				float newTurnSpeed = GlobalPtr()->deltaTime_70 * cPlayer__SPEED_WALK_TURN;

				if (re4t::cfg->bFixTurningSpeed)
					_asm {fsub newTurnSpeed}
				else
					_asm {fsub cPlayer__SPEED_WALK_TURN}
			}
		};

		auto pattern = hook::pattern("D8 25 ? ? ? ? D9 ? A4 00 00 00");

		// 0x766069 - pl_R1_Crouch
		// 0x7660b6 - pl_R1_Crouch
		// 0x766167 - pl_R1_Crouch
		// 0x7661b4 - pl_R1_Crouch
		for (int i = 0; i < 4; i++)
			injector::MakeInline<TurnSpeedSubtract>(pattern.count(4).get(i).get<uint32_t>(0), pattern.count(4).get(i).get<uint32_t>(6));

		struct TurnSpeedAdd
		{
			void operator()(injector::reg_pack& regs)
			{
				float cPlayer__SPEED_WALK_TURN = 0.04188790545f; // game calcs this on startup, always seems to be same value
				float newTurnSpeed = GlobalPtr()->deltaTime_70 * cPlayer__SPEED_WALK_TURN;

				if (re4t::cfg->bFixTurningSpeed)
					_asm {fadd newTurnSpeed}
				else
					_asm {fadd cPlayer__SPEED_WALK_TURN}
			}
		};

		pattern = hook::pattern("D8 05 ? ? ? ? D9 ? A4 00 00 00");

		// 0x76607b - pl_R1_Crouch
		// 0x7660a4 - pl_R1_Crouch
		// 0x766179 - pl_R1_Crouch
		// 0x7661a2 - pl_R1_Crouch
		for (int i = 0; i < 4; i++)
			injector::MakeInline<TurnSpeedAdd>(pattern.count(4).get(i).get<uint32_t>(0), pattern.count(4).get(i).get<uint32_t>(6));
	}

	// Del Lago harpoon: while the spear is out the game multiplies the stick values by deltaTime, but still needs them
	// to exceed 30 to set the stick direction bits (full tilt: 63 at 30FPS, 31 at 60FPS, 15 at 120FPS). Scale the 30 too
	{
		struct StickDirDeadzone
		{
			void operator()(injector::reg_pack& regs)
			{
				float deadzone = 30.0f;
				if (re4t::cfg->bFixTurningSpeed &&
					FlagIsSet(GlobalPtr()->flags_STATUS_0_501C, uint32_t(Flags_STATUS::STA_PL_SPEAR_SET)))
					deadzone *= GlobalPtr()->deltaTime_70;

				_asm {fld deadzone}
			}
		};

		auto pattern = hook::pattern("D9 05 ? ? ? ? D9 C2 DE CB D9 C1 DE CA");
		if (pattern.size() == 1)
		{
			injector::MakeInline<StickDirDeadzone>(pattern.get_first<uint8_t>(0), pattern.get_first<uint8_t>(6));
			spd::log()->info("{} -> harpoon stick direction fix applied", __FUNCTION__);
		}
		else
			spd::log()->error("{} -> harpoon stick pattern found {} times, not patching", __FUNCTION__, pattern.size());
	}

	// Mercenaries: fix doubling of the village stage's passive difficulty gain in 60fps NTSC mode
	{
		static float fMercsDeltaTimer = 0.0F;

		auto pattern = hook::pattern("A1 ? ? ? ? 80 ? ? 00 74 ? 6A 0E"); // R400Main());
		struct MercsModeFPSFix
		{
			void operator()(injector::reg_pack& regs)
			{
				fMercsDeltaTimer += GlobalPtr()->deltaTime_70;
				if (fMercsDeltaTimer >= 1.0F)
				{
					fMercsDeltaTimer -= 1.0F;
					regs.ef &= ~(1 << regs.zero_flag); // call j_GameAddPoint(LVADD_TIMECOUNT);
				}
				else
					regs.ef |= (1 << regs.zero_flag);
			}
		}; injector::MakeInline<MercsModeFPSFix>(pattern.count(1).get(0).get<uint32_t>(0), pattern.count(1).get(0).get<uint32_t>(9));
	}

	// Copy delta-time related code from cSubChar::moveBust to cPlAshley::moveBust
	// Seems to make Ashley bust physics speed match between 30 & 60FPS
	{
		auto pattern = hook::pattern("57 E8 ? ? ? ? 8B 06 8B 50 0C 00 1D");

		// Hook struct
		struct AshleyBustFrametimeFix
		{
			void operator()(injector::reg_pack& regs)
			{
				if (re4t::cfg->bFixAshleyBustPhysics)
				{
					// Update ebx to make use of delta-time from pG+0x70
					// ebx is 18 or 20, so at 120FPS (dt 0.25) 18 would truncate to 4 instead of 4.5: keep the fraction between ticks
					static float carry = 0.0f;
					float ebx = float(regs.ebx) * GlobalPtr()->deltaTime_70 + carry;
					float whole = std::floor(ebx);
					carry = ebx - whole;
					regs.ebx = uint32_t(whole);
				}

				// Code that we overwrote
				regs.eax = *(uint32_t*)regs.esi;
				regs.edx = *(uint32_t*)(regs.eax + 0xC);
			}
		}; injector::MakeInline<AshleyBustFrametimeFix>(pattern.count(1).get(0).get<uint32_t>(6), pattern.count(1).get(0).get<uint32_t>(11));
	}

	// Workaround for lag spike when many models are first shown on screen
	// forces game to treat all models as on-screen for a single tick after loading
	// allowing game to process/cache whatever data was causing lag spike
	auto pattern = hook::pattern("8B 4F 08 50 8D 55 ? 52 89 4D ? E8 ? ? ? ?"); // AddOtModelPosRadius
	auto caller = pattern.count(2).get(1).get<uint8_t>(0xB);
	ReadCall(caller, collision_sphere_hexahedron);
	InjectHook(caller, collision_sphere_hexahedron_Hook, HookType::Call);

	pattern = hook::pattern("39 91 80 84 00 00 0F 85 ? ? ? ? E8 ? ? ? ?"); // gameStageInit
	caller = (uint8_t*)injector::GetBranchDestination(pattern.count(1).get(0).get<uint8_t>(0xC)).as_int();
	ReadCall(caller, NowLoadingOff);
	InjectHook(caller, NowLoadingOff_Hook, HookType::Jump);

	pattern = hook::pattern("D8 D1 DF E0 DD D9 F6 C4 41 75 ? D9 C0 D9 EE DA E9 DF E0 F6 C4 44 7A");

	struct ModelRenderDistHack
	{
		void operator()(injector::reg_pack& regs)
		{
			// original code we patched over...
			__asm
			{
				fcom st(1)
				fnstsw ax
				fstp st(1)
				mov ecx, [regs]
				mov[ecx]regs.eax, eax
			}
			// distance check skip
			if (ModelForceRenderAll_EndTick > GlobalPtr()->frameCounter_530C)
				regs.eax = 0x3125; // passes "test ah, 41h"
		}
	}; injector::MakeInline<ModelRenderDistHack>(pattern.count(2).get(1).get<uint8_t>(0), pattern.count(2).get(1).get<uint8_t>(6));

	// Menu/input hold-to-repeat timing for 120FPS
	{
		// Picks the code path used for repeating directional input: treat 120FPS like 60FPS
		auto pattern = hook::pattern("E8 ? ? ? ? 83 F8 3C 0F 85 ? ? ? ? 8B 95");
		InjectHook(pattern.count(1).get(0).get<uint8_t>(0), InputFrameRate_Hook, HookType::Call);

		// Initial repeat delay (in frames): 10 at 30FPS, 20 at 60FPS -> double it at 120FPS
		pattern = hook::pattern("80 E2 F6 80 C2 14 88 90 ? ? ? ?");
		uint8_t* store1 = pattern.count(1).get(0).get<uint8_t>(6);
		static uint32_t repeatTable1 = *(uint32_t*)(store1 + 2);
		struct RepeatDelay1
		{
			void operator()(injector::reg_pack& regs)
			{
				uint8_t val = regs.edx & 0xFF;
				if (GetGameVariableFrameRate() >= 120)
					val *= 2;
				*(uint8_t*)(repeatTable1 + regs.eax) = val;
			}
		}; injector::MakeInline<RepeatDelay1>(store1, store1 + 6);

		// Secondary repeat delay: 15 at 30FPS, 30 at 60FPS -> double it at 120FPS
		pattern = hook::pattern("24 F1 04 1E 88 81 ? ? ? ?");
		uint8_t* store2 = pattern.count(1).get(0).get<uint8_t>(4);
		static uint32_t repeatTable2 = *(uint32_t*)(store2 + 2);
		struct RepeatDelay2
		{
			void operator()(injector::reg_pack& regs)
			{
				uint8_t val = regs.eax & 0xFF;
				if (GetGameVariableFrameRate() >= 120)
					val *= 2;
				*(uint8_t*)(repeatTable2 + regs.ecx) = val;
			}
		}; injector::MakeInline<RepeatDelay2>(store2, store2 + 6);

		spd::log()->info("{} -> 120FPS menu input repeat timing applied", __FUNCTION__);
	}

	// Options screen: finds the current frame rate in a two entry table (60, 30) by flipping an index until it matches.
	// 120 is not in the table, so it would loop forever and freeze the game. Report 120 as 60 there.
	{
		auto pattern = hook::pattern("E8 ? ? ? ? 39 05 ? ? ? ? 74 ? 4E 83 E6 01 E8 ? ? ? ? 39 04 B5");
		if (pattern.size() == 1)
		{
			InjectHook(pattern.get(0).get<uint8_t>(0), InputFrameRate_Hook, HookType::Call);
			InjectHook(pattern.get(0).get<uint8_t>(17), InputFrameRate_Hook, HookType::Call);
			spd::log()->info("{} -> 120FPS options screen frame rate table lookup fix applied", __FUNCTION__);
		}
		else
			spd::log()->info("{} -> 120FPS options screen frame rate table lookup fix NOT applied (pattern not found)", __FUNCTION__);
	}

	CorpseSinkFix();
	EmSlopeMoveFix();
	TurnStepFix();
	AngleApproachFix();
	HitSoundOnce_Install();
	MerchantHitThrottle_Install();
	EventSoundRepeatFix((uintptr_t)HitSoundOnce<0>::orig);
	SoundRepeatGuards_Install();
	AnimEventRepeatFix(); // replaces the old SeConsume_Install() sound filter
	StunKickEventFix<0x02>("F6 86 8B 02 00 00 02 74 0A 81 8E B0 04 00 00 00 00 00 40");
	StunKickEventFix<0x04>("F6 86 8B 02 00 00 04 74 0A 81 8E B0 04 00 00 00 00 00 40");
	GanadoClimbCollisionFix();
	DoorSpeedFix();
	DoorFallFix();
	HarpoonFix();
	LightFlickerFix();
	LaserDotFix();
	ThrownSpinFix();
	RackFix();
	PuzzleDoorFix();
	WellLidFix();
	HideLidFix();
	AshleyHideMoveFix();
	PlayerGapJumpFix();
	ClothPhysicsFix();

	MotionBlendFix();

	if (re4t::cfg->bVerboseLog)
	{
		SePlay_InstallTrace();
		SeConsume_Install();
		SeQueueTrace_Install();
		// SeAlloc_Install(); // logs the call chain of every sound request (suppression stays off unless FixSoundRepeat)
	}

	//  Calling it here since it is related to frame rate..
	re4t::init::MotionFixes();

	spd::log()->info("{} -> FPS fixes applied", __FUNCTION__);
}
