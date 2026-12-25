#include "ruleplus.h"

#include "hazardlist.h"
#include "hazards.h"
#include "rulelabel.h"
#include "stagefirst.h"
#include <melee/lb/lbcardgame.h>
#include <melee/lb/lbvector.h>
#include <melee/mn/mnmain.h>
#include <melee/mn/types.h>
#include <mod/core/label.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

#define SLOT_COUNT ((s32) ARRAY_SIZE(mn_803ED1D0.x0))
/* the vanilla description box top */
#define DESC_Y 8.0f

typedef struct ModRuleRow {
    const char* label;
    ModRuleArt art;
    const char* desc[2][2]; ///< [confirmed][line]
} ModRuleRow;

extern mn_803ED1D0_t mn_803ED1D0;

static const ModRuleRow modRulePlus_Rows[RULEPLUS_MOD_COUNT] = {
    { "Stage Hazards",
      { 152,
        { { SHEET_RANDOM_STAGE, 89, 58, 1 },
          { SHEET_HANDICAP, 1, 14, 9 },
          { SHEET_RANDOM_STAGE, 15, 11, 2 },
          { SHEET_DRAWN_Z, 0, 10, 1 },
          { SHEET_RANDOM_STAGE, 15, 11, 1 },
          { SHEET_FRIENDLY_FIRE, 13, 7, 2 },
          { SHEET_RANDOM_STAGE, 39, 11, 1 },
          { SHEET_SELF_DESTRUCTS, 79, 10, 2 } } },
      { { "Stages will not have hazards.", NULL },
        { "Stages will have hazards.", "Set stages with the A Button." } } },
    { "Stage Select First",
      { 176,
        { { SHEET_STAGE_SELECTION, 0, 53, 1 },
          { SHEET_STAGE_SELECTION, 56, 59, 8 },
          { SHEET_FRIENDLY_FIRE, 91, 26, 8 },
          { SHEET_SELF_DESTRUCTS, 79, 19, 1 } } },
      { { "Pick characters, then the stage.", NULL },
        { "Pick the stage, then characters.",
          "Stage Selection must be On." } } },
};

bool modRulePlus_IsModRow(u8 row)
{
    return row >= RULEPLUS_STAGE_HAZARDS;
}

/* mod rows reuse the pause row on off art and value bounds */
u8 modRulePlus_TemplateRow(u8 row)
{
    return modRulePlus_IsModRow(row) ? RULEPLUS_PAUSE : row;
}

/* the hazards row opens the stage list only while hazards are on */
bool modRulePlus_OpensStageSw(u8 row, u8 value)
{
    return row == RULEPLUS_STAGE_SELECT ||
           (row == RULEPLUS_STAGE_HAZARDS && value);
}

u8 modRulePlus_ReturnRow(void)
{
    return modHazardList_IsOpen() ? RULEPLUS_STAGE_HAZARDS
                                  : RULEPLUS_STAGE_SELECT;
}

void modRulePlus_Load(MenuRulesPlusData* data)
{
    s32 i;

    data->rule_values.x0.stage_hazards = modHazards_IsEnabled();
    data->rule_values.x0.stage_first = modStageFirst_IsEnabled();
    for (i = 0; i < RULEPLUS_MOD_COUNT; i++) {
        data->mod_labels[i] = NULL;
    }
}

void modRulePlus_Save(MenuRulesPlusData* data)
{
    bool changed = false;

    if (modHazards_IsEnabled() != data->rule_values.x0.stage_hazards) {
        modHazards_SetEnabled(data->rule_values.x0.stage_hazards);
        changed = true;
    }
    if (modStageFirst_IsEnabled() != data->rule_values.x0.stage_first) {
        modStageFirst_SetEnabled(data->rule_values.x0.stage_first);
        changed = true;
    }
    if (changed) {
        lbCardGame_SaveChanges();
    }
}

/* vanilla rows return NULL and keep their baked description */
HSD_Text* modRulePlus_CreateDesc(u8 row, u8 confirmed)
{
    const ModRuleRow* mod_row;

    if (!modRulePlus_IsModRow(row)) {
        return NULL;
    }
    mod_row = &modRulePlus_Rows[row - RULEPLUS_STAGE_HAZARDS];
    return modLabel_CreateDesc(DESC_Y, mod_row->desc[confirmed][0],
                               mod_row->desc[confirmed][1]);
}

