#include "menu.h"

#include "config.h"
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/inlines.h>
#include <melee/mn/types.h>
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

#define kCount 9
#define kDeflicker 0xBD
#define kBadge 5

typedef enum Page
{
	PageScreen,
	PageTraining,
} Page;

typedef enum Focus
{
	FocusDeflicker,
	FocusEntry,
	FocusCount,
} Focus;

typedef struct Row
{
	const char* label;
	ModSetting setting;
	const char* const* values;
	const char* top;
	const char* bottom;
} Row;

static const char* const kHitbox[] = { "OFF", "ACTIVE", "ALWAYS" };
static const char* const kFrames[] = { "OFF", "BASIC", "FULL" };
static const char* const kToggle[] = { "OFF", "ON" };
static const char* const kLaunch[] = { "OFF", "PATH", "FULL" };
static const char* const kLedge[] = { "OFF", "ON", "BOXES" };

static const Row kRows[kCount] = {
	{ "Input Display", ModSettingInputs, kToggle, "Show buttons and sticks.", "Unusable presses turn red." },
	{ "Hitbox Display", ModSettingHitbox, kHitbox, "ACTIVE shows boxes in attacks.", "ALWAYS keeps body boxes on." },
	{ "Launch Display", ModSettingLaunch, kLaunch, "PATH shows where hits lead.", "FULL adds DI range and angles." },
	{ "Landing Display", ModSettingLanding, kToggle, "Show the path fighters fall.", "Outlines mark where they land." },
	{ "Frame Data", ModSettingFrames, kFrames, "Show moves and frame counts.", "FULL adds frame advantage." },
	{ "Tech Timing", ModSettingTech, kToggle, "Show L-cancel and tech timing.", "Misses show early or late." },
	{ "Ledge Info", ModSettingLedge, kLedge, "ON shows ledge timers.", "BOXES adds ledge grab range." },
	{ "Frame Step", ModSettingStep, kToggle, "Press Z in the Training menu.", "Z steps and START resumes." },
	{ "Combo Display", ModSettingCombo, kToggle, "Count the hits of each combo.", "The total damage stays shown." },
};

// joints of the sample preview that page two lists its rows over
static const s32 kJoints[] = { 1, 2, 3, 4 };

static const struct
{
	f32 offset;
	f32 entryX;
	f32 rowWidth;
	f32 rowHeight;
	f32 pageWidth;
	f32 pageHeight;
	f32 headingX;
	f32 headingY;
	f32 rowsX;
	f32 rowsY;
	f32 pitch;
	f32 gap;
	f32 descY;
} kLayout = { 3.5f, -164.0f, 0.024f, 0.032f, 0.032f, 0.042f, 2.0f, 6.8f, 2.0f, 5.0f, 1.35f, 14.0f, 8.0f };

static GXColor g_selected = { 0xFF, 0xFF, 0xFF, 0xFF };
static GXColor g_idle = { 0x80, 0x80, 0x80, 0xFF };
static GXColor g_on = { 0x30, 0xE0, 0x30, 0xFF };
static GXColor g_off = { 0xB4, 0xB4, 0xB4, 0xFF };
static GXColor g_heading = { 0xA0, 0xA0, 0xA0, 0xFF };

static Page g_page;
static s32 g_focus;
static HSD_Text* g_entry;
static HSD_Text* g_title;
static HSD_Text* g_rows[kCount];
static u32 g_flags[ARRAY_SIZE(kJoints)];

static void explain(Menu* menu)
{
	const Row* row;

	if (menu->text != NULL)
	{
		HSD_SisLib_803A5CC4(menu->text);
		menu->text = NULL;
	}

	if (g_page == PageScreen)
	{
		if (g_focus == FocusDeflicker)
			Menu_InitCenterText(menu, kDeflicker);
		else
			menu->text = modLabelDesc(kLayout.descY, "Choose what to show in battle.", "Learn timing and hitboxes.");

		return;
	}

	row = &kRows[g_focus];
	menu->text = modLabelDesc(kLayout.descY, row->top, row->bottom);
}

static HSD_JObj* joint(HSD_JObj* root, s32 i)
{
	HSD_JObj* jobj = NULL;

	lb_80011E24(root, &jobj, kJoints[i], -1);
	return jobj;
}

static void save(HSD_JObj* root)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kJoints); i++)
	{
		HSD_JObj* jobj = joint(root, i);

		if (jobj != NULL)
			g_flags[i] = jobj->flags;
	}
}

static void restore(HSD_JObj* root)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kJoints); i++)
	{
		HSD_JObj* jobj = joint(root, i);

		if (jobj != NULL)
			jobj->flags = g_flags[i];
	}
}

// the screen animations own these joints so this runs every frame
static void hide(HSD_JObj* root)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kJoints); i++)
	{
		HSD_JObj* jobj = joint(root, i);

		if (jobj != NULL)
			jobj->flags |= JOBJ_HIDDEN;
	}
}

