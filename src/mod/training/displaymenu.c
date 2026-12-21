#include "displaymenu.h"

#include "debugcfg.h"
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/inlines.h>
#include <melee/mn/types.h>
#include <mod/core/label.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

#define ROW_COUNT 6
/* the deflicker description the vanilla screen shows */
#define DEFLICKER_DESC 0xBD
#define BADGE_JOINT 5

typedef enum MenuPage {
    MenuPage_Screen,
    MenuPage_Training,
} MenuPage;

/* page one is the vanilla deflicker toggle plus the entry row */
typedef enum ScreenFocus {
    ScreenFocus_Deflicker,
    ScreenFocus_Entry,
    ScreenFocus_Count,
} ScreenFocus;

typedef struct DisplayRow {
    const char* label;
    ModSetting setting;
    const char* const* values;
    const char* desc_top;
    const char* desc_bottom;
} DisplayRow;

static const char* const modDisplayMenu_Hitbox[] = { "OFF", "ACTIVE",
                                                     "ALWAYS" };
static const char* const modDisplayMenu_FrameData[] = { "OFF", "BASIC",
                                                        "FULL" };
static const char* const modDisplayMenu_OnOff[] = { "OFF", "ON" };
static const char* const modDisplayMenu_Ledge[] = { "OFF", "ON", "BOXES" };

static const DisplayRow modDisplayMenu_Rows[ROW_COUNT] = {
    { "Input Display", ModSetting_InputDisplay, modDisplayMenu_OnOff,
      "Show each player's buttons and sticks.",
      "A press that cannot be used turns red." },
    { "Hitbox Display", ModSetting_HitboxDisplay, modDisplayMenu_Hitbox,
      "ACTIVE shows bubbles while attacks are out.",
      "ALWAYS keeps body bubbles on screen too." },
    { "Frame Data", ModSetting_FrameData, modDisplayMenu_FrameData,
      "Show actions, frame counts and timing.",
      "FULL adds frame advantage after hits." },
    { "Ledge Info", ModSetting_LedgeInfo, modDisplayMenu_Ledge,
      "ON shows ledge timers and intangible frames.",
      "BOXES adds collision diamonds and grab range." },
    { "Frame Step", ModSetting_FrameStep, modDisplayMenu_OnOff,
      "In Training, open the menu and press Z.",
      "Z steps one frame, START resumes." },
    { "Combo Display", ModSetting_Combo, modDisplayMenu_OnOff,
      "Show the attacks of each combo as they land.",
      "The finished combo stays with its damage." },
};

/* page two lists the options where the sample preview sits, so only the
 * preview panel steps aside and the deflicker box stays as it is */
static const s32 modDisplayMenu_PageJoints[] = { 1, 2, 3, 4 };

static const struct {
    f32 entry_offset;
    f32 entry_x;
    f32 row_font_width;
    f32 row_font_height;
    f32 page_font_width;
    f32 page_font_height;
    f32 heading_x;
    f32 heading_y;
    f32 rows_x;
    f32 rows_y;
    f32 row_pitch;
    f32 value_gap;
    f32 desc_y;
} Layout = { 3.5f, -164.0f, 0.024f, 0.032f, 0.032f, 0.042f, 2.0f,
             6.8f, 2.0f,    4.2f,   2.0f,   14.0f,  8.0f };

static GXColor modDisplayMenu_Selected = { 0xFF, 0xFF, 0xFF, 0xFF };
static GXColor modDisplayMenu_Idle = { 0x80, 0x80, 0x80, 0xFF };
static GXColor modDisplayMenu_On = { 0x30, 0xE0, 0x30, 0xFF };
static GXColor modDisplayMenu_Off = { 0xB4, 0xB4, 0xB4, 0xFF };
static GXColor modDisplayMenu_Heading = { 0xA0, 0xA0, 0xA0, 0xFF };

static MenuPage modDisplayMenu_Page;
static s32 modDisplayMenu_Focus;
static HSD_Text* modDisplayMenu_Entry;
static HSD_Text* modDisplayMenu_Title;
static HSD_Text* modDisplayMenu_RowText[ROW_COUNT];
static u32 modDisplayMenu_SavedFlags[ARRAY_SIZE(modDisplayMenu_PageJoints)];

void modDisplayMenu_Free(void)
{
    s32 i;

    modLabel_Free(&modDisplayMenu_Entry);
    modLabel_Free(&modDisplayMenu_Title);
    for (i = 0; i < ROW_COUNT; i++) {
        modLabel_Free(&modDisplayMenu_RowText[i]);
    }
}