/* a text joint without art is hidden and gets a text label instead */
void modRulePlus_SetLabelJoint(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj)
{
    s32 slot = row - RULEPLUS_STAGE_HAZARDS;

    data->mod_label_jobjs[slot] = jobj;
    if (!modRuleLabel_Apply(slot, &modRulePlus_Rows[slot].art, jobj)) {
        HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
    }
}

void modRulePlus_UpdateLabels(HSD_GObj* gobj, bool recolor)
{
    static GXColor selected_color = { 0x00, 0x00, 0x00, 0xFF };
    static GXColor idle_color = { 0x80, 0x80, 0x80, 0xFF };
    const f32 font_width = 0.033f;
    const f32 font_height = 0.043f;
    /* text units so the label ends before the value plate like baked labels */
    const f32 box_width = 255.0f;
    MenuRulesPlusData* data = gobj->user_data;
    s32 i;

    if (data->state == MENU_STATE_EXIT_FROM ||
        data->state == MENU_STATE_ENTER_FROM)
    {
        for (i = 0; i < RULEPLUS_MOD_COUNT; i++) {
            modLabel_Free(&data->mod_labels[i]);
        }
        return;
    }
    for (i = 0; i < RULEPLUS_MOD_COUNT; i++) {
        HSD_Text** label = &data->mod_labels[i];
        bool created = *label == NULL;

        /* the row animation puts the template row's art back */
        if (!(HSD_JObjGetFlags(data->mod_label_jobjs[i]) & JOBJ_HIDDEN)) {
            modRuleLabel_Apply(i, &modRulePlus_Rows[i].art,
                               data->mod_label_jobjs[i]);
            continue;
        }

        if (created) {
            *label = modLabel_Create(modRulePlus_Rows[i].label, font_width,
                                     font_height);
            (*label)->box_size_x = box_width;
            (*label)->default_fitting = true;
        }
        modLabel_Follow(*label, data->mod_label_jobjs[i]);
        if (recolor || created) {
            HSD_SisLib_803A74F0(*label, 0,
                                mn_804A04F0.hovered_selection ==
                                        RULEPLUS_STAGE_HAZARDS + i
                                    ? &selected_color
                                    : &idle_color);
        }
    }
}

HSD_JObj* modRulePlus_GetSlot(MenuRulesPlusData* data, s32 visible)
{
    if (visible < SLOT_COUNT) {
        return data->xC[mn_803ED1D0.x0[visible]];
    }
    return data->extra_slot;
}

/* the model has 7 row slots so an 8th row gets a bare joint beside them */
void modRulePlus_CreateSlot(MenuRulesPlusData* data, s32 visible)
{
    HSD_JObj* last;

    data->extra_slot = NULL;
    if (visible <= SLOT_COUNT) {
        return;
    }
    last = modRulePlus_GetSlot(data, SLOT_COUNT - 1);
    data->extra_slot = HSD_JObjAlloc();
    data->extra_slot->flags |= ((HSD_Joint*) last->id)->flags;
    HSD_JObjAddChild(HSD_JObjGetParent(last), data->extra_slot);
}

/* row slots animate to the visible row count and stop at 7 */
s32 modRulePlus_ClampVisible(s32 visible)
{
    return visible > SLOT_COUNT ? SLOT_COUNT : visible;
}

/* all rows share the 7 row span evenly */
void modRulePlus_SpreadSlots(MenuRulesPlusData* data)
{
    const s32 rows = SLOT_COUNT + 1;
    Vec3 first;
    Vec3 last;
    Vec3 pos;
    s32 i;

    if (data->extra_slot == NULL) {
        return;
    }
    HSD_JObjGetTranslation(modRulePlus_GetSlot(data, 0), &first);
    HSD_JObjGetTranslation(modRulePlus_GetSlot(data, rows - 2), &last);
    for (i = 1; i < rows; i++) {
        lbVector_Lerp(&first, &last, &pos, (f32) i / (rows - 1));
        HSD_JObjSetTranslate(modRulePlus_GetSlot(data, i), &pos);
    }
}
