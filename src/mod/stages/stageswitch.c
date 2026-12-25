#include "stageswitch.h"

#include "stagelist.h"
#include "stageprefs.h"
#include <dolphin/os.h>
#include <melee/gm/gm_1601.h>
#include <melee/lb/lb_00B0.h>
#include <melee/mn/inlines.h>
#include <melee/mn/mnmain.h>
#include <mod/core/label.h>
#include <mod/rules/hazardlist.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

/* mirrors MnStageSwData in mnstagesw.c */
typedef struct modStageSwitch_Data {
    /* +00 */ u8 menu;
    /* +01 */ u8 hover;
    /* +02 */ u8 states[29];
    /* +1F */ u8 state;
    /* +20 */ HSD_JObj* joints[6];
    /* +38 */ u8 pad[8];
    /* +40 */ HSD_Text* texts[29];
} modStageSwitch_Data;

enum {
    ROWS = 29,
    COLUMN_ROWS = 15,
    LEFT_COLUMN = 3,
    RIGHT_COLUMN = 5,
    TOGGLE_JOINT = 2,
    HOVER_JOINT = 3
};

#define MENU_FONT 0
#define PAGE_VANILLA 0
#define NO_ROW (-1)
/* the vanilla names carry this scale inside their own text data */
#define NAME_SCALE (138.0f / 256.0f)
#define INPUT_LEFT (1 << 2)
#define INPUT_RIGHT (1 << 3)

static u8 modStageSwitch_page;
static s32 modStageSwitch_first;
static s32 modStageSwitch_shown;
static const u8* modStageSwitch_order;
static HSD_Text* modStageSwitch_texts[ROWS];

static s32 modStageSwitch_Pages(void)
{
    return modStageList_Pages(ROWS);
}

static void modStageSwitch_Turn(u8 page)
{
    modStageSwitch_page = page;
    modStageSwitch_shown = 0;
    if (page != PAGE_VANILLA) {
        modStageSwitch_shown =
            modStageList_Page(ROWS, page - 1, &modStageSwitch_first);
    }
}

static s32 modStageSwitch_Row(u8 idx)
{
    s32 row;

    for (row = 0; row < ROWS; row++) {
        if (modStageSwitch_order[row] == idx) {
            return row;
        }
    }
    return NO_ROW;
}

/* list index a row shows on the open mod page, past the list when empty */
static s32 modStageSwitch_Stage(s32 row)
{
    if (row >= modStageSwitch_shown) {
        return modStageList_Count();
    }
    return modStageSwitch_first + row;
}

static bool modStageSwitch_RowSelectable(s32 row)
{
    return modHazardList_IsSelectable(
        modStageSwitch_Kind(modStageSwitch_order[row]));
}

static s32 modStageSwitch_CountSelectable(void)
{
    s32 count = 0;
    s32 row;

    for (row = 0; row < ROWS; row++) {
        if (modStageSwitch_RowSelectable(row)) {
            count++;
        }
    }
    return count;
}

static HSD_JObj* modStageSwitch_RowJoint(modStageSwitch_Data* data, s32 row)
{
    HSD_JObj* jobj;
    s32 first;
    s32 i;

    if (row < COLUMN_ROWS) {
        jobj = HSD_JObjGetChild(data->joints[LEFT_COLUMN]);
        first = 0;
    } else {
        jobj = HSD_JObjGetChild(data->joints[RIGHT_COLUMN]);
        first = COLUMN_ROWS;
    }
    for (i = first; i < row; i++) {
        jobj = HSD_JObjGetNext(jobj);
    }
    return jobj;
}

static void modStageSwitch_FreeTexts(void)
{
    s32 row;

    for (row = 0; row < ROWS; row++) {
        modLabel_Free(&modStageSwitch_texts[row]);
    }
}

static HSD_Text* modStageSwitch_CopyText(HSD_Text* vanilla, const char* name)
{
    HSD_Text* text = modLabel_CreateBlank(
        MENU_FONT, mn_804D6BB5, vanilla->font_size.x, vanilla->font_size.y);

    text->pos_x = vanilla->pos_x;
    text->pos_y = vanilla->pos_y;
    text->pos_z = vanilla->pos_z;
    text->box_size_x = vanilla->box_size_x;
    text->box_size_y = vanilla->box_size_y;
    text->default_alignment = vanilla->default_alignment;
    text->default_fitting = vanilla->default_fitting;
    text->text_color = vanilla->text_color;
    text->x34.x = NAME_SCALE;
    text->x34.y = NAME_SCALE;
    /* the line height is measured before the line sets its own scale */
    text->x80 = text->x34;
    /* a right aligned line ends at its own x origin and not the box end */
    HSD_SisLib_803A6B98(text, vanilla->box_size_x, 0.0f, "%s", name);
    return text;
}

/* vanilla names hide on a mod page and the mod page draws its own */
static void modStageSwitch_ShowNames(modStageSwitch_Data* data)
{
    bool mod_page = modStageSwitch_page != PAGE_VANILLA;
    s32 stage;
    s32 row;

    modStageSwitch_FreeTexts();
    for (row = 0; row < ROWS; row++) {
        data->texts[row]->hidden = mod_page;
        stage = modStageSwitch_Stage(row);
        if (!mod_page || stage >= modStageList_Count()) {
            continue;
        }
        modStageSwitch_texts[row] = modStageSwitch_CopyText(
            data->texts[row], modStageList_Name(stage));
        if (!modStageSwitch_RowSelectable(row)) {
            modHazardList_DimText(modStageSwitch_texts[row]);
        }
    }
}

