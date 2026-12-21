#include "hazardlist.h"

#include "hazards.h"
#include <melee/gm/gm_1601.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/types.h>
#include <mod/core/label.h>
#include <mod/stages/stagelist.h>
#include <mod/stages/stageswitch.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

/* the name the vanilla list shows for a stage it will not offer */
#define LOCKED_NAME 0x25
#define TITLE_JOINT 83

/* the per stage list is random stage select showing hazards bits instead */
static bool modHazardList_open;

bool modHazardList_IsOpen(void)
{
    return modHazardList_open;
}

void modHazardList_SetOpen(bool open)
{
    modHazardList_open = open;
}

bool modHazardList_IsSelectable(u16 kind)
{
    if (kind >= MOD_STAGE_KIND_FIRST) {
        return modStageSwitch_IsSelectable(kind, modHazardList_open);
    }
    return gm_80164430(kind) &&
           (!modHazardList_open || modHazards_IsStageSupported(kind));
}

bool modHazardList_IsStageOn(u8 idx)
{
    if (modStageSwitch_IsModPage()) {
        return modStageSwitch_IsOn(idx, modHazardList_open);
    }
    if (modHazardList_open) {
        return modHazards_IsStageEnabled(gm_801641CC(idx));
    }
    return gm_IsStageUnlocked(idx);
}

void modHazardList_SetStageOn(u8 idx, u8 enabled)
{
    if (modStageSwitch_IsModPage()) {
        modStageSwitch_SetOn(idx, modHazardList_open, enabled);
    } else if (modHazardList_open) {
        modHazards_SetStageEnabled(gm_801641CC(idx), enabled);
    } else {
        gm_801641E4(idx, enabled);
    }
}

void modHazardList_DimText(HSD_Text* text)
{
    static const GXColor dimmed_color = { 0x60, 0x60, 0x60, 0xFF };

    text->text_color = dimmed_color;
}

/* unlocked stages without hazards stay listed by name but dimmed */
void modHazardList_SetLockedName(HSD_Text* text, u8 idx, u8 name)
{
    if (modHazardList_open && gm_80164430(gm_801641CC(idx))) {
        modHazardList_DimText(text);
        HSD_SisLib_803A6368(text, name);
        return;
    }
    HSD_SisLib_803A6368(text, LOCKED_NAME);
}

void modHazardList_ResetTitle(MainMenuPanelData* data)
{
    data->hazards_title = NULL;
    data->hazards_title_hidden = false;
}

/* random stage select has its title baked into the panel art */
void modHazardList_UpdateTitle(HSD_JObj* panel, MainMenuPanelData* data)
{
    static GXColor title_color = { 0xB4, 0xB4, 0xB4, 0xFF };
    const f32 font_width = 0.035f;
    const f32 font_height = 0.05f;
    HSD_JObj* title;

    if (mn_804A04F0.cur_menu != MENU_KIND_RULES_STAGE || !modHazardList_open) {
        modLabel_Free(&data->hazards_title);
        /* the panel persists so restore the baked title after the exit anim */
        if (data->hazards_title_hidden &&
            (data->state == MENU_STATE_EXIT_FROM ||
             mn_804A04F0.cur_menu == MENU_KIND_RULES_STAGE))
        {
            lb_80011E24(panel, &title, TITLE_JOINT, -1);
            HSD_JObjClearFlagsAll(title, JOBJ_HIDDEN);
            data->hazards_title_hidden = false;
        }
        return;
    }
    lb_80011E24(panel, &title, TITLE_JOINT, -1);
    HSD_JObjSetFlagsAll(title, JOBJ_HIDDEN);
    data->hazards_title_hidden = true;
    if (data->hazards_title == NULL) {
        data->hazards_title =
            modLabel_Create("Stage Hazards", font_width, font_height);
        HSD_SisLib_803A74F0(data->hazards_title, 0, &title_color);
    }
    modLabel_Follow(data->hazards_title, title);
}