/* the previous screen freed everything these pointed at */
void modDisplayMenu_Reset(void)
{
    s32 i;

    modDisplayMenu_Page = MenuPage_Screen;
    modDisplayMenu_Focus = ScreenFocus_Deflicker;
    modDisplayMenu_Entry = NULL;
    modDisplayMenu_Title = NULL;
    for (i = 0; i < ROW_COUNT; i++) {
        modDisplayMenu_RowText[i] = NULL;
    }
}

static void modDisplayMenu_ShowDesc(Menu* menu)
{
    const DisplayRow* row;

    if (menu->text != NULL) {
        HSD_SisLib_803A5CC4(menu->text);
        menu->text = NULL;
    }
    if (modDisplayMenu_Page == MenuPage_Screen) {
        if (modDisplayMenu_Focus == ScreenFocus_Deflicker) {
            Menu_InitCenterText(menu, DEFLICKER_DESC);
        } else {
            menu->text = modLabel_CreateDesc(
                Layout.desc_y, "Choose what is shown in battle to help",
                "learn timing, hitboxes and inputs.");
        }
        return;
    }
    row = &modDisplayMenu_Rows[modDisplayMenu_Focus];
    menu->text =
        modLabel_CreateDesc(Layout.desc_y, row->desc_top, row->desc_bottom);
}

static HSD_JObj* modDisplayMenu_PageJoint(HSD_JObj* root, s32 i)
{
    HSD_JObj* jobj = NULL;

    lb_80011E24(root, &jobj, modDisplayMenu_PageJoints[i], -1);
    return jobj;
}

static void modDisplayMenu_SavePageJoints(HSD_JObj* root)
{
    HSD_JObj* jobj;
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modDisplayMenu_PageJoints); i++) {
        jobj = modDisplayMenu_PageJoint(root, i);
        if (jobj != NULL) {
            modDisplayMenu_SavedFlags[i] = jobj->flags;
        }
    }
}

static void modDisplayMenu_RestorePageJoints(HSD_JObj* root)
{
    HSD_JObj* jobj;
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modDisplayMenu_PageJoints); i++) {
        jobj = modDisplayMenu_PageJoint(root, i);
        if (jobj != NULL) {
            jobj->flags = modDisplayMenu_SavedFlags[i];
        }
    }
}

/* applied every frame since the screen animations own these joints */
static void modDisplayMenu_HidePageJoints(HSD_JObj* root)
{
    HSD_JObj* jobj;
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modDisplayMenu_PageJoints); i++) {
        jobj = modDisplayMenu_PageJoint(root, i);
        if (jobj != NULL) {
            jobj->flags |= JOBJ_HIDDEN;
        }
    }
}

static void modDisplayMenu_OpenPage(MenuPage page, Menu* menu, HSD_JObj* root)
{
    sfxMove();
    if (page == MenuPage_Training) {
        modDisplayMenu_SavePageJoints(root);
    } else {
        modDisplayMenu_RestorePageJoints(root);
    }
    modDisplayMenu_Page = page;
    modDisplayMenu_Focus = page == MenuPage_Training ? 0 : ScreenFocus_Entry;
    modDisplayMenu_Free();
    modDisplayMenu_ShowDesc(menu);
}

static void modDisplayMenu_MoveFocus(u64 events, s32 count, Menu* menu)
{
    sfxMove();
    if (events & MenuInput_Up) {
        modDisplayMenu_Focus = (modDisplayMenu_Focus + count - 1) % count;
    } else {
        modDisplayMenu_Focus = (modDisplayMenu_Focus + 1) % count;
    }
    modDisplayMenu_Free();
    modDisplayMenu_ShowDesc(menu);
}

static void modDisplayMenu_Step(s32 delta)
{
    const DisplayRow* row = &modDisplayMenu_Rows[modDisplayMenu_Focus];
    s32 count = modDebugCfg_ValueCount(row->setting);

    sfxMove();
    modDebugCfg_Set(row->setting,
                    (modDebugCfg_Get(row->setting) + count + delta) % count);
    modLabel_Free(&modDisplayMenu_RowText[modDisplayMenu_Focus]);
}

