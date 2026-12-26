#include "hud.h"

#include <stdio.h>
#include <string.h>

#include "combo.h"
#include "debugcfg.h"
#include "fighterstate.h"
#include "framedata.h"
#include "inputdisplay.h"
#include "launch.h"
#include "ledgeinfo.h"
#include "tech.h"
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

// the first pass runs before the text gobjs so quads stay under letters
#define kDrawPass 0
#define kTextClass 9
#define kTextLink 0x12
#define kTextRenderPrio 0x13
#define kGobjClass 0xE
#define kGobjLink 0xF
#define kGxLink 11
#define kProcPrio 17
#define kVsPause 1
#define kStatusGap "  "

typedef struct Widget
{
	bool inSlot;
	bool (*on)(void);
	void (*create)(void);
	void (*destroy)(void);
	void (*update)(s32 player);
	bool (*status)(s32 player, char* str);
	void (*draw)(s32 player);
	void (*hide)(void);
} Widget;

typedef struct Slot
{
	HudLine tag;
	HudLine status;
	bool shown;
	bool actable;
} Slot;

// the hud camera of IfAll.usd sits at z 64 with a 41.5 degree view
#define kEyeZ 64.0f
#define kHalfFovTan 0.3793f

// in hud units of about ten pixels at 640 wide
static const struct
{
	f32 inputY;
	f32 statusY;
	f32 lampX;
	f32 lampRadius;
	f32 shadowX;
	f32 shadowY;
	f32 fontWidth;
	f32 fontHeight;
} kLayout = { 22.35f, 21.3f, 1.75f, 0.28f, 0.1f, -0.1f, 0.019f, 0.026f };

static const f32 kSlotsVs[kHudPlayers] = { -28.0f, -17.5f, 6.0f, 16.5f, -28.0f, 6.0f };
static const f32 kSlotsTraining[kHudPlayers] = { -8.5f, 1.5f, 11.5f, 21.5f, -8.5f, 11.5f };

static GXColor g_shadowColor = { 0x00, 0x00, 0x00, 0xFF };
static GXColor g_statusColor = { 0xF0, 0xF0, 0xF0, 0xFF };
static GXColor g_portColors[kHudPlayers] = {
	{ 0xFF, 0x50, 0x50, 0xFF },
	{ 0x60, 0x90, 0xFF, 0xFF },
	{ 0xFF, 0xD0, 0x40, 0xFF },
	{ 0x50, 0xE0, 0x60, 0xFF },
	{ 0xC0, 0xC0, 0xC0, 0xFF },
	{ 0xC0, 0xC0, 0xC0, 0xFF },
};

// status items show in this order
static const Widget kWidgets[] = {
	{ true, modInputDisplayOn, modInputDisplayCreate, modInputDisplayDestroy, modInputDisplayUpdate, NULL, modInputDisplayDraw, modInputDisplayHide },
	{ true, modFrameDataOn, modFrameDataCreate, NULL, modFrameDataUpdate, modFrameDataStatus, NULL, NULL },
	{ true, modTechOn, modTechCreate, NULL, modTechUpdate, modTechStatus, NULL, NULL },
	{ true, modLaunchOn, modLaunchCreate, NULL, modLaunchUpdate, modLaunchStatus, NULL, NULL },
	{ true, modLedgeInfoOn, modLedgeInfoCreate, NULL, modLedgeInfoUpdate, modLedgeInfoStatus, NULL, NULL },
	{ false, modComboOn, modComboCreate, modComboDestroy, modComboUpdate, NULL, NULL, modComboHide },
};

static const ShapeStyle kFreeLamp = { { 0x40, 0xE0, 0x40, 0xFF }, { 0x40, 0xE0, 0x40, 0xFF }, 1.0f, 0.8f };
static const ShapeStyle kBusyLamp = { { 0xFF, 0x50, 0x40, 0xFF }, { 0xFF, 0x50, 0x40, 0xFF }, 1.0f, 0.8f };

static HSD_GObj* g_gobj;
static s32 g_canvas;
static Slot g_slots[kHudPlayers];
static const f32* g_slotXs;

static f32 depth(void) { return ifAll_GetPlayerHUDPosition(0)->z; }

static HSD_Text* createText(GXColor* color, f32 fontWidth, f32 fontHeight, LabelAlign align)
{
	HSD_Text* text = modLabelCreateBlank(kLabelSpareFont, g_canvas, fontWidth, fontHeight);

	// alignment only applies to strings added after it is set
	text->default_alignment = align;
	HSD_SisLib_803A6B98(text, 0.0f, 0.0f, " ");
	HSD_SisLib_803A74F0(text, 0, color);
	text->hidden = true;
	return text;
}

