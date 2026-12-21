#include "stagefirst.h"

#include <melee/mn/forward.h>

#include <dolphin/os.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/gmvsmode.h>
#include <melee/gm/types.h>
#include <mod/core/vsrules.h>

bool modStageFirst_IsEnabled(void)
{
    return gmMainLib_GetGamePrefs()->stage_first;
}

void modStageFirst_SetEnabled(bool enabled)
{
    gmMainLib_GetGamePrefs()->stage_first = enabled;
}

/* other stage selection modes pick from player slots or results so they need
 * characters first */
bool modStageFirst_IsActive(u8 mode)
{
    return modStageFirst_IsEnabled() && mode != GM_TOURNAMENT &&
           modVsRules_Applies(mode) &&
           gmMainLib_GetGameRules()->stage_sel == StageSelectMode_On;
}

/* every vs mode numbers its states like the vs melee table */
u8 modStageFirst_RouteState(u8 mode, u8 prev_id, u8 next_id)
{
    u8 routed = next_id;

    if (!modStageFirst_IsActive(mode)) {
        return next_id;
    }
    if (prev_id == gmVsMode_State_Sss) {
        switch (next_id) {
        case gmVsMode_State_Vs:
            routed = gmVsMode_State_Css;
            break;
        case gmVsMode_State_Css:
            OSReport("mod: stage first leaves stage select to menu\n");
            gm_ChangeGameModeAfterCurrentScene(GM_MENU);
            break;
        }
    } else if (prev_id == gmVsMode_State_Css && next_id == gmVsMode_State_Sss)
    {
        routed = gmVsMode_State_Vs;
    } else if (next_id == gmVsMode_State_Css) {
        routed = gmVsMode_State_Sss;
    }
    if (routed != next_id) {
        OSReport("mod: stage first routes state %d to %d\n", next_id, routed);
    }
    return routed;
}