/* deflicker owns A on page one, every other input on this screen is ours */
static bool modDisplayMenu_HandleScreen(u64 events, Menu* menu, HSD_JObj* root)
{
    if (events & (MenuInput_Up | MenuInput_Down)) {
        modDisplayMenu_MoveFocus(events, ScreenFocus_Count, menu);
        return true;
    }
    if (modDisplayMenu_Focus == ScreenFocus_Entry &&
        (events & MenuInput_AButton))
    {
        modDisplayMenu_OpenPage(MenuPage_Training, menu, root);
        return true;
    }
    return false;
}

static bool modDisplayMenu_HandleTraining(u64 events, Menu* menu,
                                          HSD_JObj* root)
{
    if (events & MenuInput_Back) {
        modDisplayMenu_OpenPage(MenuPage_Screen, menu, root);
        return true;
    }
    if (events & (MenuInput_Up | MenuInput_Down)) {
        modDisplayMenu_MoveFocus(events, ROW_COUNT, menu);
    } else if (events & MenuInput_Left) {
        modDisplayMenu_Step(-1);
    } else if (events & (MenuInput_Right | MenuInput_AButton)) {
        modDisplayMenu_Step(1);
    }
    /* page two swallows everything so deflicker cannot change behind it */
    return true;
}

bool modDisplayMenu_HandleInput(u64 events, Menu* menu, HSD_JObj* root)
{
    if (modDisplayMenu_Page == MenuPage_Training) {
        return modDisplayMenu_HandleTraining(events, menu, root);
    }
    return modDisplayMenu_HandleScreen(events, menu, root);
}

static HSD_Text* modDisplayMenu_CreateRow(const DisplayRow* row, bool focused)
{
    u8 value = modDebugCfg_Get(row->setting);
    HSD_Text* text = modLabel_Create(row->label, Layout.page_font_width,
                                     Layout.page_font_height);

    HSD_SisLib_803A6B98(text, Layout.value_gap / Layout.page_font_width, 0.0f,
                        row->values[value]);
    HSD_SisLib_803A74F0(
        text, 0, focused ? &modDisplayMenu_Selected : &modDisplayMenu_Idle);
    HSD_SisLib_803A74F0(text, 1,
                        value != 0 ? &modDisplayMenu_On : &modDisplayMenu_Off);
    return text;
}

static void modDisplayMenu_UpdateTraining(HSD_JObj* root)
{
    Vec3 pos;
    s32 i;

    modDisplayMenu_HidePageJoints(root);
    if (modDisplayMenu_Title == NULL) {
        modDisplayMenu_Title = modLabel_Create(
            "TRAINING DISPLAY", Layout.row_font_width, Layout.row_font_height);
        HSD_SisLib_803A74F0(modDisplayMenu_Title, 0, &modDisplayMenu_Heading);
    }
    pos.x = Layout.heading_x;
    pos.y = Layout.heading_y;
    pos.z = 0.0f;
    modLabel_Place(modDisplayMenu_Title, &pos);
    for (i = 0; i < ROW_COUNT; i++) {
        if (modDisplayMenu_RowText[i] == NULL) {
            modDisplayMenu_RowText[i] = modDisplayMenu_CreateRow(
                &modDisplayMenu_Rows[i], modDisplayMenu_Focus == i);
        }
        pos.x = Layout.rows_x;
        pos.y = Layout.rows_y - Layout.row_pitch * i;
        modLabel_Place(modDisplayMenu_RowText[i], &pos);
    }
}

/* the entry row has no baked art, so it is text pinned under the badge */
static void modDisplayMenu_UpdateScreen(HSD_JObj* root)
{
    HSD_JObj* badge;

    if (modDisplayMenu_Entry == NULL) {
        modDisplayMenu_Entry = modLabel_Create(
            "Training Display", Layout.row_font_width, Layout.row_font_height);
        HSD_SisLib_803A74F0(modDisplayMenu_Entry, 0,
                            modDisplayMenu_Focus == ScreenFocus_Entry
                                ? &modDisplayMenu_Selected
                                : &modDisplayMenu_Idle);
    }
    lb_80011E24(root, &badge, BADGE_JOINT, -1);
    modLabel_Follow(modDisplayMenu_Entry, badge);
    modDisplayMenu_Entry->pos_x += Layout.entry_x * Layout.row_font_width;
    modDisplayMenu_Entry->pos_y += Layout.entry_offset;
}

void modDisplayMenu_Update(HSD_JObj* root)
{
    if (modDisplayMenu_Page == MenuPage_Training) {
        modDisplayMenu_UpdateTraining(root);
    } else {
        modDisplayMenu_UpdateScreen(root);
    }
}
