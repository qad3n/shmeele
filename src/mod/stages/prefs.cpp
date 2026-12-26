#include "prefs.h"

#include <mod/core/log.h>

extern "C"
{
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
}

namespace prefs
{
	namespace
	{
		const s32 kBits = 8;

		// set bits turn a stage off
		bool enabled(const u8* off, s32 index) { return (off[index / kBits] & (1 << (index % kBits))) == 0; }

		// the lists store every row on close
		void set(const char* name, u8* off, s32 index, bool on)
		{
			if (enabled(off, index) == (on != 0))
				return;

			log::info("%s set %s on mod stage %d", name, on ? "on" : "off", index);

			if (on)
				off[index / kBits] &= ~(1 << (index % kBits));
			else
				off[index / kBits] |= 1 << (index % kBits);
		}

		GmSaveData* data() { return &gmMainLib_GetCardData()->save_data; }
	}

	bool random(s32 index) { return enabled(data()->random_off, index); }

	void setRandom(s32 index, bool on) { set("random stage", data()->random_off, index, on); }

	bool hazards(s32 index) { return enabled(data()->hazards_off, index); }

	void setHazards(s32 index, bool on) { set("stage hazards", data()->hazards_off, index, on); }
}
