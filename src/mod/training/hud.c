#include "hud.h"

#include <stdio.h>
#include <string.h>

#include "combo.h"
#include "debugcfg.h"
#include "fighterstate.h"
#include "framedata.h"
#include "inputdisplay.h"
#include "ledgeinfo.h"
#include <melee/ft/types.h>
#include <melee/gm/gmscene.h>
#include <melee/if/ifall.h>
#include <melee/if/ifstatus.h>
#include <melee/if/types.h>
#include <melee/lb/lbcollision.h>
#include <melee/pl/player.h>
#include <mod/core/label.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/sislib.h>

/* the first pass runs before the text gobjs so quads stay under letters */
#define DRAW_PASS 0
#define HUD_GX_LINK 11
#define HUD_PROC_PRIO 17
#define VS_PAUSE_FLAG 1
/* two status items fit a slot, joined by this */
#define STATUS_GAP "  "

typedef struct HudWidget {
    /* the widget reads out in the top edge slots */
    bool in_slot;
    bool (*is_on)(void);
    void (*create)(void);
    void (*destroy)(void);
    void (*update)(s32 hud_idx);
    /* one item for the status line, or false when there is nothing to say */
    bool (*status)(s32 hud_idx, char* str);
    void (*draw)(s32 hud_idx);
    void (*hide)(void);
} HudWidget;

typedef struct HudSlot {
    HudLine tag;
    HudLine status;
    bool shown;
    bool can_act;
} HudSlot;

/* the hud camera of IfAll.usd sits at z 64 with a 41.5 degree view */
#define HUD_EYE_Z 64.0f
#define HUD_HALF_FOV_TAN 0.3793f
#define HUD_GLYPH_HEIGHT 32.0f

/* hud units are about ten pixels at 640 wide. one slot per port along the
 * top edge, two lines each, the shadow sits down and right of its text and
 * glyphs clip left of -28. the slots step around what the game already puts
 * up there: the training mode title at the left in training, the match timer
 * at the center in vs */
static const struct {
    f32 input_y;
    f32 status_y;
    f32 lamp_x;
    f32 lamp_size;
    f32 shadow_dx;
    f32 shadow_dy;
    f32 font_width;
    f32 font_height;
} Layout = { 22.35f, 21.3f, 1.75f, 0.55f, 0.1f, -0.1f, 0.019f, 0.026f };

static const f32 modHud_SlotsVs[HUD_PLAYERS] = { -28.0f, -17.5f, 6.0f,
                                                 16.5f,  -28.0f, 6.0f };
static const f32 modHud_SlotsTraining[HUD_PLAYERS] = { -8.5f, 1.5f,  11.5f,
                                                       21.5f, -8.5f, 11.5f };

static GXColor modHud_ShadowColor = { 0x00, 0x00, 0x00, 0xFF };
static GXColor modHud_StatusColor = { 0xF0, 0xF0, 0xF0, 0xFF };
static GXColor modHud_FreeColor = { 0x40, 0xE0, 0x40, 0xFF };
static GXColor modHud_BusyColor = { 0xFF, 0x50, 0x40, 0xFF };
/* the four port colors the game paints its damage cards with */
static GXColor modHud_PortColors[HUD_PLAYERS] = {
    { 0xFF, 0x50, 0x50, 0xFF }, { 0x60, 0x90, 0xFF, 0xFF },
    { 0xFF, 0xD0, 0x40, 0xFF }, { 0x50, 0xE0, 0x60, 0xFF },
    { 0xC0, 0xC0, 0xC0, 0xFF }, { 0xC0, 0xC0, 0xC0, 0xFF },
};

/* status items are joined in this order, the first two that speak are shown
 */
static const HudWidget modHud_Widgets[] = {
    { true, modInputDisplay_IsOn, modInputDisplay_Create,
      modInputDisplay_Destroy, modInputDisplay_Update, NULL,
      modInputDisplay_Draw, modInputDisplay_Hide },
    { true, modFrameData_IsOn, modFrameData_Create, NULL, modFrameData_Update,
      modFrameData_Status, NULL, NULL },
    { true, modLedgeInfo_IsOn, modLedgeInfo_Create, NULL, modLedgeInfo_Update,
      modLedgeInfo_Status, NULL, NULL },
    { false, modCombo_IsOn, modCombo_Create, modCombo_Destroy, modCombo_Update,
      NULL, NULL, modCombo_Hide },
};