// made first so the text renders over it
static void buildLine(HudLine* line, GXColor* color, f32 fontWidth, f32 fontHeight, LabelAlign align)
{
	line->shadow = createText(&g_shadowColor, fontWidth, fontHeight, align);
	line->text = createText(color, fontWidth, fontHeight, align);
	line->shown[0] = '\0';
}

static void createLine(HudLine* line, GXColor* color) { modHudLineCreateAligned(line, color, LabelAlignLeft); }

static void updateStatus(Slot* slot, s32 player)
{
	char line[kHudLineChars];
	char first[kHudLineChars];
	char second[kHudLineChars];
	s32 items = 0;
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kWidgets) && items < 2; i++)
	{
		if (kWidgets[i].status != NULL && kWidgets[i].on() && kWidgets[i].status(player, items == 0 ? first : second))
			items++;
	}

	if (items == 0)
	{
		modHudLineShow(&slot->status, false);
		return;
	}

	if (items == 1 || strlen(first) + strlen(kStatusGap) + strlen(second) >= kHudLineChars)
		sprintf(line, "%s", first);
	else
		sprintf(line, "%s%s%s", first, kStatusGap, second);

	modHudLinePlace(&slot->status, modHudSlotX(player), kLayout.statusY);
	modHudLineSet(&slot->status, line);
	modHudLineShow(&slot->status, true);
}

static void updateSlot(Slot* slot, s32 player)
{
	Fighter* fighter = modFighterStateFind(player);
	s32 i;

	// widgets also run for hidden players so their tracking stays current
	for (i = 0; i < ARRAY_SIZE(kWidgets); i++)
	{
		if (kWidgets[i].on())
			kWidgets[i].update(player);
	}

	if (slot->tag.text == NULL)
		return;

	slot->shown = fighter != NULL && modHudVisible(player);
	modHudLineShow(&slot->tag, slot->shown);
	if (!slot->shown)
	{
		modHudLineShow(&slot->status, false);
		return;
	}

	slot->actable = modFighterStateActable(fighter);
	modHudLinePlace(&slot->tag, modHudSlotX(player), kLayout.inputY);
	updateStatus(slot, player);
}

static void update(HSD_GObj* gobj)
{
	s32 i;

	for (i = 0; i < kHudPlayers; i++)
		updateSlot(&g_slots[i], i);
}

static void hide(void)
{
	s32 i;

	for (i = 0; i < kHudPlayers; i++)
	{
		if (g_slots[i].tag.text != NULL)
		{
			modHudLineShow(&g_slots[i].tag, false);
			modHudLineShow(&g_slots[i].status, false);
		}

		g_slots[i].shown = false;
	}

	for (i = 0; i < ARRAY_SIZE(kWidgets); i++)
	{
		if (kWidgets[i].hide != NULL && kWidgets[i].on())
			kWidgets[i].hide();
	}
}

// procs are frozen while paused so the draw callback owns hiding
static void draw(HSD_GObj* gobj, intptr_t pass)
{
	s32 i;
	s32 j;

	if (pass != kDrawPass)
		return;

	if (gm_GetDbPauseFlag(kVsPause))
	{
		hide();
		return;
	}

	for (i = 0; i < kHudPlayers; i++)
	{
		if (!g_slots[i].shown)
			continue;

		modHudDrawDot(modHudSlotX(i) + kLayout.lampX, kLayout.inputY, kLayout.lampRadius, g_slots[i].actable ? &kFreeLamp : &kBusyLamp);

		for (j = 0; j < ARRAY_SIZE(kWidgets); j++)
		{
			if (kWidgets[j].draw != NULL && kWidgets[j].on())
				kWidgets[j].draw(i);
		}
	}
}

static bool anyOn(bool inSlot)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kWidgets); i++)
	{
		if ((!inSlot || kWidgets[i].inSlot) && kWidgets[i].on())
			return true;
	}

	return false;
}

f32 modHudLineHeight(void) { return kLayout.fontHeight * kLabelGlyphHeight; }

f32 modHudBottom(void) { return -(kEyeZ - depth()) * kHalfFovTan; }

bool modHudInMatch(s32 player) { return Player_GetPlayerSlotType(player) != Gm_PKind_NA; }

bool modHudVisible(s32 player)
{
	IfDamageState* state = &ifStatus_GetHUDInfo()->players[player];

	return state->HUD_parent_entity != NULL && !state->flags.hide_all_digits && Player_GetEntity(player) != NULL && !gm_GetDbPauseFlag(kVsPause);
}

f32 modHudSlotX(s32 player) { return g_slotXs[player]; }

f32 modHudInputY(void) { return kLayout.inputY; }

void modHudLineCreateSized(HudLine* line, GXColor* color, f32 fontWidth, f32 fontHeight) { buildLine(line, color, fontWidth, fontHeight, LabelAlignLeft); }

