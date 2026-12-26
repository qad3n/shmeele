#include "debugcfg.h"

#include <melee/gm/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <mod/core/log.h>
#include <mod/core/vsrules.h>

typedef enum PrefsByte
{
	PrefsByteInputDisplay,
	PrefsByteHitboxDisplay,
	PrefsByteDebugDisplay,
} PrefsByte;

typedef struct Setting
{
	PrefsByte byte;
	u8 shift;
	u8 mask;
	u8 count;
} Setting;

static const Setting kSettings[ModSettingCount] = {
	{ PrefsByteInputDisplay, 0, 0xFF, 2 },
	{ PrefsByteHitboxDisplay, 0, 0x3, 3 },
	{ PrefsByteDebugDisplay, 0, 0x3, 3 },
	{ PrefsByteDebugDisplay, 3, 0x3, 3 },
	{ PrefsByteDebugDisplay, 2, 0x1, 2 },
	{ PrefsByteDebugDisplay, 5, 0x1, 2 },
	{ PrefsByteDebugDisplay, 6, 0x3, 3 },
	{ PrefsByteHitboxDisplay, 2, 0x1, 2 },
};

static u8* findByte(PrefsByte byte)
{
	struct GamePrefs* prefs = gmMainLib_GetGamePrefs();

	switch (byte)
	{
		case PrefsByteInputDisplay:
			return &prefs->input_display;

		case PrefsByteHitboxDisplay:
			return &prefs->hitbox_display;

		default:
			return &prefs->debug_display;
	}
}

// a save written by another build may hold values this one does not know
u8 modDebugCfgValue(ModSetting setting)
{
	const Setting* desc = &kSettings[setting];
	u8 value = (*findByte(desc->byte) >> desc->shift) & desc->mask;

	return value < desc->count ? value : 0;
}

void modDebugCfgSet(ModSetting setting, u8 value)
{
	const Setting* desc = &kSettings[setting];
	u8* byte = findByte(desc->byte);

	*byte &= ~(desc->mask << desc->shift);
	*byte |= (value & desc->mask) << desc->shift;
}

u8 modDebugCfgCount(ModSetting setting) { return kSettings[setting].count; }

void modDebugCfgReport(void)
{
	s32 i;

	for (i = 0; i < ModSettingCount; i++)
	{
		if (modDebugCfgValue(i) != 0)
		{
			modLogDebug("training display input %d, hitbox %d, frames %d, ledge %d, step %d, combo %d, launch %d, tech %d", modDebugCfgValue(ModSettingInputDisplay), modDebugCfgValue(ModSettingHitboxDisplay), modDebugCfgValue(ModSettingFrameData), modDebugCfgValue(ModSettingLedgeInfo), modDebugCfgValue(ModSettingFrameStep), modDebugCfgValue(ModSettingCombo), modDebugCfgValue(ModSettingLaunch), modDebugCfgValue(ModSettingTech));
			return;
		}
	}
}

bool modDebugCfgTraining(void) { return gm_GetCurrentGameMode() == GM_TRAINING; }

bool modDebugCfgApplies(void) { return modVsRulesAppliesMatch(gm_GetCurrentGameMode()); }
