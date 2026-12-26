#include "versus.h"

extern "C"
{
#include <melee/gm/forward.h>
}

namespace versus
{
	namespace
	{
		const u8 kModes[] =
		{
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
	}

	bool applies(u8 mode)
	{
		for (s32 i = 0; i < ARRAY_SIZE(kModes); i++)
		{
			if (kModes[i] == mode)
				return true;
		}

		return false;
	}

	// tournament brackets carry their own stage
	bool match(u8 mode) { return (applies(mode) && mode != GM_TOURNAMENT) || mode == GM_TRAINING; }
}
