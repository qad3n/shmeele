#include "hazards.h"

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <mod/core/vsrules.h>
#include <mod/stages/stageload.h>
#include <mod/stages/stageprefs.h>

#define STAGE_BIT(kind) (1U << (kind))

/* set bits turn hazards off so fresh saves keep vanilla hazards */
#define HAZARDS_GLOBAL_BIT (1U << 31)

static const u32 modHazards_SupportedStages =
    STAGE_BIT(St_Kind_Izumi) | STAGE_BIT(St_Kind_PStadium) |
    STAGE_BIT(St_Kind_Castle) | STAGE_BIT(St_Kind_Kongo) |
    STAGE_BIT(St_Kind_Zebes) | STAGE_BIT(St_Kind_Corneria) |
    STAGE_BIT(St_Kind_Story) | STAGE_BIT(St_Kind_Onett) |
    STAGE_BIT(St_Kind_Garden) | STAGE_BIT(St_Kind_Kraid) |
    STAGE_BIT(St_Kind_Greens) | STAGE_BIT(St_Kind_Fourside) |
    STAGE_BIT(St_Kind_Inishie2) | STAGE_BIT(St_Kind_Venom) |
    STAGE_BIT(St_Kind_Flatzone) | STAGE_BIT(St_Kind_OldPupupu);

static u32* modHazards_OffBits(void)
{
    return &gmMainLib_GetGamePrefs()->stage_hazards_off;
}

static void modHazards_SetBit(u32 bit, bool set)
{
    if (set) {
        *modHazards_OffBits() |= bit;
    } else {
        *modHazards_OffBits() &= ~bit;
    }
}

bool modHazards_IsEnabled(void)
{
    return !(*modHazards_OffBits() & HAZARDS_GLOBAL_BIT);
}

void modHazards_SetEnabled(bool enabled)
{
    modHazards_SetBit(HAZARDS_GLOBAL_BIT, !enabled);
}

bool modHazards_IsStageSupported(StKind kind)
{
    return (modHazards_SupportedStages & STAGE_BIT(kind)) != 0;
}

bool modHazards_IsStageEnabled(StKind kind)
{
    return !(*modHazards_OffBits() & STAGE_BIT(kind));
}

void modHazards_SetStageEnabled(StKind kind, bool enabled)
{
    modHazards_SetBit(STAGE_BIT(kind), !enabled);
}

/* a mod stage runs on another stage's code and may not want its hazards */
bool modHazards_IsActive(StKind kind)
{
    const modStageList_Row* row = modStageLoad_Current();
    bool stage_on;

    if (row == NULL) {
        stage_on = modHazards_IsStageEnabled(kind);
    } else if (row->flags & MOD_STAGE_HAZARDS) {
        stage_on = modStagePrefs_HasHazards(modStageLoad_Index());
    } else {
        return false;
    }
    return !modVsRules_Applies(gm_GetCurrentGameMode()) ||
           (modHazards_IsEnabled() && stage_on);
}
