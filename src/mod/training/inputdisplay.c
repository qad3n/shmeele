#include "inputdisplay.h"

#include "debugcfg.h"
#include "fighterstate.h"
#include "hud.h"
#include <melee/ft/fighter.h>
#include <melee/ft/inlines.h>
#include <melee/ft/kinds/ftCommon/ftCo_0A01.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/sislib.h>

// one blank for each letter of the row
#define kBlankRow "       "

typedef struct Button
{
	const char* label;
	HSD_Pad bit;
	GXColor color;
} Button;

typedef struct Slot
{
	HudLine row;
	HSD_Pad shown;
	HSD_Pad shownBlocked;
	HSD_Pad prevHeld;
	HSD_Pad blocked;
	bool visible;
	Vec2 lstick;
	Vec2 cstick;
} Slot;

static const struct
{
	f32 lstickX;
	f32 lstickGate;
	f32 cstickX;
	f32 cstickGate;
	f32 dot;
	f32 lettersX;
	f32 letterSpacing;
	f32 capX;
	f32 capWidth;
	f32 capHeight;
	f32 fontWidth;
	f32 fontHeight;
} kLayout = { 2.9f, 1.0f, 4.1f, 0.8f, 0.3f, 5.0f, 29.5f, 0.25f, 0.5f, 0.85f, 0.017f, 0.026f };

static Button g_buttons[] = {
	{ "A", HSD_PAD_A, { 0x00, 0xE0, 0x8C, 0xFF } },
	{ "B", HSD_PAD_B, { 0xFF, 0x40, 0x40, 0xFF } },
	{ "X", HSD_PAD_X, { 0xFF, 0xFF, 0xFF, 0xFF } },
	{ "Y", HSD_PAD_Y, { 0xFF, 0xFF, 0xFF, 0xFF } },
	{ "Z", HSD_PAD_Z, { 0x9C, 0x78, 0xFF, 0xFF } },
	{ "L", HSD_PAD_L, { 0xFF, 0xFF, 0xFF, 0xFF } },
	{ "R", HSD_PAD_R, { 0xFF, 0xFF, 0xFF, 0xFF } },
};

static GXColor g_idleColor = { 0x80, 0x80, 0x80, 0xFF };
static GXColor g_blockedLetter = { 0xFF, 0xFF, 0xFF, 0xFF };

// the quad tev multiplies the vertex color by itself so channels square
static GXColor g_blockedCap = { 0xE0, 0x20, 0x20, 0xC0 };

static const ShapeStyle kGateStyle = { { 0x00, 0x00, 0x00, 0x98 }, { 0xA0, 0xA0, 0xA0, 0xFF }, 1.0f, 0.0f };
static const ShapeStyle kLstickStyle = { { 0xFF, 0xFF, 0xFF, 0xFF }, { 0xFF, 0xFF, 0xFF, 0xFF }, 1.0f, 0.0f };
static const ShapeStyle kCstickStyle = { { 0xFF, 0xB0, 0x30, 0xFF }, { 0xFF, 0xB0, 0x30, 0xFF }, 1.0f, 0.0f };

static Slot g_slots[kHudPlayers];

static GXColor* letterColor(Button* button, HSD_Pad held, HSD_Pad blocked)
{
	if ((blocked & button->bit) != 0)
		return &g_blockedLetter;
	if ((held & button->bit) != 0)
		return &button->color;

	return &g_idleColor;
}

static void recolor(Slot* slot, HSD_Pad held, HSD_Pad blocked)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_buttons); i++)
		HSD_SisLib_803A74F0(slot->row.text, i, letterColor(&g_buttons[i], held, blocked));

	slot->shown = held;
	slot->shownBlocked = blocked;
}

// held shoulders are fine once free since shield comes out then
static void track(Slot* slot, Fighter* fighter, HSD_Pad held)
{
	HSD_Pad pressed = held & ~slot->prevHeld;

	if (!modFighterStateActable(fighter))
		slot->blocked |= pressed & ~modFighterStateBusyInputs(fighter);
	else
		slot->blocked &= ~(HSD_PAD_L | HSD_PAD_R);

	slot->blocked &= held;
	slot->prevHeld = held;
}