void modHudLineCreateAligned(HudLine* line, GXColor* color, LabelAlign align) { buildLine(line, color, kLayout.fontWidth, kLayout.fontHeight, align); }

void modHudLineFree(HudLine* line)
{
	modLabelFree(&line->text);
	modLabelFree(&line->shadow);
}

void modHudLinePlace(HudLine* line, f32 x, f32 y)
{
	Vec3 pos;

	pos.x = x;
	pos.y = y;
	pos.z = depth();
	modLabelPlace(line->text, &pos);
	pos.x += kLayout.shadowX;
	pos.y += kLayout.shadowY;
	modLabelPlace(line->shadow, &pos);
}

void modHudLineSet(HudLine* line, const char* str)
{
	if (strcmp(line->shown, str) == 0)
		return;

	strncpy(line->shown, str, kHudLineChars - 1);
	line->shown[kHudLineChars - 1] = '\0';
	HSD_SisLib_803A70A0(line->text, 0, "%s", line->shown);
	HSD_SisLib_803A70A0(line->shadow, 0, "%s", line->shown);
}

void modHudLineShow(HudLine* line, bool shown)
{
	line->text->hidden = !shown;
	line->shadow->hidden = !shown;
}

// glyphs are scaled at draw time so this needs no text rebuild
void modHudLineScale(HudLine* line, f32 scale)
{
	line->text->font_size.x = kLayout.fontWidth * scale;
	line->text->font_size.y = kLayout.fontHeight * scale;
	line->shadow->font_size = line->text->font_size;
}

void modHudLineColor(HudLine* line, GXColor* color) { HSD_SisLib_803A74F0(line->text, 0, color); }

void modHudDrawDot(f32 x, f32 y, f32 radius, const ShapeStyle* style)
{
	Vec3 center;

	center.x = x;
	center.y = y;
	center.z = depth();
	modShapesBegin();
	modShapesCapsule(&center, &center, NULL, radius, style);
	modShapesEnd();
}

void modHudDrawRect(f32 x, f32 y, f32 width, f32 height, GXColor* color)
{
	Vec3 min;
	Vec3 max;

	min.x = x - width / 2;
	min.y = y - height / 2;
	min.z = depth();
	max.x = x + width / 2;
	max.y = y + height / 2;
	max.z = min.z;
	lbColl_80009DD4(&min, &max, color);
}

void modHudCreate(void)
{
	bool slots;
	s32 i;

	// the previous scene already freed what the widgets pointed at
	g_gobj = NULL;

	for (i = 0; i < kHudPlayers; i++)
	{
		g_slots[i].tag.text = NULL;
		g_slots[i].tag.shadow = NULL;
		g_slots[i].status.text = NULL;
		g_slots[i].status.shadow = NULL;
		g_slots[i].shown = false;
	}

	if (!modDebugCfgApplies())
		return;

	modDebugCfgReport();

	if (!anyOn(false))
		return;

	g_slotXs = modDebugCfgTraining() ? kSlotsTraining : kSlotsVs;
	g_canvas = HSD_SisLib_803A611C(kLabelSpareFont, ifAll_GetHUDGObj(), kTextClass, kTextLink, 0, kGxLink, 0, kTextRenderPrio);
	g_gobj = GObj_Create(kGobjClass, kGobjLink, 0);
	GObj_SetupGXLink(g_gobj, draw, kGxLink, 0);
	HSD_GObj_SetupProc(g_gobj, update, kProcPrio);

	slots = anyOn(true);
	for (i = 0; i < kHudPlayers && slots; i++)
	{
		char tag[kHudLineChars];

		if (!modHudInMatch(i))
			continue;

		createLine(&g_slots[i].tag, &g_portColors[i]);
		sprintf(tag, "P%d", i + 1);
		modHudLineSet(&g_slots[i].tag, tag);
		createLine(&g_slots[i].status, &g_statusColor);
	}

	for (i = 0; i < ARRAY_SIZE(kWidgets); i++)
	{
		if (kWidgets[i].on())
			kWidgets[i].create();
	}
}

void modHudDestroy(void)
{
	s32 i;

	if (g_gobj == NULL)
		return;

	HSD_GObjFree(g_gobj);
	g_gobj = NULL;

	for (i = 0; i < kHudPlayers; i++)
	{
		modHudLineFree(&g_slots[i].tag);
		modHudLineFree(&g_slots[i].status);
	}

	// a widget that was off this match holds nothing from this scene
	for (i = 0; i < ARRAY_SIZE(kWidgets); i++)
	{
		if (kWidgets[i].destroy != NULL && kWidgets[i].on())
			kWidgets[i].destroy();
	}
}
