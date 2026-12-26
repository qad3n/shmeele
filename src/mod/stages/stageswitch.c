#include "stageswitch.h"

#include "stagelist.h"
#include "stageprefs.h"
#include <melee/gm/gm_1601.h>
#include <melee/lb/lb_00B0.h>
#include <melee/mn/inlines.h>
#include <melee/mn/mnmain.h>
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <mod/rules/hazardlist.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

#define kRows 29
#define kColumnRows 15
#define kLeftColumn 3
#define kRightColumn 5
#define kToggleJoint 2
#define kHoverJoint 3
#define kNoRow (-1)
// the vanilla names carry this scale inside their own text data
#define kNameScale (138.0f / 256.0f)
#define kInputLeft (1 << 2)
#define kInputRight (1 << 3)

// mirrors MnStageSwData in mnstagesw.c
typedef struct Data
{
	/* +00 */ u8 menu;
	/* +01 */ u8 hover;
	/* +02 */ u8 states[kRows];
	/* +1F */ u8 state;
	/* +20 */ HSD_JObj* joints[6];
	/* +38 */ u8 pad[8];
	/* +40 */ HSD_Text* texts[kRows];
} Data;

static u8 g_page;
static s32 g_first;
static s32 g_shown;
static const u8* g_order;
static HSD_Text* g_texts[kRows];

static s32 countPages(void) { return modStageListPages(kRows); }

static void turn(u8 page)
{
	g_page = page;
	g_shown = 0;

	if (page != kStageVanillaPage)
		g_shown = modStageListPage(kRows, page - 1, &g_first);
}

static s32 findRow(u8 index)
{
	s32 row;

	for (row = 0; row < kRows; row++)
	{
		if (g_order[row] == index)
			return row;
	}

	return kNoRow;
}

static s32 stageAt(s32 row)
{
	if (row >= g_shown)
		return modStageListCount();

	return g_first + row;
}

static bool selectable(s32 row) { return modHazardListSelectable(modStageSwitchKind(g_order[row])); }

static s32 countSelectable(void)
{
	s32 count = 0;
	s32 row;

	for (row = 0; row < kRows; row++)
	{
		if (selectable(row))
			count++;
	}

	return count;
}

static HSD_JObj* rowJoint(Data* data, s32 row)
{
	HSD_JObj* jobj;
	s32 first;
	s32 i;

	if (row < kColumnRows)
	{
		jobj = HSD_JObjGetChild(data->joints[kLeftColumn]);
		first = 0;
	}
	else
	{
		jobj = HSD_JObjGetChild(data->joints[kRightColumn]);
		first = kColumnRows;
	}

	for (i = first; i < row; i++)
		jobj = HSD_JObjGetNext(jobj);

	return jobj;
}

static void freeTexts(void)
{
	s32 row;

	for (row = 0; row < kRows; row++)
		modLabelFree(&g_texts[row]);
}

static HSD_Text* copyText(HSD_Text* vanilla, const char* name)
{
	HSD_Text* text = modLabelCreateBlank(kLabelMenuFont, mn_804D6BB5, vanilla->font_size.x, vanilla->font_size.y);

	text->pos_x = vanilla->pos_x;
	text->pos_y = vanilla->pos_y;
	text->pos_z = vanilla->pos_z;
	text->box_size_x = vanilla->box_size_x;
	text->box_size_y = vanilla->box_size_y;
	text->default_alignment = vanilla->default_alignment;
	text->default_fitting = vanilla->default_fitting;
	text->text_color = vanilla->text_color;
	text->x34.x = kNameScale;
	text->x34.y = kNameScale;

	// the line height is measured before the line sets its own scale
	text->x80 = text->x34;

	// a right aligned line ends at its own x origin and not the box end
	HSD_SisLib_803A6B98(text, vanilla->box_size_x, 0.0f, "%s", name);
	return text;
}

static void showNames(Data* data)
{
	bool modded = g_page != kStageVanillaPage;
	s32 row;

	freeTexts();

	for (row = 0; row < kRows; row++)
	{
		s32 stage;

		data->texts[row]->hidden = modded;
		stage = stageAt(row);
		if (!modded || stage >= modStageListCount())
			continue;

		g_texts[row] = copyText(data->texts[row], modStageListName(stage));

		if (!selectable(row))
			modHazardListDim(g_texts[row]);
	}
}