static HSD_GObj* modHud_GObj;
static s32 modHud_CanvasIndex;
static HudSlot modHud_Slots[HUD_PLAYERS];
static const f32* modHud_SlotXs;

f32 modHud_Depth(void)
{
    return ifAll_GetPlayerHUDPosition(0)->z;
}

f32 modHud_LineHeight(void)
{
    return Layout.font_height * HUD_GLYPH_HEIGHT;
}

/* the lowest y the hud camera still shows at the hud's depth */
f32 modHud_Bottom(void)
{
    return -(HUD_EYE_Z - modHud_Depth()) * HUD_HALF_FOV_TAN;
}

bool modHud_PlayerInMatch(s32 hud_idx)
{
    return Player_GetPlayerSlotType(hud_idx) != Gm_PKind_NA;
}

bool modHud_PlayerVisible(s32 hud_idx)
{
    IfDamageState* state = &ifStatus_GetHUDInfo()->players[hud_idx];

    return state->HUD_parent_entity != NULL && !state->flags.hide_all_digits &&
           Player_GetEntity(hud_idx) != NULL &&
           !gm_GetDbPauseFlag(VS_PAUSE_FLAG);
}

f32 modHud_SlotX(s32 hud_idx)
{
    return modHud_SlotXs[hud_idx];
}

f32 modHud_InputY(void)
{
    return Layout.input_y;
}

static HSD_Text* modHud_CreateText(GXColor* color, f32 font_width,
                                   f32 font_height, HudAlign align)
{
    HSD_Text* text = modLabel_CreateBlank(HUD_FONT, modHud_CanvasIndex,
                                          font_width, font_height);

    /* alignment only applies to strings added after it is set */
    text->default_alignment = align;
    HSD_SisLib_803A6B98(text, 0.0f, 0.0f, " ");
    HSD_SisLib_803A74F0(text, 0, color);
    text->hidden = true;
    return text;
}

/* the shadow is made first so the text renders over it */
static void modHud_LineBuild(HudLine* line, GXColor* color, f32 font_width,
                             f32 font_height, HudAlign align)
{
    line->shadow =
        modHud_CreateText(&modHud_ShadowColor, font_width, font_height, align);
    line->text = modHud_CreateText(color, font_width, font_height, align);
    line->shown[0] = '\0';
}

void modHud_LineCreateSized(HudLine* line, GXColor* color, f32 font_width,
                            f32 font_height)
{
    modHud_LineBuild(line, color, font_width, font_height, HudAlign_Left);
}

void modHud_LineCreateAligned(HudLine* line, GXColor* color, HudAlign align)
{
    modHud_LineBuild(line, color, Layout.font_width, Layout.font_height,
                     align);
}

void modHud_LineCreate(HudLine* line, GXColor* color)
{
    modHud_LineCreateAligned(line, color, HudAlign_Left);
}

void modHud_LineFree(HudLine* line)
{
    modLabel_Free(&line->text);
    modLabel_Free(&line->shadow);
}

void modHud_LinePlace(HudLine* line, f32 x, f32 y)
{
    Vec3 pos;

    pos.x = x;
    pos.y = y;
    pos.z = modHud_Depth();
    modLabel_Place(line->text, &pos);
    pos.x += Layout.shadow_dx;
    pos.y += Layout.shadow_dy;
    modLabel_Place(line->shadow, &pos);
}

/* the text buffer is only rebuilt when what it says changes */
void modHud_LineSet(HudLine* line, const char* str)
{
    if (strcmp(line->shown, str) == 0) {
        return;
    }
    strncpy(line->shown, str, HUD_LINE_CHARS - 1);
    line->shown[HUD_LINE_CHARS - 1] = '\0';
    HSD_SisLib_803A70A0(line->text, 0, "%s", line->shown);
    HSD_SisLib_803A70A0(line->shadow, 0, "%s", line->shown);
}

