#include "vsrules.h"

#include <melee/gm/forward.h>

static const u8 kModes[] = {
	GM_VS,
	GM_SUPER_SUDDEN_DEATH_VS,
	GM_INVISIBLE_VS,
	GM_SLOMO_VS,
	GM_LIGHTNING_VS,
	GM_TOURNAMENT,
	GM_TINY_VS,
	GM_GIANT_VS,
	GM_STAMINA_VS,
	GM_CAMERA_VS,
	GM_SINGLE_BUTTON_VS,
};

bool modVsRulesApplies(u8 mode)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kModes); i++)
	{
		if (kModes[i] == mode)
			return true;
	}

	return false;
}

// tournament carries its stage through its own bracket data
bool modVsRulesAppliesMatch(u8 mode) { return (modVsRulesApplies(mode) && mode != GM_TOURNAMENT) || mode == GM_TRAINING; }