// toggles have to reach the save before the page changes
static void save(Data* data)
{
	s32 row;

	for (row = 0; row < kRows; row++)
	{
		if (selectable(row))
			modHazardListSetStage(g_order[row], data->states[row]);
	}
}

static void showRows(Data* data, s32 hover)
{
	s32 row;

	for (row = 0; row < kRows; row++)
	{
		HSD_JObj* jobj = rowJoint(data, row);
		HSD_JObj* part;

		data->states[row] = 0;

		if (!selectable(row))
		{
			HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
			continue;
		}

		data->states[row] = modHazardListStageOn(g_order[row]) != 0;
		HSD_JObjClearFlagsAll(jobj, JOBJ_HIDDEN);
		lb_80011E24(jobj, &part, kToggleJoint, -1);
		HSD_JObjReqAnimAll(part, data->states[row]);
		HSD_JObjAnimAll(part);

		if (row != hover)
		{
			lb_80011E24(jobj, &part, kHoverJoint, -1);
			HSD_JObjSetFlagsAll(part, JOBJ_HIDDEN);
		}
	}
}

static s32 nearest(s32 row)
{
	s32 step;

	for (step = 0; step < kRows; step++)
	{
		if (row - step >= 0 && selectable(row - step))
			return row - step;
		if (row + step < kRows && selectable(row + step))
			return row + step;
	}

	return kNoRow;
}

// pages with nothing to toggle are skipped so the cursor always lands
static s32 next(s32 step)
{
	s32 pages = countPages() + 1;
	u8 page = g_page;
	s32 i;

	for (i = 1; i < pages; i++)
	{
		turn((page + step * i + pages) % pages);

		if (countSelectable() != 0)
			return g_page;
	}

	turn(page);
	return page;
}

void modStageSwitchOpen(void)
{
	s32 row;

	modStageListLoad();
	turn(kStageVanillaPage);

	for (row = 0; row < kRows; row++)
		g_texts[row] = NULL;
}

bool modStageSwitchFlip(void* data, u32 buttons, const u8* order)
{
	Data* menu = data;
	u8 hover = mn_804A04F0.hovered_selection;
	u8 page = g_page;
	s32 row;
	s32 step;

	if ((buttons & kInputRight) != 0 && hover >= kColumnRows)
	{
		step = 1;
		row = hover - kColumnRows;
	}
	else if ((buttons & kInputLeft) != 0 && hover < kColumnRows)
	{
		step = -1;
		row = hover + kColumnRows < kRows ? hover + kColumnRows : kRows - 1;
	}
	else
		return false;

	if (countPages() == 0)
		return false;

	g_order = order;
	save(menu);

	if (next(step) == page)
		return false;

	row = nearest(row);
	showRows(menu, row);
	showNames(menu);
	mn_804A04F0.hovered_selection = row;
	mn_804A04F0.confirmed_selection = menu->states[row];
	sfxMove();
	modLogDebug("stage switch page %d of %d", g_page, countPages());
	return true;
}

void modStageSwitchClose(void)
{
	freeTexts();
	turn(kStageVanillaPage);
}

u16 modStageSwitchKind(u8 index)
{
	if (g_page == kStageVanillaPage)
		return gm_801641CC(index);

	return modStageListKind(stageAt(findRow(index)));
}

bool modStageSwitchModPage(void) { return g_page != kStageVanillaPage; }

// in the hazards list only stages that keep their base hazards toggle
bool modStageSwitchSelectable(u16 kind, bool hazards)
{
	const StageRow* row = modStageListFind(kind);

	return row != NULL && (!hazards || (row->flags & kStageHazards) != 0);
}

bool modStageSwitchOn(u8 index, bool hazards)
{
	s32 stage = modStageListIndex(modStageSwitchKind(index));

	if (stage < 0)
		return false;

	return hazards ? modStagePrefsHazards(stage) : modStagePrefsInRandom(stage);
}

void modStageSwitchSetOn(u8 index, bool hazards, u8 on)
{
	s32 stage = modStageListIndex(modStageSwitchKind(index));

	if (stage < 0)
		return;

	if (hazards)
		modStagePrefsSetHazards(stage, on);
	else
		modStagePrefsSetRandom(stage, on);
}
