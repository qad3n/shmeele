#include "stagepage.h"

#include "stagelist.h"
#include "stageprefs.h"
#include <dolphin/os.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/mn/inlines.h>
#include <melee/mn/types.h>
#include <mod/core/log.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/random.h>
#include <sysdolphin/baselib/tobj.h>

// mirrors StageListInfo in mnstagesel.c
typedef struct Slot
{
	/* +00 */ HSD_JObj* icon;
	/* +04 */ s32 cooldown;
	/* +08 */ u8 state;
	/* +09 */ u8 art;
	/* +0A */ u8 random;
	/* +0B */ u8 stkind;
	/* +0C */ f32 halfWidth;
	/* +10 */ f32 halfHeight;
	/* +14 */ f32 hoverX;
	/* +18 */ f32 hoverY;
} Slot;

typedef enum SlotState
{
	SlotStateHidden,
	SlotStateLocked,
	SlotStateOpen,
} SlotState;

#define kPageSlots 22
#define kStageSlots 29
#define kRandomSlot 29
#define kNoSlot 30

// display objects that carry the swapped art
#define kNameDObj 0
#define kIconDObj 1
#define kPageButton HSD_PAD_Z

// the vanilla picker takes one off every cooldown before it draws
#define kHoldOneDraw 2

static const char kVanillaName[] = "Melee";

// reading order with each front row before the row under it
static const u8 kOrder[kPageSlots] = { 0, 2, 4, 6, 8, 10, 1, 3, 5, 7, 9, 11, 12, 14, 16, 18, 20, 13, 15, 17, 19, 21 };

static Slot* g_slots;
static HSD_ImageDesc* g_icons[kPageSlots];
static u8 g_states[kRandomSlot];
static u32 g_hidden;
static u8 g_page;
static s32 g_first;
static s32 g_shown;

// drawn before the screen opens because force_stage_id is only s8
static s32 g_forced = kStageNone;

// last stage a random draw gave
static s32 g_last = kStageNone;

static s32 stageAt(s32 slot)
{
	s32 i;

	if (g_page == kStageVanillaPage)
		return kStageNone;

	for (i = 0; i < g_shown; i++)
	{
		if (kOrder[i] == slot)
			return g_first + i;
	}

	return kStageNone;
}

static HSD_TObj* findTObj(HSD_JObj* jobj, s32 index)
{
	HSD_DObj* dobj;

	if (jobj == NULL)
		return NULL;

	for (dobj = jobj->u.dobj; dobj != NULL && index > 0; index--)
		dobj = dobj->next;

	if (dobj == NULL || dobj->mobj == NULL)
		return NULL;

	return dobj->mobj->tobj;
}

static void setImage(HSD_TObj* tobj, HSD_ImageDesc* image)
{
	if (tobj != NULL && image != NULL)
		tobj->imagedesc = image;
}

static void setHidden(HSD_JObj* jobj, bool hidden)
{
	if (hidden)
		HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
	else
		HSD_JObjClearFlagsAll(jobj, JOBJ_HIDDEN);
}

// the vanilla slots keep their cursor boxes and only swap art and state
static void apply(void)
{
	s32 i;

	g_hidden = 0;

	for (i = 0; i < kRandomSlot; i++)
	{
		Slot* slot = &g_slots[i];

		g_states[i] = slot->state;

		if ((slot->icon->flags & JOBJ_HIDDEN) != 0)
			g_hidden |= 1U << i;

		slot->state = SlotStateHidden;
		setHidden(slot->icon, true);
	}

	for (i = 0; i < kPageSlots; i++)
	{
		Slot* slot = &g_slots[kOrder[i]];
		HSD_TObj* tobj = findTObj(slot->icon, kIconDObj);

		g_icons[i] = tobj != NULL ? tobj->imagedesc : NULL;

		if (i >= g_shown)
			continue;

		setImage(tobj, modStageListIcon(g_first + i));
		slot->state = SlotStateOpen;
		setHidden(slot->icon, false);
	}
}

// the scene frees its objects on exit so only the slot table goes back then
static void restore(bool objects)
{
	s32 i;

	for (i = 0; i < kRandomSlot; i++)
	{
		Slot* slot = &g_slots[i];

		slot->state = g_states[i];

		if (objects)
			setHidden(slot->icon, (g_hidden >> i) & 1);
	}

	for (i = 0; objects && i < kPageSlots; i++)
		setImage(findTObj(g_slots[kOrder[i]].icon, kIconDObj), g_icons[i]);
}

static void show(u8 page)
{
	if (g_page != kStageVanillaPage)
		restore(true);

	g_page = page;
	if (g_page != kStageVanillaPage)
	{
		g_shown = modStageListPage(kPageSlots, g_page - 1, &g_first);
		apply();
	}
}

static bool inDraw(s32 stage, s32 last) { return modStagePrefsInRandom(stage) && modStageListKind(stage) != last; }

static s32 countRandom(s32 last)
{
	s32 count = 0;
	s32 i;

	if (modStagePagePages() == 0)
		return 0;

	for (i = 0; i < modStageListCount(); i++)
	{
		if (inDraw(i, last))
			count++;
	}

	return count;
}

