#include "config.h"

#include <mod/core/log.h>
#include <mod/core/versus.h>

extern "C"
{
#include <melee/gm/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
}

namespace config
{
	namespace
	{
		enum Byte
		{
			ByteInputs,
			ByteHitbox,
			ByteDebug,
		};

		struct Field
		{
			Byte byte;
			u8 shift;
			u8 mask;
			u8 count;
		};

		const Field kSettings[Count] =
		{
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

		u8* find(Byte byte)
		{
			struct GamePrefs* prefs = gmMainLib_GetGamePrefs();

			switch (byte)
			{
				case ByteInputs:
					return &prefs->inputs;

				case ByteHitbox:
					return &prefs->hitbox;

				default:
					return &prefs->debug;
			}
		}
	}

	// saves may hold unknown values
	u8 value(Setting setting)
	{
		const Field* desc = &kSettings[setting];
		u8 value = (*find(desc->byte) >> desc->shift) & desc->mask;

		return value < desc->count ? value : 0;
	}

	void set(Setting setting, u8 value)
	{
		const Field* desc = &kSettings[setting];
		u8* byte = find(desc->byte);

		*byte &= ~(desc->mask << desc->shift);
		*byte |= (value & desc->mask) << desc->shift;
	}

	u8 count(Setting setting) { return kSettings[setting].count; }

	void report()
	{
		for (s32 i = 0; i < Count; i++)
		{
			if (value(static_cast<Setting>(i)) != 0)
			{
				log::debug("training display input %d, hitbox %d, frames %d, ledge %d, step %d, combo %d, launch %d, tech %d, landing %d", value(Inputs), value(Hitbox), value(Frames), value(Ledge), value(Step), value(Combo), value(Launch), value(Tech), value(Landing));
				return;
			}
		}
	}

	bool training() { return gm_GetCurrentGameMode() == GM_TRAINING; }

	bool applies() { return versus::match(gm_GetCurrentGameMode()); }
}
