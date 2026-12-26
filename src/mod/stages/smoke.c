#include "smoke.h"

#ifdef MOD_STAGE_SMOKE

#include <melee/gm/forward.h>

#include "stagelist.h"
#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmvs.h>
#include <melee/mn/types.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/debug.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjproc.h>

#define kMagic 0x534D4F4B
#define kIdle (-1)
// the vs state of gm_Mode_DebugVs_States
#define kVsState 1
// values of MOD_STAGE_SMOKE_FAULT
#define kFaultAssert 1
#define kFaultRead 2
#define kFaultLoop 3
// the same class and link as the match gobj in hud.c
#define kGobjClass 0xE
#define kGobjLink 0xF

static const struct
{
	u32 holdFrames;
	u8 procPrio;
} kLimits = { 300, 17 };

// tools/smoke.py finds the magic in the dol and patches the first stage
static volatile s32 g_first[2] = { kMagic, 0 };
static s32 g_next = kIdle;
static s32 g_stage = kIdle;
static u32 g_frames;
static bool g_done;

#if MOD_STAGE_SMOKE_FAULT
static void fault(s32 kind)
{
	volatile u32* bad = NULL;
	volatile bool spin = true;

	if (g_stage != 0)
		return;

	modLogDebug("smoke fault %d", kind);

	switch (kind)
	{
		case kFaultAssert:
			__assert(__FILE__, __LINE__, "smoke fault");
			break;

		case kFaultRead:
			// a word past null like the read stage 19 dies on
			g_frames = bad[1];
			break;

		case kFaultLoop:
			while (spin)
			{}
			break;
	}
}
#endif

static void think(HSD_GObj* gobj)
{
	if (g_frames == 0)
	{
#if MOD_STAGE_SMOKE_FAULT == kFaultLoop
		fault(kFaultLoop);
#endif
	}

	if (++g_frames != kLimits.holdFrames)
		return;

	modLogInfo("smoke stage %d ready", g_stage);
	gm_SetNextGameModeStateId(kVsState);
	gm_8016B328();
}

// boot and the crash catcher both land on the title screen
u8 modSmokeMode(u8 mode)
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

void modSmokeSetup(StartMeleeData* start)
{
	modStageListLoad();

	if (g_next == kIdle)
		g_next = g_first[1];

	g_stage = kIdle;

	if (g_next >= modStageListCount())
	{
		g_done = true;
		modLogInfo("smoke done");
		return;
	}

	g_stage = g_next;
	g_next++;
	start->rules.stkind = modStageListKind(g_stage);
	modLogInfo("smoke stage %d start", g_stage);
}

// runs at match hud create so a crash while the match runs shows too
void modSmokeWatch(void)
{
	HSD_GObj* gobj;

	if (g_stage == kIdle || gm_GetCurrentGameMode() != GM_DEBUG_VS)
		return;

#if MOD_STAGE_SMOKE_FAULT == kFaultAssert || MOD_STAGE_SMOKE_FAULT == kFaultRead
	fault(MOD_STAGE_SMOKE_FAULT);
#endif
	g_frames = 0;
	gobj = GObj_Create(kGobjClass, kGobjLink, 0);
	HSD_GObj_SetupProc(gobj, think, kLimits.procPrio);
}

#endif
