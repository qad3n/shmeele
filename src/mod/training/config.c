#include "config.h"

#include <melee/gm/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <mod/core/log.h>
#include <mod/core/versus.h>

typedef enum Byte
{
	ByteInputs,
	ByteHitbox,
	ByteDebug,
} Byte;

typedef struct Setting
{
	Byte byte;
	u8 shift;
	u8 mask;
	u8 count;
} Setting;

static const Setting kSettings[ModSettingCount] = {
	{ ByteInputs, 0, 0xFF, 2 },
	{ ByteHitbox, 0, 0x3, 3 },
	{ ByteDebug, 0, 0x3, 3 },
	{ ByteDebug, 3, 0x3, 3 },
	{ ByteDebug, 2, 0x1, 2 },
	{ ByteDebug, 5, 0x1, 2 },
	{ ByteDebug, 6, 0x3, 3 },
	{ ByteHitbox, 2, 0x1, 2 },
	{ ByteHitbox, 3, 0x1, 2 },
};

static u8* find(Byte byte)
{
	struct GamePrefs* prefs = gmMainLib_GetGamePrefs();

	switch (byte)
	{
		case ByteInputs:
			return &prefs->input_display;

		case ByteHitbox:
			return &prefs->hitbox_display;

		default:
			return &prefs->debug_display;
	}
}

// a save written by another build may hold values this one does not know
u8 modConfigValue(ModSetting setting)
{
	const Setting* desc = &kSettings[setting];
	u8 value = (*find(desc->byte) >> desc->shift) & desc->mask;

	return value < desc->count ? value : 0;
}

void modConfigSet(ModSetting setting, u8 value)
{
	const Setting* desc = &kSettings[setting];
	u8* byte = find(desc->byte);

	*byte &= ~(desc->mask << desc->shift);
	*byte |= (value & desc->mask) << desc->shift;
}

u8 modConfigCount(ModSetting setting) { return kSettings[setting].count; }

void modConfigReport(void)
{
	s32 i;

	for (i = 0; i < ModSettingCount; i++)
	{
		if (modConfigValue(i) != 0)
		{
			modLogDebug("training display input %d, hitbox %d, frames %d, ledge %d, step %d, combo %d, launch %d, tech %d, landing %d", modConfigValue(ModSettingInputs), modConfigValue(ModSettingHitbox), modConfigValue(ModSettingFrames), modConfigValue(ModSettingLedge), modConfigValue(ModSettingStep), modConfigValue(ModSettingCombo), modConfigValue(ModSettingLaunch), modConfigValue(ModSettingTech), modConfigValue(ModSettingLanding));
			return;
		}
	}
}

bool modConfigTraining(void) { return gm_GetCurrentGameMode() == GM_TRAINING; }

bool modConfigApplies(void) { return modVersusMatch(gm_GetCurrentGameMode()); }
