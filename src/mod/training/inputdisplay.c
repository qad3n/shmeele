#include "inputdisplay.h"

#include "debugcfg.h"
#include "fighterstate.h"
#include "hud.h"
#include <melee/ft/fighter.h>
#include <melee/ft/inlines.h>
#include <melee/ft/kinds/ftCommon/ftCo_0A01.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/sislib.h>

typedef struct InputButton {
    const char* label;
    HSD_Pad bit;
    GXColor color;
} InputButton;

typedef struct InputSlot {
    HudLine row;
    HSD_Pad shown;
    HSD_Pad shown_blocked;
    HSD_Pad prev_held;
    HSD_Pad blocked;
    bool visible;
    Vec2 lstick;
    Vec2 cstick;
} InputSlot;

/* offsets along the input line from the slot's left edge, after the port tag
 * and the lamp the hud draws there. the letters use a narrower face so the
 * row stays inside its slot */
static const struct {
    f32 lstick_x;
    f32 lstick_gate;
    f32 cstick_x;
    f32 cstick_gate;
    f32 dot;
    f32 letters_x;
    f32 letter_spacing;
    f32 cap_x;
    f32 cap_width;
    f32 cap_height;
    f32 font_width;
    f32 font_height;
} Layout = { 2.9f,  1.0f,  4.1f, 0.8f,  0.3f,   5.0f,
             29.5f, 0.25f, 0.5f, 0.85f, 0.017f, 0.026f };

static InputButton modInputDisplay_Buttons[] = {
    { "A", HSD_PAD_A, { 0x00, 0xE0, 0x8C, 0xFF } },
    { "B", HSD_PAD_B, { 0xFF, 0x40, 0x40, 0xFF } },
    { "X", HSD_PAD_X, { 0xFF, 0xFF, 0xFF, 0xFF } },
    { "Y", HSD_PAD_Y, { 0xFF, 0xFF, 0xFF, 0xFF } },
    { "Z", HSD_PAD_Z, { 0x9C, 0x78, 0xFF, 0xFF } },
    { "L", HSD_PAD_L, { 0xFF, 0xFF, 0xFF, 0xFF } },
    { "R", HSD_PAD_R, { 0xFF, 0xFF, 0xFF, 0xFF } },
};

static GXColor modInputDisplay_IdleColor = { 0x80, 0x80, 0x80, 0xFF };
/* a press the fighter could not use, white on a red key cap so B stays clear
 */
static GXColor modInputDisplay_BlockedLetter = { 0xFF, 0xFF, 0xFF, 0xFF };
static GXColor modInputDisplay_BlockedCap = { 0xE0, 0x20, 0x20, 0xC0 };
/* the quad tev multiplies vertex color by the same color so channels square */
static GXColor modInputDisplay_GateColor = { 0x00, 0x00, 0x00, 0x98 };
static GXColor modInputDisplay_LStickColor = { 0xFF, 0xFF, 0xFF, 0xFF };
static GXColor modInputDisplay_CStickColor = { 0xFF, 0xA8, 0x48, 0xFF };

static InputSlot modInputDisplay_Slots[HUD_PLAYERS];

bool modInputDisplay_IsOn(void)
{
    return modDebugCfg_Get(ModSetting_InputDisplay) != ModInput_Off;
}

static GXColor* modInputDisplay_LetterColor(InputButton* button, HSD_Pad held,
                                            HSD_Pad blocked)
{
    if (blocked & button->bit) {
        return &modInputDisplay_BlockedLetter;
    }
    if (held & button->bit) {
        return &button->color;
    }
    return &modInputDisplay_IdleColor;
}

static void modInputDisplay_Recolor(InputSlot* slot, HSD_Pad held,
                                    HSD_Pad blocked)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modInputDisplay_Buttons); i++) {
        HSD_SisLib_803A74F0(slot->row.text, i,
                            modInputDisplay_LetterColor(
                                &modInputDisplay_Buttons[i], held, blocked));
    }
    slot->shown = held;
    slot->shown_blocked = blocked;
}

/* a press is wasted when the fighter cannot act and its state does not read
 * that button. held shoulders are fine once free since shield comes out then
 */
static void modInputDisplay_TrackBlocked(InputSlot* slot, Fighter* fp,
                                         HSD_Pad held)
{
    HSD_Pad pressed = held & ~slot->prev_held;

    if (!modFighterState_CanAct(fp)) {
        slot->blocked |= pressed & ~modFighterState_BusyInputs(fp);
    } else {
        slot->blocked &= ~(HSD_PAD_L | HSD_PAD_R);
    }
    slot->blocked &= held;
    slot->prev_held = held;
}