/* toggles go back to the save before the page changes */
static void modStageSwitch_Store(modStageSwitch_Data* data)
{
    s32 row;

    for (row = 0; row < ROWS; row++) {
        if (modStageSwitch_RowSelectable(row)) {
            modHazardList_SetStageOn(modStageSwitch_order[row],
                                     data->states[row]);
        }
    }
}

static void modStageSwitch_ShowRows(modStageSwitch_Data* data, s32 hover)
{
    HSD_JObj* jobj;
    HSD_JObj* part;
    s32 row;

    for (row = 0; row < ROWS; row++) {
        jobj = modStageSwitch_RowJoint(data, row);
        data->states[row] = 0;
        if (!modStageSwitch_RowSelectable(row)) {
            HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
            continue;
        }
        data->states[row] =
            modHazardList_IsStageOn(modStageSwitch_order[row]) != 0;
        HSD_JObjClearFlagsAll(jobj, JOBJ_HIDDEN);
        lb_80011E24(jobj, &part, TOGGLE_JOINT, -1);
        HSD_JObjReqAnimAll(part, data->states[row]);
        HSD_JObjAnimAll(part);
        if (row != hover) {
            lb_80011E24(jobj, &part, HOVER_JOINT, -1);
            HSD_JObjSetFlagsAll(part, JOBJ_HIDDEN);
        }
    }
}

/* the nearest selectable row to where the cursor left the old page */
static s32 modStageSwitch_Nearest(s32 row)
{
    s32 step;

    for (step = 0; step < ROWS; step++) {
        if (row - step >= 0 && modStageSwitch_RowSelectable(row - step)) {
            return row - step;
        }
        if (row + step < ROWS && modStageSwitch_RowSelectable(row + step)) {
            return row + step;
        }
    }
    return NO_ROW;
}

/* pages with nothing to toggle are skipped so the cursor always lands */
static s32 modStageSwitch_Next(s32 step)
{
    s32 pages = modStageSwitch_Pages() + 1;
    u8 page = modStageSwitch_page;
    s32 i;

    for (i = 1; i < pages; i++) {
        modStageSwitch_Turn((page + step * i + pages) % pages);
        if (modStageSwitch_CountSelectable() != 0) {
            return modStageSwitch_page;
        }
    }
    modStageSwitch_Turn(page);
    return page;
}

void modStageSwitch_Open(void)
{
    s32 row;

    modStageList_Load();
    modStageSwitch_Turn(PAGE_VANILLA);
    for (row = 0; row < ROWS; row++) {
        modStageSwitch_texts[row] = NULL;
    }
}

/* right off the right column or left off the left column turns the page */
bool modStageSwitch_Flip(void* data, u32 buttons, const u8* order)
{
    modStageSwitch_Data* menu = data;
    u8 hover = mn_804A04F0.hovered_selection;
    u8 page = modStageSwitch_page;
    s32 row;
    s32 step;

    if ((buttons & INPUT_RIGHT) && hover >= COLUMN_ROWS) {
        step = 1;
        row = hover - COLUMN_ROWS;
    } else if ((buttons & INPUT_LEFT) && hover < COLUMN_ROWS) {
        step = -1;
        row = hover + COLUMN_ROWS < ROWS ? hover + COLUMN_ROWS : ROWS - 1;
    } else {
        return false;
    }
    if (modStageSwitch_Pages() == 0) {
        return false;
    }
    modStageSwitch_order = order;
    modStageSwitch_Store(menu);
    if (modStageSwitch_Next(step) == page) {
        return false;
    }
    row = modStageSwitch_Nearest(row);
    modStageSwitch_ShowRows(menu, row);
    modStageSwitch_ShowNames(menu);
    mn_804A04F0.hovered_selection = row;
    mn_804A04F0.confirmed_selection = menu->states[row];
    sfxMove();
    OSReport("mod: stage switch page %d of %d\n", modStageSwitch_page,
             modStageSwitch_Pages());
    return true;
}

void modStageSwitch_Close(void)
{
    modStageSwitch_FreeTexts();
    modStageSwitch_Turn(PAGE_VANILLA);
}

u16 modStageSwitch_Kind(u8 idx)
{
    if (modStageSwitch_page == PAGE_VANILLA) {
        return gm_801641CC(idx);
    }
    return modStageList_Kind(modStageSwitch_Stage(modStageSwitch_Row(idx)));
}

bool modStageSwitch_IsModPage(void)
{
    return modStageSwitch_page != PAGE_VANILLA;
}

/* in the hazards list only stages that keep their base hazards toggle */
bool modStageSwitch_IsSelectable(u16 kind, bool hazards)
{
    const modStageList_Row* row = modStageList_Find(kind);

    return row != NULL && (!hazards || (row->flags & MOD_STAGE_HAZARDS));
}

bool modStageSwitch_IsOn(u8 idx, bool hazards)
{
    s32 stage = modStageList_Index(modStageSwitch_Kind(idx));

    if (stage < 0) {
        return false;
    }
    return hazards ? modStagePrefs_HasHazards(stage)
                   : modStagePrefs_InRandom(stage);
}

void modStageSwitch_SetOn(u8 idx, bool hazards, u8 on)
{
    s32 stage = modStageList_Index(modStageSwitch_Kind(idx));

    if (stage < 0) {
        return;
    }
    if (hazards) {
        modStagePrefs_SetHazards(stage, on);
    } else {
        modStagePrefs_SetInRandom(stage, on);
    }
}
