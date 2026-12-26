#include "hud.h"

#include <stdio.h>
#include <string.h>

#include "combo.h"
#include "config.h"
#include "fighter.h"
#include "frames.h"
#include "inputs.h"
#include "landing.h"
#include "launch.h"
#include "ledge.h"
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
#define kPass 0
#define kTextClass 9
#define kTextLink 0x12
#define kTextPrio 0x13
#define kClass 0xE
#define kLink 0xF
#define kGxLink 11
#define kPrio 17
#define kPause 1
#define kGap "  "

typedef struct Widget
{
	bool slotted;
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
#define kEye 64.0f
#define kView 0.3793f

// in hud units of about ten pixels at 640 wide
static const struct
{
	f32 input;
	f32 status;
	f32 lamp;
	f32 radius;
	f32 shadowX;
	f32 shadowY;
	f32 width;
	f32 height;
} kLayout = { 22.35f, 21.3f, 1.75f, 0.28f, 0.1f, -0.1f, 0.019f, 0.026f };

static const f32 kVersus[kHudPlayers] = { -28.0f, -17.5f, 6.0f, 16.5f, -28.0f, 6.0f };
static const f32 kTraining[kHudPlayers] = { -8.5f, 1.5f, 11.5f, 21.5f, -8.5f, 11.5f };

static GXColor g_shadow = { 0x00, 0x00, 0x00, 0xFF };
static GXColor g_status = { 0xF0, 0xF0, 0xF0, 0xFF };
static GXColor g_ports[kHudPlayers] = {
	{ 0xFF, 0x50, 0x50, 0xFF },
	{ 0x60, 0x90, 0xFF, 0xFF },
	{ 0xFF, 0xD0, 0x40, 0xFF },
	{ 0x50, 0xE0, 0x60, 0xFF },
	{ 0xC0, 0xC0, 0xC0, 0xFF },
	{ 0xC0, 0xC0, 0xC0, 0xFF },
};

// status items show in this order
static const Widget kWidgets[] = {
	{ true, modInputsOn, modInputsCreate, modInputsDestroy, modInputsUpdate, NULL, modInputsDraw, modInputsHide },
	{ true, modFramesOn, modFramesCreate, NULL, modFramesUpdate, modFramesStatus, NULL, NULL },
	{ true, modTechOn, modTechCreate, NULL, modTechUpdate, modTechStatus, NULL, NULL },
	{ true, modLaunchOn, modLaunchCreate, NULL, modLaunchUpdate, modLaunchStatus, NULL, NULL },
	{ true, modLedgeOn, modLedgeCreate, NULL, modLedgeUpdate, modLedgeStatus, NULL, NULL },
	{ false, modLandingOn, modLandingCreate, NULL, modLandingUpdate, NULL, NULL, NULL },
	{ false, modComboOn, modComboCreate, modComboDestroy, modComboUpdate, NULL, NULL, modComboHide },
};

static const ShapeStyle kFree = { { 0x40, 0xE0, 0x40, 0xFF }, { 0x40, 0xE0, 0x40, 0xFF }, 1.0f, 0.8f };
static const ShapeStyle kBusy = { { 0xFF, 0x50, 0x40, 0xFF }, { 0xFF, 0x50, 0x40, 0xFF }, 1.0f, 0.8f };

static HSD_GObj* g_gobj;
static s32 g_canvas;
static Slot g_slots[kHudPlayers];
static const f32* g_columns;

static f32 depth(void) { return ifAll_GetPlayerHUDPosition(0)->z; }

static HSD_Text* create(GXColor* color, f32 width, f32 height, LabelAlign align)
{
	HSD_Text* text = modLabelBlank(kLabelSpare, g_canvas, width, height);

	// alignment only applies to strings added after it is set
	text->default_alignment = align;
	HSD_SisLib_803A6B98(text, 0.0f, 0.0f, " ");
	HSD_SisLib_803A74F0(text, 0, color);
	text->hidden = true;
	return text;
}

// made first so the text renders over it
static void build(HudLine* line, GXColor* color, f32 width, f32 height, LabelAlign align)
{
	line->shadow = create(&g_shadow, width, height, align);
	line->text = create(color, width, height, align);
	line->shown[0] = '\0';
}

static void add(HudLine* line, GXColor* color) { modHudAdd(line, color, LabelAlignLeft); }

static void updateStatus(Slot* slot, s32 player)
{
	char line[kHudChars];
	char first[kHudChars];
	char second[kHudChars];
	s32 items = 0;
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kWidgets) && items < 2; i++)
	{
		if (kWidgets[i].status != NULL && kWidgets[i].on() && kWidgets[i].status(player, items == 0 ? first : second))
			items++;
	}

	if (items == 0)
	{
		modHudShow(&slot->status, false);
		return;
	}

	if (items == 1 || strlen(first) + strlen(kGap) + strlen(second) >= kHudChars)
		sprintf(line, "%s", first);
	else
		sprintf(line, "%s%s%s", first, kGap, second);

	modHudPlace(&slot->status, modHudX(player), kLayout.status);
	modHudWrite(&slot->status, line);
	modHudShow(&slot->status, true);
}