void modHud_LineShow(HudLine* line, bool shown)
{
    line->text->hidden = !shown;
    line->shadow->hidden = !shown;
}

/* the glyphs are scaled at draw time so this needs no text rebuild */
void modHud_LineScale(HudLine* line, f32 scale)
{
    line->text->font_size.x = Layout.font_width * scale;
    line->text->font_size.y = Layout.font_height * scale;
    line->shadow->font_size = line->text->font_size;
}

void modHud_LineColor(HudLine* line, GXColor* color)
{
    HSD_SisLib_803A74F0(line->text, 0, color);
}

void modHud_DrawRect(f32 x, f32 y, f32 width, f32 height, GXColor* color)
{
    Vec3 min;
    Vec3 max;

    min.x = x - width / 2;
    min.y = y - height / 2;
    min.z = modHud_Depth();
    max.x = x + width / 2;
    max.y = y + height / 2;
    max.z = min.z;
    lbColl_80009DD4(&min, &max, color);
}

/* the status line joins what the widgets have to say, two items at most */
static void modHud_UpdateStatus(HudSlot* slot, s32 hud_idx)
{
    char line[HUD_LINE_CHARS];
    char first[HUD_LINE_CHARS];
    char second[HUD_LINE_CHARS];
    s32 items = 0;
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modHud_Widgets) && items < 2; i++) {
        if (modHud_Widgets[i].status != NULL && modHud_Widgets[i].is_on() &&
            modHud_Widgets[i].status(hud_idx, items == 0 ? first : second))
        {
            items++;
        }
    }
    if (items == 0) {
        modHud_LineShow(&slot->status, false);
        return;
    }
    if (items == 1 ||
        strlen(first) + strlen(STATUS_GAP) + strlen(second) >= HUD_LINE_CHARS)
    {
        sprintf(line, "%s", first);
    } else {
        sprintf(line, "%s%s%s", first, STATUS_GAP, second);
    }
    modHud_LinePlace(&slot->status, modHud_SlotX(hud_idx), Layout.status_y);
    modHud_LineSet(&slot->status, line);
    modHud_LineShow(&slot->status, true);
}

static void modHud_UpdateSlot(HudSlot* slot, s32 hud_idx)
{
    Fighter* fp = modFighterState_Get(hud_idx);
    s32 i;

    /* widgets still run for hidden players so their tracking stays current */
    for (i = 0; i < ARRAY_SIZE(modHud_Widgets); i++) {
        if (modHud_Widgets[i].is_on()) {
            modHud_Widgets[i].update(hud_idx);
        }
    }
    if (slot->tag.text == NULL) {
        return;
    }
    slot->shown = fp != NULL && modHud_PlayerVisible(hud_idx);
    modHud_LineShow(&slot->tag, slot->shown);
    if (!slot->shown) {
        modHud_LineShow(&slot->status, false);
        return;
    }
    slot->can_act = modFighterState_CanAct(fp);
    modHud_LinePlace(&slot->tag, modHud_SlotX(hud_idx), Layout.input_y);
    modHud_UpdateStatus(slot, hud_idx);
}

static void modHud_Update(HSD_GObj* gobj)
{
    s32 i;

    for (i = 0; i < HUD_PLAYERS; i++) {
        modHud_UpdateSlot(&modHud_Slots[i], i);
    }
}

static void modHud_HideAll(void)
{
    s32 i;

    for (i = 0; i < HUD_PLAYERS; i++) {
        if (modHud_Slots[i].tag.text != NULL) {
            modHud_LineShow(&modHud_Slots[i].tag, false);
            modHud_LineShow(&modHud_Slots[i].status, false);
        }
        modHud_Slots[i].shown = false;
    }
    for (i = 0; i < ARRAY_SIZE(modHud_Widgets); i++) {
        if (modHud_Widgets[i].hide != NULL && modHud_Widgets[i].is_on()) {
            modHud_Widgets[i].hide();
        }
    }
}