static s32 countVanilla(Slot* slots, s32 last)
{
	s32 count = 0;
	s32 i;

	for (i = 0; i < kStageSlots; i++)
	{
		if (slots[i].stkind != last && gm_80164330(slots[i].random))
			count++;
	}

	return count;
}

// makes no draw when no other mod stage is in random
static s32 draw(Slot* slots)
{
	s32 last = g_last;
	s32 mods = countRandom(last);
	s32 vanilla = countVanilla(slots, last);
	s32 pick;
	s32 i;

	// the last stage may repeat when it is the only one on
	if (mods + vanilla == 0)
	{
		last = kStageNone;
		mods = countRandom(last);
		vanilla = countVanilla(slots, last);
	}

	if (mods == 0)
		return kStageNone;

	pick = HSD_Randi(vanilla + mods) - vanilla;
	modLogDebug("random stage draw over %d vanilla and %d mod stages", vanilla, mods);

	for (i = 0; pick >= 0 && i < modStageListCount(); i++)
	{
		if (inDraw(i, last) && pick-- == 0)
		{
			modStagePageDrawn(modStageListKind(i));
			return i;
		}
	}

	return kStageNone;
}

void modStagePageDrawn(StKind kind)
{
	g_last = kind;
	modLogDebug("random stage draws kind %d", kind);
}

// refills an empty vanilla bag early so the last stage sits out its first draw
void modStagePageHoldLast(void* slots)
{
	Slot* table = slots;
	s32 i;

	for (i = 0; i < kStageSlots; i++)
	{
		if (table[i].cooldown >= 0 && gm_80164330(table[i].random))
			return;
	}

	for (i = 0; i < kStageSlots; i++)
		table[i].cooldown = table[i].stkind == g_last ? kHoldOneDraw : 0;
}

s32 modStagePagePages(void)
{
	u8 mode = gm_GetCurrentGameMode();

	if (!modVsRulesAppliesMatch(mode))
		return 0;

	return modStageListPages(kPageSlots);
}

u8 modStagePageCurrent(void) { return g_page; }

const char* modStagePageNextName(void)
{
	s32 first;

	if (g_page == modStagePagePages())
		return kVanillaName;

	modStageListPage(kPageSlots, g_page, &first);
	return modStageListPageName(first);
}

void modStagePageCreate(void* slots)
{
	g_slots = slots;
	g_page = kStageVanillaPage;
	modStageListLoad();
	modStageListLoadArt(modStagePagePages() != 0);
}

// clearing the hover reloads the name tag for the new page
void modStagePageThink(u32 trigger, bool busy, u8* hover)
{
	s32 pages = modStagePagePages();

	if (busy || pages == 0 || (trigger & kPageButton) == 0)
		return;

	show((g_page + 1) % (pages + 1));
	*hover = kNoSlot;
	sfxMove();
	modLogDebug("stage select page %d of %d", g_page, pages);
}

void modStagePageName(HSD_JObj* jobj, s32 slot)
{
	s32 stage = stageAt(slot);

	if (stage == kStageNone || jobj->child == NULL)
		return;

	setImage(findTObj(jobj->child->child, kNameDObj), modStageListBanner(stage));
}

StKind modStagePageKind(s32 slot)
{
	s32 stage;

	if (slot >= kStageSlots || g_slots[slot].state < SlotStateOpen)
		return kStageNone;

	stage = stageAt(slot);
	if (stage != kStageNone)
		return modStageListKind(stage);

	return g_slots[slot].stkind;
}

// mod stages have no preview model
u32 modStagePagePreview(u32 slot) { return g_page != kStageVanillaPage ? kNoSlot : slot; }

// the cursor lands on the drawn stage so the page has to show it
bool modStagePageRandom(u8* hover)
{
	s32 stage = draw(g_slots);

	if (stage == kStageNone)
	{
		show(kStageVanillaPage);
		return false;
	}

	show(modStageListPageOf(kPageSlots, stage) + 1);
	*hover = kOrder[stage - g_first];
	return true;
}

s32 modStagePageForceRandom(void* slots)
{
	Slot* table = slots;

	if (!modVsRulesAppliesMatch(gm_GetCurrentGameMode()))
		return kStageNone;

	modStageListLoad();
	g_forced = draw(table);
	if (g_forced == kStageNone)
		return kStageNone;

	return table[0].stkind;
}

void modStagePageClose(SSSData* sss, s32 hover)
{
	s32 stage = stageAt(hover);

	if (sss->start_game && stage != kStageNone)
	{
		sss->vs.start.rules.stkind = modStageListKind(stage);
		modLogInfo("stage select picks stage %d", stage);
	}

	if (sss->start_game && g_forced != kStageNone)
	{
		sss->vs.start.rules.stkind = modStageListKind(g_forced);
		modLogInfo("random stage picks stage %d", g_forced);
	}

	g_forced = kStageNone;

	if (g_page != kStageVanillaPage)
	{
		restore(false);
		g_page = kStageVanillaPage;
	}

	modStageListUnloadArt();
}
