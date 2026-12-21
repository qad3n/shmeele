#include "debugcfg.h"

#include <melee/gm/forward.h>

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <mod/core/vsrules.h>

typedef enum PrefsByte {
    PrefsByte_InputDisplay,
    PrefsByte_HitboxDisplay,
    PrefsByte_DebugDisplay,
} PrefsByte;

typedef struct SettingDesc {
    PrefsByte byte;
    u8 shift;
    u8 mask;
    u8 value_count;
} SettingDesc;

static const SettingDesc modDebugCfg_Settings[ModSetting_Count] = {
    { PrefsByte_InputDisplay, 0, 0xFF, 2 },
    { PrefsByte_HitboxDisplay, 0, 0xFF, 3 },
    { PrefsByte_DebugDisplay, 0, 0x3, 3 },
    { PrefsByte_DebugDisplay, 3, 0x3, 3 },
    { PrefsByte_DebugDisplay, 2, 0x1, 2 },
    { PrefsByte_DebugDisplay, 5, 0x1, 2 },
};

static u8* modDebugCfg_Byte(PrefsByte byte)
{
    struct GamePrefs* prefs = gmMainLib_GetGamePrefs();

    switch (byte) {
    case PrefsByte_InputDisplay:
        return &prefs->input_display;
    case PrefsByte_HitboxDisplay:
        return &prefs->hitbox_display;
    default:
        return &prefs->debug_display;
    }
}

/* a save written by another build may hold values this one does not know */
u8 modDebugCfg_Get(ModSetting setting)
{
    const SettingDesc* desc = &modDebugCfg_Settings[setting];
    u8 value = (*modDebugCfg_Byte(desc->byte) >> desc->shift) & desc->mask;

    return value < desc->value_count ? value : 0;
}

void modDebugCfg_Set(ModSetting setting, u8 value)
{
    const SettingDesc* desc = &modDebugCfg_Settings[setting];
    u8* byte = modDebugCfg_Byte(desc->byte);

    *byte &= ~(desc->mask << desc->shift);
    *byte |= (value & desc->mask) << desc->shift;
}

u8 modDebugCfg_ValueCount(ModSetting setting)
{
    return modDebugCfg_Settings[setting].value_count;
}

bool modDebugCfg_IsTraining(void)
{
    return gm_GetCurrentGameMode() == GM_TRAINING;
}

/* tournament stays vanilla with the 1p modes, training is a study mode */
bool modDebugCfg_Applies(void)
{
    return modVsRules_AppliesMatch(gm_GetCurrentGameMode());
}
