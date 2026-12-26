#include "order.h"

#include <mod/core/log.h>
#include <mod/core/versus.h>

extern "C"
{
#include <melee/mn/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/gmvsmode.h>
#include <melee/gm/types.h>
}

namespace order
{
	bool enabled() { return gmMainLib_GetGamePrefs()->order; }

	void enable(bool enabled)
	{
		log::info("stage first set %s", enabled ? "on" : "off");

		gmMainLib_GetGamePrefs()->order = enabled;
	}

	// other stage selection modes need characters first
	bool active(u8 mode) { return enabled() && mode != GM_TOURNAMENT && versus::applies(mode) && gmMainLib_GetGameRules()->stage_sel == StageSelectMode_On; }

	// every vs mode shares the melee state numbers
	u8 route(u8 mode, u8 from, u8 next)
	{
		u8 routed = next;

		if (!active(mode))
			return next;

		if (from == gmVsMode_State_Sss)
		{
			switch (next)
			{
				case gmVsMode_State_Vs:
					routed = gmVsMode_State_Css;
					break;

				case gmVsMode_State_Css:
					log::debug("stage first leaves stage select to menu");

					gm_ChangeGameModeAfterCurrentScene(GM_MENU);
					break;
			}
		}
		else if (from == gmVsMode_State_Css && next == gmVsMode_State_Sss)
			routed = gmVsMode_State_Vs;
		else if (next == gmVsMode_State_Css)
			routed = gmVsMode_State_Sss;

		if (routed != next)
			log::debug("stage first routes state %d to %d", next, routed);

		return routed;
	}
}
