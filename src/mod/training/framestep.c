#include "framestep.h"

#include "debugcfg.h"
#include <melee/gm/gmscene.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/controller.h>

#define kTrainingBit 2
#define kFreezeBit 0
#define kRepeatDelay 24
#define kRepeatRate 2

static bool g_frozen;
static bool g_running;
static s32 g_held;

// the evaluated input stops while frozen but the scene loop still polls the pads
static HSD_Pad readButtons(bool triggered)
{
	HSD_Pad buttons = 0;
	s32 i;

	for (i = 0; i < PAD_MAX_CONTROLLERS; i++)
	{
		HSD_PadStatus* pad = &HSD_PadMasterStatus[(u8)i];

		if (pad->err == 0)
			buttons |= triggered ? pad->trigger : pad->button;
	}

	return buttons;
}

// the training menu leaves Z free
static bool wanted(void) { return modDebugCfgValue(ModSettingFrameStep) != ModFrameStepOff && modDebugCfgTraining() && gm_GetDbPauseFlag(kTrainingBit); }

static void thaw(void)
{
	gm_ClearDbPauseFlag(kFreezeBit);
	g_frozen = false;
	modLogDebug("frame step resumed");
}

static bool stepPressed(HSD_Pad pressed)
{
	if ((pressed & HSD_PAD_Z) != 0)
	{
		g_held = 0;
		return true;
	}

	if ((readButtons(false) & HSD_PAD_Z) == 0)
	{
		g_held = 0;
		return false;
	}

	g_held++;
	return g_held > kRepeatDelay && g_held % kRepeatRate == 0;
}

// runs before the frame so clearing the freeze lets exactly one frame through
void modFrameStepPoll(void)
{
	HSD_Pad pressed;

	if (g_running)
	{
		gm_SetDbPauseFlag(kFreezeBit);
		g_running = false;
	}

	if (!wanted())
	{
		if (g_frozen)
			thaw();

		return;
	}

	pressed = readButtons(true);

	if (!g_frozen)
	{
		if ((pressed & HSD_PAD_Z) != 0)
		{
			gm_SetDbPauseFlag(kFreezeBit);
			g_frozen = true;
			g_held = 0;
			modLogDebug("frame step frozen");
		}

		return;
	}

	if ((pressed & HSD_PAD_START) != 0)
	{
		thaw();
		return;
	}

	if (stepPressed(pressed))
	{
		gm_ClearDbPauseFlag(kFreezeBit);
		g_running = true;
	}
}