/* procs are frozen while paused so the draw callback owns hiding */
static void modHud_Draw(HSD_GObj* gobj, intptr_t pass)
{
    s32 i;
    s32 w;

    if (pass != DRAW_PASS) {
        return;
    }
    if (gm_GetDbPauseFlag(VS_PAUSE_FLAG)) {
        modHud_HideAll();
        return;
    }
    for (i = 0; i < HUD_PLAYERS; i++) {
        if (!modHud_Slots[i].shown) {
            continue;
        }
        modHud_DrawRect(modHud_SlotX(i) + Layout.lamp_x, Layout.input_y,
                        Layout.lamp_size, Layout.lamp_size,
                        modHud_Slots[i].can_act ? &modHud_FreeColor
                                                : &modHud_BusyColor);
        for (w = 0; w < ARRAY_SIZE(modHud_Widgets); w++) {
            if (modHud_Widgets[w].draw != NULL && modHud_Widgets[w].is_on()) {
                modHud_Widgets[w].draw(i);
            }
        }
    }
}

/* in_slot limits the check to widgets that read out in the slots */
static bool modHud_AnyOn(bool in_slot)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modHud_Widgets); i++) {
        if ((!in_slot || modHud_Widgets[i].in_slot) &&
            modHud_Widgets[i].is_on())
        {
            return true;
        }
    }
    return false;
}

void modHud_Create(void)
{
    char tag[HUD_LINE_CHARS];
    bool slots;
    s32 i;

    /* the previous scene freed everything the widgets pointed at */
    modHud_GObj = NULL;
    for (i = 0; i < HUD_PLAYERS; i++) {
        modHud_Slots[i].tag.text = NULL;
        modHud_Slots[i].tag.shadow = NULL;
        modHud_Slots[i].status.text = NULL;
        modHud_Slots[i].status.shadow = NULL;
        modHud_Slots[i].shown = false;
    }
    if (!modDebugCfg_Applies() || !modHud_AnyOn(false)) {
        return;
    }
    modHud_SlotXs =
        modDebugCfg_IsTraining() ? modHud_SlotsTraining : modHud_SlotsVs;
    modHud_CanvasIndex = HSD_SisLib_803A611C(HUD_FONT, ifAll_GetHUDGObj(), 9,
                                             0x12, 0, HUD_GX_LINK, 0, 0x13);
    modHud_GObj = GObj_Create(0xE, 0xF, 0);
    GObj_SetupGXLink(modHud_GObj, modHud_Draw, HUD_GX_LINK, 0);
    HSD_GObj_SetupProc(modHud_GObj, modHud_Update, HUD_PROC_PRIO);
    /* a hud of only free placed widgets puts nothing along the top edge */
    slots = modHud_AnyOn(true);
    for (i = 0; i < HUD_PLAYERS && slots; i++) {
        if (!modHud_PlayerInMatch(i)) {
            continue;
        }
        modHud_LineCreate(&modHud_Slots[i].tag, &modHud_PortColors[i]);
        sprintf(tag, "P%d", i + 1);
        modHud_LineSet(&modHud_Slots[i].tag, tag);
        modHud_LineCreate(&modHud_Slots[i].status, &modHud_StatusColor);
    }
    for (i = 0; i < ARRAY_SIZE(modHud_Widgets); i++) {
        if (modHud_Widgets[i].is_on()) {
            modHud_Widgets[i].create();
        }
    }
}

void modHud_Destroy(void)
{
    s32 i;

    if (modHud_GObj == NULL) {
        return;
    }
    HSD_GObjFree(modHud_GObj);
    modHud_GObj = NULL;
    for (i = 0; i < HUD_PLAYERS; i++) {
        modHud_LineFree(&modHud_Slots[i].tag);
        modHud_LineFree(&modHud_Slots[i].status);
    }
    /* a widget that was off this match holds nothing from this scene */
    for (i = 0; i < ARRAY_SIZE(modHud_Widgets); i++) {
        if (modHud_Widgets[i].destroy != NULL && modHud_Widgets[i].is_on()) {
            modHud_Widgets[i].destroy();
        }
    }
}