static void open(Page page, Menu* menu, HSD_JObj* root)
{
	sfxMove();

	if (page == PageTraining)
		save(root);
	else
		restore(root);

	g_page = page;
	g_focus = page == PageTraining ? 0 : FocusEntry;
	modMenuFree();
	explain(menu);
}

static void move(u64 events, s32 count, Menu* menu)
{
	sfxMove();

	if ((events & MenuInput_Up) != 0)
		g_focus = (g_focus + count - 1) % count;
	else
		g_focus = (g_focus + 1) % count;

	modMenuFree();
	explain(menu);
}

static void step(s32 delta)
{
	const Row* row = &kRows[g_focus];
	s32 count = modConfigCount(row->setting);

	sfxMove();
	modConfigSet(row->setting, (modConfigValue(row->setting) + count + delta) % count);
	modLogInfo("%s set %s", row->label, row->values[modConfigValue(row->setting)]);
	modLabelFree(&g_rows[g_focus]);
}

static bool readScreen(u64 events, Menu* menu, HSD_JObj* root)
{
	if ((events & (MenuInput_Up | MenuInput_Down)) != 0)
	{
		move(events, FocusCount, menu);
		return true;
	}

	if (g_focus == FocusEntry && (events & MenuInput_AButton) != 0)
	{
		open(PageTraining, menu, root);
		return true;
	}

	return false;
}

static bool readTraining(u64 events, Menu* menu, HSD_JObj* root)
{
	if ((events & MenuInput_Back) != 0)
	{
		open(PageScreen, menu, root);
		return true;
	}

	if ((events & (MenuInput_Up | MenuInput_Down)) != 0)
		move(events, kCount, menu);
	else if ((events & MenuInput_Left) != 0)
		step(-1);
	else if ((events & (MenuInput_Right | MenuInput_AButton)) != 0)
		step(1);

	// page two swallows everything so deflicker cannot change behind it
	return true;
}

static HSD_Text* create(const Row* row, bool focused)
{
	u8 value = modConfigValue(row->setting);
	HSD_Text* text = modLabelCreate(row->label, kLayout.pageWidth, kLayout.pageHeight);

	HSD_SisLib_803A6B98(text, kLayout.gap / kLayout.pageWidth, 0.0f, row->values[value]);
	HSD_SisLib_803A74F0(text, 0, focused ? &g_selected : &g_idle);
	HSD_SisLib_803A74F0(text, 1, value != 0 ? &g_on : &g_off);
	return text;
}

static void updateTraining(HSD_JObj* root)
{
	Vec3 pos;
	s32 i;

	hide(root);

	if (g_title == NULL)
	{
		g_title = modLabelCreate("TRAINING DISPLAY", kLayout.rowWidth, kLayout.rowHeight);
		HSD_SisLib_803A74F0(g_title, 0, &g_heading);
	}

	pos.x = kLayout.headingX;
	pos.y = kLayout.headingY;
	pos.z = 0.0f;
	modLabelPlace(g_title, &pos);

	for (i = 0; i < kCount; i++)
	{
		if (g_rows[i] == NULL)
			g_rows[i] = create(&kRows[i], g_focus == i);

		pos.x = kLayout.rowsX;
		pos.y = kLayout.rowsY - kLayout.pitch * i;
		modLabelPlace(g_rows[i], &pos);
	}
}

static void updateScreen(HSD_JObj* root)
{
	HSD_JObj* badge;

	if (g_entry == NULL)
	{
		g_entry = modLabelCreate("Training Display", kLayout.rowWidth, kLayout.rowHeight);
		HSD_SisLib_803A74F0(g_entry, 0, g_focus == FocusEntry ? &g_selected : &g_idle);
	}

	lb_80011E24(root, &badge, kBadge, -1);
	modLabelFollow(g_entry, badge);
	g_entry->pos_x += kLayout.entryX * kLayout.rowWidth;
	g_entry->pos_y += kLayout.offset;
}

void modMenuFree(void)
{
	s32 i;

	modLabelFree(&g_entry);
	modLabelFree(&g_title);

	for (i = 0; i < kCount; i++)
		modLabelFree(&g_rows[i]);
}

// the previous screen already freed what these pointed at
void modMenuReset(void)
{
	s32 i;

	g_page = PageScreen;
	g_focus = FocusDeflicker;
	g_entry = NULL;
	g_title = NULL;

	for (i = 0; i < kCount; i++)
		g_rows[i] = NULL;
}

bool modMenuInput(u64 events, Menu* menu, HSD_JObj* root)
{
	if (g_page == PageTraining)
		return readTraining(events, menu, root);

	return readScreen(events, menu, root);
}

void modMenuUpdate(HSD_JObj* root)
{
	if (g_page == PageTraining)
		updateTraining(root);
	else
		updateScreen(root);
}