// fighter input folds z into a and zeroes deadzones so this reads the raw source
static HSD_Pad sample(Slot* slot, Fighter* fighter)
{
	HSD_Pad held;
	f32 left;
	f32 right;

	if (ftCo_IsCpuControlled(fighter))
	{
		held = ftCo_GetCpuButtons(fighter);
		slot->lstick.x = ftCo_GetCpuLStickX(fighter);
		slot->lstick.y = ftCo_GetCpuLStickY(fighter);
		slot->cstick.x = ftCo_GetCpuCStickX(fighter);
		slot->cstick.y = ftCo_GetCpuCStickY(fighter);
		left = ftCo_GetCpuLTrigger(fighter);
		right = ftCo_GetCpuRTrigger(fighter);
	}
	else
	{
		HSD_PadStatus* status = &HSD_PadGameStatus[fighter->pad_port];

		held = status->button;
		slot->lstick.x = status->nml_stickX;
		slot->lstick.y = status->nml_stickY;
		slot->cstick.x = status->nml_subStickX;
		slot->cstick.y = status->nml_subStickY;
		left = status->nml_analogL;
		right = status->nml_analogR;
	}

	if (left > p_ftCommonData->analog_shoulder_deadzone)
		held |= HSD_PAD_L;

	if (right > p_ftCommonData->analog_shoulder_deadzone)
		held |= HSD_PAD_R;

	return held;
}

static void drawStick(f32 x, f32 y, f32 gate, Vec2* stick, const ShapeStyle* style)
{
	f32 travel = (gate - kLayout.dot) / 2;

	modHudDrawDot(x, y, 0.5f * gate, &kGateStyle);
	modHudDrawDot(x + stick->x * travel, y + stick->y * travel, 0.5f * kLayout.dot, style);
}

static void drawCaps(Slot* slot, f32 x, f32 y)
{
	f32 cell = kLayout.letterSpacing * slot->row.text->font_size.x;
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_buttons); i++)
	{
		if ((slot->blocked & g_buttons[i].bit) != 0)
			modHudDrawRect(x + kLayout.lettersX + cell * i + kLayout.capX, y, kLayout.capWidth, kLayout.capHeight, &g_blockedCap);
	}
}

// one entry per letter so each can be colored on its own
static void createRow(Slot* slot)
{
	s32 i;

	modHudLineCreateSized(&slot->row, &g_idleColor, kLayout.fontWidth, kLayout.fontHeight);

	for (i = 1; i < ARRAY_SIZE(g_buttons); i++)
		HSD_SisLib_803A6B98(slot->row.text, i * kLayout.letterSpacing, 0.0f, g_buttons[i].label);

	HSD_SisLib_803A70A0(slot->row.text, 0, "%s", g_buttons[0].label);
	HSD_SisLib_803A70A0(slot->row.shadow, 0, "%s", kBlankRow);
	recolor(slot, 0, 0);
}

bool modInputDisplayOn(void) { return modDebugCfgValue(ModSettingInputDisplay) != ModInputOff; }

void modInputDisplayUpdate(s32 player)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterStateFind(player);
	HSD_Pad held;

	if (slot->row.text == NULL)
		return;

	slot->visible = fighter != NULL && modHudVisible(player);
	modHudLineShow(&slot->row, slot->visible);

	if (fighter == NULL)
		return;

	held = sample(slot, fighter);
	track(slot, fighter, held);

	if (held != slot->shown || slot->blocked != slot->shownBlocked)
		recolor(slot, held, slot->blocked);

	modHudLinePlace(&slot->row, modHudSlotX(player) + kLayout.lettersX, modHudInputY());
}

void modInputDisplayDraw(s32 player)
{
	Slot* slot = &g_slots[player];
	f32 x = modHudSlotX(player);
	f32 y = modHudInputY();

	if (!slot->visible)
		return;

	drawStick(x + kLayout.lstickX, y, kLayout.lstickGate, &slot->lstick, &kLstickStyle);
	drawStick(x + kLayout.cstickX, y, kLayout.cstickGate, &slot->cstick, &kCstickStyle);
	drawCaps(slot, x, y);
}

void modInputDisplayHide(void)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
	{
		if (g_slots[i].row.text != NULL)
		{
			modHudLineShow(&g_slots[i].row, false);
			g_slots[i].visible = false;
		}
	}
}

void modInputDisplayCreate(void)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
	{
		Slot* slot = &g_slots[i];

		slot->row.text = NULL;
		slot->row.shadow = NULL;
		slot->visible = false;
		slot->prevHeld = 0;
		slot->blocked = 0;

		if (modHudInMatch(i))
			createRow(slot);
	}
}

void modInputDisplayDestroy(void)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
		modHudLineFree(&g_slots[i].row);
}
