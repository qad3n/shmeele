#include "vsrules.h"

#include <melee/gm/forward.h>

/* additional rules are vs rules so 1p modes training and events stay vanilla
 */
static const u8 modVsRules_Modes[] = {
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

bool modVsRules_Applies(u8 mode)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modVsRules_Modes); i++) {
        if (modVsRules_Modes[i] == mode) {
            return true;
        }
    }
    return false;
}

/* tournament carries its stage through its own bracket data */
bool modVsRules_AppliesMatch(u8 mode)
{
    return (modVsRules_Applies(mode) && mode != GM_TOURNAMENT) ||
           mode == GM_TRAINING;
}