static void updateSlot(Slot* slot, s32 player)
{
	Fighter* fighter = modFighterFind(player);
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
	modHudShow(&slot->tag, slot->shown);
	if (!slot->shown)
	{
		modHudShow(&slot->status, false);
		return;
	}

	slot->actable = modFighterActable(fighter);
	modHudPlace(&slot->tag, modHudX(player), kLayout.input);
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
			modHudShow(&g_slots[i].tag, false);
			modHudShow(&g_slots[i].status, false);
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

	if (pass != kPass)
		return;

	if (gm_GetDbPauseFlag(kPause))
	{
		hide();
		return;
	}

	for (i = 0; i < kHudPlayers; i++)
	{
		if (!g_slots[i].shown)
			continue;

		modHudDot(modHudX(i) + kLayout.lamp, kLayout.input, kLayout.radius, g_slots[i].actable ? &kFree : &kBusy);

		for (j = 0; j < ARRAY_SIZE(kWidgets); j++)
		{
			if (kWidgets[j].draw != NULL && kWidgets[j].on())
				kWidgets[j].draw(i);
		}
	}
}

static bool enabled(bool slotted)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kWidgets); i++)
	{
		if ((!slotted || kWidgets[i].slotted) && kWidgets[i].on())
			return true;
	}

	return false;
}

f32 modHudHeight(void) { return kLayout.height * kLabelGlyph; }

f32 modHudBottom(void) { return -(kEye - depth()) * kView; }

bool modHudPlaying(s32 player) { return Player_GetPlayerSlotType(player) != Gm_PKind_NA; }

bool modHudVisible(s32 player)
{
	IfDamageState* state = &ifStatus_GetHUDInfo()->players[player];

	return state->HUD_parent_entity != NULL && !state->flags.hide_all_digits && Player_GetEntity(player) != NULL && !gm_GetDbPauseFlag(kPause);
}

f32 modHudX(s32 player) { return g_columns[player]; }

f32 modHudY(void) { return kLayout.input; }

void modHudAddSized(HudLine* line, GXColor* color, f32 width, f32 height) { build(line, color, width, height, LabelAlignLeft); }

void modHudAdd(HudLine* line, GXColor* color, LabelAlign align) { build(line, color, kLayout.width, kLayout.height, align); }

void modHudFree(HudLine* line)
{
	modLabelFree(&line->text);
	modLabelFree(&line->shadow);
}

void modHudPlace(HudLine* line, f32 x, f32 y)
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

void modHudWrite(HudLine* line, const char* str)
{
	if (strcmp(line->shown, str) == 0)
		return;

	strncpy(line->shown, str, kHudChars - 1);
	line->shown[kHudChars - 1] = '\0';
	HSD_SisLib_803A70A0(line->text, 0, "%s", line->shown);
	HSD_SisLib_803A70A0(line->shadow, 0, "%s", line->shown);
}

void modHudShow(HudLine* line, bool shown)
{
	line->text->hidden = !shown;
	line->shadow->hidden = !shown;
}

// glyphs are scaled at draw time so this needs no text rebuild
void modHudScale(HudLine* line, f32 scale)
{
	line->text->font_size.x = kLayout.width * scale;
	line->text->font_size.y = kLayout.height * scale;
	line->shadow->font_size = line->text->font_size;
}

void modHudColor(HudLine* line, GXColor* color) { HSD_SisLib_803A74F0(line->text, 0, color); }

void modHudDot(f32 x, f32 y, f32 radius, const ShapeStyle* style)
{
	Vec3 center;

	center.x = x;
	center.y = y;
	center.z = depth();
	modShapesBegin();
	modShapesCapsule(&center, &center, NULL, radius, style);
	modShapesEnd();
}

void modHudRect(f32 x, f32 y, f32 width, f32 height, GXColor* color)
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

	if (!modConfigApplies())
		return;

	modConfigReport();

	if (!enabled(false))
		return;

	g_columns = modConfigTraining() ? kTraining : kVersus;
	g_canvas = HSD_SisLib_803A611C(kLabelSpare, ifAll_GetHUDGObj(), kTextClass, kTextLink, 0, kGxLink, 0, kTextPrio);
	g_gobj = GObj_Create(kClass, kLink, 0);
	GObj_SetupGXLink(g_gobj, draw, kGxLink, 0);
	HSD_GObj_SetupProc(g_gobj, update, kPrio);

	slots = enabled(true);
	for (i = 0; i < kHudPlayers && slots; i++)
	{
		char tag[kHudChars];

		if (!modHudPlaying(i))
			continue;

		add(&g_slots[i].tag, &g_ports[i]);
		sprintf(tag, "P%d", i + 1);
		modHudWrite(&g_slots[i].tag, tag);
		add(&g_slots[i].status, &g_status);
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
		modHudFree(&g_slots[i].tag);
		modHudFree(&g_slots[i].status);
	}

	// a widget that was off this match holds nothing from this scene
	for (i = 0; i < ARRAY_SIZE(kWidgets); i++)
	{
		if (kWidgets[i].destroy != NULL && kWidgets[i].on())
			kWidgets[i].destroy();
	}
}