/* fighter input folds z into a and zeroes deadzones so read the raw source */
static HSD_Pad modInputDisplay_Sample(InputSlot* slot, Fighter* fp)
{
    HSD_Pad held;
    f32 analog_l;
    f32 analog_r;

    if (ftCo_IsCpuControlled(fp)) {
        held = ftCo_GetCpuButtons(fp);
        slot->lstick.x = ftCo_GetCpuLStickX(fp);
        slot->lstick.y = ftCo_GetCpuLStickY(fp);
        slot->cstick.x = ftCo_GetCpuCStickX(fp);
        slot->cstick.y = ftCo_GetCpuCStickY(fp);
        analog_l = ftCo_GetCpuLTrigger(fp);
        analog_r = ftCo_GetCpuRTrigger(fp);
    } else {
        HSD_PadStatus* status = &HSD_PadGameStatus[fp->pad_port];

        held = status->button;
        slot->lstick.x = status->nml_stickX;
        slot->lstick.y = status->nml_stickY;
        slot->cstick.x = status->nml_subStickX;
        slot->cstick.y = status->nml_subStickY;
        analog_l = status->nml_analogL;
        analog_r = status->nml_analogR;
    }
    if (analog_l > p_ftCommonData->analog_shoulder_deadzone) {
        held |= HSD_PAD_L;
    }
    if (analog_r > p_ftCommonData->analog_shoulder_deadzone) {
        held |= HSD_PAD_R;
    }
    return held;
}

void modInputDisplay_Update(s32 hud_idx)
{
    InputSlot* slot = &modInputDisplay_Slots[hud_idx];
    Fighter* fp = modFighterState_Get(hud_idx);
    HSD_Pad held;

    if (slot->row.text == NULL) {
        return;
    }
    slot->visible = fp != NULL && modHud_PlayerVisible(hud_idx);
    modHud_LineShow(&slot->row, slot->visible);
    if (fp == NULL) {
        return;
    }
    held = modInputDisplay_Sample(slot, fp);
    modInputDisplay_TrackBlocked(slot, fp, held);
    if (held != slot->shown || slot->blocked != slot->shown_blocked) {
        modInputDisplay_Recolor(slot, held, slot->blocked);
    }
    modHud_LinePlace(&slot->row, modHud_SlotX(hud_idx) + Layout.letters_x,
                     modHud_InputY());
}

static void modInputDisplay_DrawStick(f32 x, f32 y, f32 gate, Vec2* stick,
                                      GXColor* color)
{
    f32 travel = (gate - Layout.dot) / 2;

    modHud_DrawRect(x, y, gate, gate, &modInputDisplay_GateColor);
    modHud_DrawRect(x + stick->x * travel, y + stick->y * travel, Layout.dot,
                    Layout.dot, color);
}

/* one cap per letter cell, quads draw before the letters so they sit behind
 */
static void modInputDisplay_DrawCaps(InputSlot* slot, f32 x, f32 y)
{
    f32 cell = Layout.letter_spacing * slot->row.text->font_size.x;
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modInputDisplay_Buttons); i++) {
        if (slot->blocked & modInputDisplay_Buttons[i].bit) {
            modHud_DrawRect(x + Layout.letters_x + cell * i + Layout.cap_x, y,
                            Layout.cap_width, Layout.cap_height,
                            &modInputDisplay_BlockedCap);
        }
    }
}

void modInputDisplay_Draw(s32 hud_idx)
{
    InputSlot* slot = &modInputDisplay_Slots[hud_idx];
    f32 x = modHud_SlotX(hud_idx);
    f32 y = modHud_InputY();

    if (!slot->visible) {
        return;
    }
    modInputDisplay_DrawStick(x + Layout.lstick_x, y, Layout.lstick_gate,
                              &slot->lstick, &modInputDisplay_LStickColor);
    modInputDisplay_DrawStick(x + Layout.cstick_x, y, Layout.cstick_gate,
                              &slot->cstick, &modInputDisplay_CStickColor);
    modInputDisplay_DrawCaps(slot, x, y);
}

void modInputDisplay_Hide(void)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modInputDisplay_Slots); i++) {
        if (modInputDisplay_Slots[i].row.text != NULL) {
            modHud_LineShow(&modInputDisplay_Slots[i].row, false);
            modInputDisplay_Slots[i].visible = false;
        }
    }
}

/* one entry per letter so each can be colored on its own, built before the
 * match starts so it never allocates mid match */
static void modInputDisplay_CreateRow(InputSlot* slot)
{
    s32 i;

    modHud_LineCreateSized(&slot->row, &modInputDisplay_IdleColor,
                           Layout.font_width, Layout.font_height);
    for (i = 1; i < ARRAY_SIZE(modInputDisplay_Buttons); i++) {
        HSD_SisLib_803A6B98(slot->row.text, i * Layout.letter_spacing, 0.0f,
                            modInputDisplay_Buttons[i].label);
    }
    HSD_SisLib_803A70A0(slot->row.text, 0, "%s",
                        modInputDisplay_Buttons[0].label);
    HSD_SisLib_803A70A0(slot->row.shadow, 0, "%s", "       ");
    modInputDisplay_Recolor(slot, 0, 0);
}

void modInputDisplay_Create(void)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modInputDisplay_Slots); i++) {
        InputSlot* slot = &modInputDisplay_Slots[i];

        slot->row.text = NULL;
        slot->row.shadow = NULL;
        slot->visible = false;
        slot->prev_held = 0;
        slot->blocked = 0;
        if (modHud_PlayerInMatch(i)) {
            modInputDisplay_CreateRow(slot);
        }
    }
}

void modInputDisplay_Destroy(void)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modInputDisplay_Slots); i++) {
        modHud_LineFree(&modInputDisplay_Slots[i].row);
    }
}
