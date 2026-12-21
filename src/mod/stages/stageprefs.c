#include "stageprefs.h"

#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>

#define BYTE_BITS 8

/* set bits turn a stage off so fresh saves keep every stage on */
static bool modStagePrefs_IsOn(const u8* off, s32 index)
{
    return !(off[index / BYTE_BITS] & (1 << (index % BYTE_BITS)));
}

static void modStagePrefs_SetOn(u8* off, s32 index, bool on)
{
    if (on) {
        off[index / BYTE_BITS] &= ~(1 << (index % BYTE_BITS));
    } else {
        off[index / BYTE_BITS] |= 1 << (index % BYTE_BITS);
    }
}

static GmSaveData* modStagePrefs_Save(void)
{
    return &gmMainLib_GetCardData()->save_data;
}

bool modStagePrefs_InRandom(s32 index)
{
    return modStagePrefs_IsOn(modStagePrefs_Save()->mod_stage_random_off,
                              index);
}

void modStagePrefs_SetInRandom(s32 index, bool on)
{
    modStagePrefs_SetOn(modStagePrefs_Save()->mod_stage_random_off, index, on);
}

bool modStagePrefs_HasHazards(s32 index)
{
    return modStagePrefs_IsOn(modStagePrefs_Save()->mod_stage_hazards_off,
                              index);
}

void modStagePrefs_SetHazards(s32 index, bool on)
{
    modStagePrefs_SetOn(modStagePrefs_Save()->mod_stage_hazards_off, index,
                        on);
}
