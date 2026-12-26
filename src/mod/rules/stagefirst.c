#include "stagefirst.h"

#include <melee/mn/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/gmvsmode.h>
#include <melee/gm/types.h>
#include <mod/core/log.h>
#include <mod/core/vsrules.h>

bool modStageFirstEnabled(void) { return gmMainLib_GetGamePrefs()->stage_first; }

void modStageFirstSetEnabled(bool enabled)
{
	modLogInfo("stage first set %s", enabled ? "on" : "off");
	gmMainLib_GetGamePrefs()->stage_first = enabled;
}

// other stage selection modes read player slots or results so they need characters first
bool modStageFirstActive(u8 mode) { return modStageFirstEnabled() && mode != GM_TOURNAMENT && modVsRulesApplies(mode) && gmMainLib_GetGameRules()->stage_sel == StageSelectMode_On; }

// every vs mode numbers its states like the vs melee table
u8 modStageFirstRoute(u8 mode, u8 from, u8 next)
{
	u8 routed = next;

	if (!modStageFirstActive(mode))
		return next;

	if (from == gmVsMode_State_Sss)
	{
		switch (next)
		{
			case gmVsMode_State_Vs:
				routed = gmVsMode_State_Css;
				break;

			case gmVsMode_State_Css:
				modLogDebug("stage first leaves stage select to menu");
				gm_ChangeGameModeAfterCurrentScene(GM_MENU);
				break;
		}
	}
	else if (from == gmVsMode_State_Css && next == gmVsMode_State_Sss)
		routed = gmVsMode_State_Vs;
	else if (next == gmVsMode_State_Css)
		routed = gmVsMode_State_Sss;

	if (routed != next)
		modLogDebug("stage first routes state %d to %d", next, routed);

	return routed;
}
