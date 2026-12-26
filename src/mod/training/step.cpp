#include "step.h"

#include "config.h"
#include <mod/core/log.h>

extern "C"
{
#include <melee/gm/gmscene.h>
#include <sysdolphin/baselib/controller.h>
}

namespace step
{
	namespace
	{
		const s32 kTraining = 2;
		const s32 kFreeze = 0;
		const s32 kDelay = 24;
		const s32 kRate = 2;

		bool g_frozen;
		bool g_running;
		s32 g_held;

		// evaluated input stops while frozen
		HSD_Pad read(bool triggered)
		{
			HSD_Pad buttons = 0;

			for (s32 i = 0; i < PAD_MAX_CONTROLLERS; i++)
			{
				HSD_PadStatus* pad = &HSD_PadMasterStatus[static_cast<u8>(i)];

				if (pad->err == 0)
					buttons |= triggered ? pad->trigger : pad->button;
			}

			return buttons;
		}

		// the training menu leaves Z free
		bool wanted() { return config::value(config::Step) != config::StepOff && config::training() && gm_GetDbPauseFlag(kTraining); }

		void thaw()
		{
			gm_ClearDbPauseFlag(kFreeze);

			g_frozen = false;

			log::debug("frame step resumed");
		}

		bool stepped(HSD_Pad pressed)
		{
			if ((pressed & HSD_PAD_Z) != 0)
			{
				g_held = 0;
				return true;
			}

			if ((read(false) & HSD_PAD_Z) == 0)
			{
				g_held = 0;
				return false;
			}

			g_held++;
			return g_held > kDelay && g_held % kRate == 0;
		}
	}

	// runs before the frame
	void poll()
	{
		if (g_running)
		{
			gm_SetDbPauseFlag(kFreeze);

			g_running = false;
		}

		if (!wanted())
		{
			if (g_frozen)
				thaw();

			return;
		}

		HSD_Pad pressed = read(true);

		if (!g_frozen)
		{
			if ((pressed & HSD_PAD_Z) != 0)
			{
				gm_SetDbPauseFlag(kFreeze);

				g_frozen = true;
				g_held = 0;

				log::debug("frame step frozen");
			}

			return;
		}

		if ((pressed & HSD_PAD_START) != 0)
		{
			thaw();
			return;
		}

		if (stepped(pressed))
		{
			gm_ClearDbPauseFlag(kFreeze);

			g_running = true;
		}
	}
}
