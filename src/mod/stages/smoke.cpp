#include "smoke.h"

#include "stages.h"
#include <mod/core/log.h>

extern "C"
{
#include <melee/gm/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmvs.h>
#include <melee/mn/types.h>
#include <sysdolphin/baselib/debug.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjproc.h>
}

#ifdef MOD_STAGE_SMOKE

namespace smoke
{
	namespace
	{
		const s32 kMagic = 0x534D4F4B;
		const s32 kIdle = -1;
		// vs state of gm_Mode_DebugVs_States
		const s32 kVersus = 1;
	}

// values of MOD_STAGE_SMOKE_FAULT
#define kFaultAssert 1
#define kFaultRead 2
#define kFaultLoop 3
	// same class and link as the match gobj
	const s32 kClass = 0xE;

	namespace
	{
		const s32 kLink = 0xF;

		const struct
		{
			u32 hold;
			u8 prio;
		} kLimits = { 300, 17 };

		// patched in the dol by tools/smoke.py
		volatile s32 g_first[2] = { kMagic, 0 };
		s32 g_next = kIdle;
		s32 g_stage = kIdle;
		u32 g_frames;
		bool g_done;

#if MOD_STAGE_SMOKE_FAULT
		void fault(s32 kind)
		{
			volatile u32* bad = NULL;
			volatile bool spin = true;

			if (g_stage != 0)
				return;

			log::debug("smoke fault %d", kind);

			switch (kind)
			{
				case kFaultAssert:
					__assert(__FILE__, __LINE__, "smoke fault");
					break;

				case kFaultRead:
					// a word past null
					g_frames = bad[1];
					break;

				case kFaultLoop:
					while (spin)
					{}
					break;
			}
		}
#endif

		void think(HSD_GObj* gobj)
		{
			if (g_frames == 0)
			{
#if MOD_STAGE_SMOKE_FAULT == kFaultLoop
				fault(kFaultLoop);
#endif
			}

			if (++g_frames != kLimits.hold)
				return;

			log::info("smoke stage %d ready", g_stage);

			gm_SetNextGameModeStateId(kVersus);

			gm_8016B328();
		}
	}

	// boot and recovery land on the title
	u8 mode(u8 mode)
	{
		if (g_done)
			return mode;

		switch (mode)
		{
			case GM_TITLE:
			case GM_OPENING_MV:
				return GM_DEBUG_VS;

			default:
				return mode;
		}
	}

	void setup(StartMeleeData* start)
	{
		stages::load();

		if (g_next == kIdle)
			g_next = g_first[1];

		g_stage = kIdle;

		if (g_next >= stages::count())
		{
			g_done = true;

			log::info("smoke done");
			return;
		}

		g_stage = g_next;
		g_next++;
		start->rules.stkind = stages::kind(g_stage);

		log::info("smoke stage %d start", g_stage);
	}

	// runs at match hud create
	void watch()
	{
		if (g_stage == kIdle || gm_GetCurrentGameMode() != GM_DEBUG_VS)
			return;

#if MOD_STAGE_SMOKE_FAULT == kFaultAssert || MOD_STAGE_SMOKE_FAULT == kFaultRead
		fault(MOD_STAGE_SMOKE_FAULT);
#endif
		g_frames = 0;

		HSD_GObj* gobj = GObj_Create(kClass, kLink, 0);
		HSD_GObj_SetupProc(gobj, think, kLimits.prio);
	}
}

#endif
