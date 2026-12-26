#include "displaymenu.h"

#include "debugcfg.h"
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/inlines.h>
#include <melee/mn/types.h>
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

#define kRowCount 8
#define kDeflickerDesc 0xBD
#define kBadgeJoint 5

typedef enum MenuPage
{
	MenuPageScreen,
	MenuPageTraining,
} MenuPage;

typedef enum ScreenFocus
{
	ScreenFocusDeflicker,
	ScreenFocusEntry,
	ScreenFocusCount,
} ScreenFocus;

typedef struct Row
{
	const char* label;
	ModSetting setting;
	const char* const* values;
	const char* descTop;
	const char* descBottom;
} Row;

static const char* const kHitbox[] = { "OFF", "ACTIVE", "ALWAYS" };
static const char* const kFrameData[] = { "OFF", "BASIC", "FULL" };
static const char* const kOnOff[] = { "OFF", "ON" };
static const char* const kLaunch[] = { "OFF", "PATH", "FULL" };
static const char* const kLedge[] = { "OFF", "ON", "BOXES" };

static const Row kRows[kRowCount] = {
	{ "Input Display", ModSettingInputDisplay, kOnOff, "Show each player's buttons and sticks.", "A press that cannot be used turns red." },
	{ "Hitbox Display", ModSettingHitboxDisplay, kHitbox, "ACTIVE shows boxes while attacks are out.", "ALWAYS keeps body boxes on screen too." },
	{ "Launch Display", ModSettingLaunch, kLaunch, "PATH shows where a hit sends you with DI.", "FULL adds the DI range and launch angles." },
	{ "Frame Data", ModSettingFrameData, kFrameData, "Show actions, frame counts and timing.", "FULL adds frame advantage after hits." },
	{ "Tech Timing", ModSettingTech, kOnOff, "Show L-cancel, tech and SDI timing.", "Misses tell how early or late you were." },
	{ "Ledge Info", ModSettingLedgeInfo, kLedge, "ON shows ledge timers and intangible frames.", "BOXES adds collision diamonds and grab range." },
	{ "Frame Step", ModSettingFrameStep, kOnOff, "In Training, open the menu and press Z.", "Z steps one frame, START resumes." },
	{ "Combo Display", ModSettingCombo, kOnOff, "Show the attacks of each combo as they land.", "The finished combo stays with its damage." },
};

// joints of the sample preview that page two lists its rows over
static const s32 kPageJoints[] = { 1, 2, 3, 4 };

static const struct
{
	f32 entryOffset;
	f32 entryX;
	f32 rowFontWidth;
	f32 rowFontHeight;
	f32 pageFontWidth;
	f32 pageFontHeight;
	f32 headingX;
	f32 headingY;
	f32 rowsX;
	f32 rowsY;
	f32 rowPitch;
	f32 valueGap;
	f32 descY;
} kLayout = { 3.5f, -164.0f, 0.024f, 0.032f, 0.032f, 0.042f, 2.0f, 6.8f, 2.0f, 5.0f, 1.54f, 14.0f, 8.0f };

static GXColor g_selectedColor = { 0xFF, 0xFF, 0xFF, 0xFF };
static GXColor g_idleColor = { 0x80, 0x80, 0x80, 0xFF };
static GXColor g_onColor = { 0x30, 0xE0, 0x30, 0xFF };
static GXColor g_offColor = { 0xB4, 0xB4, 0xB4, 0xFF };
static GXColor g_headingColor = { 0xA0, 0xA0, 0xA0, 0xFF };

static MenuPage g_page;
static s32 g_focus;
static HSD_Text* g_entry;
static HSD_Text* g_title;
static HSD_Text* g_rows[kRowCount];
static u32 g_flags[ARRAY_SIZE(kPageJoints)];

static void showDesc(Menu* menu)
{
	const Row* row;

	if (menu->text != NULL)
	{
		HSD_SisLib_803A5CC4(menu->text);
		menu->text = NULL;
	}

	if (g_page == MenuPageScreen)
	{
		if (g_focus == ScreenFocusDeflicker)
			Menu_InitCenterText(menu, kDeflickerDesc);
		else
			menu->text = modLabelCreateDesc(kLayout.descY, "Choose what is shown in battle to help", "learn timing, hitboxes and inputs.");

		return;
	}

	row = &kRows[g_focus];
	menu->text = modLabelCreateDesc(kLayout.descY, row->descTop, row->descBottom);
}

static HSD_JObj* pageJoint(HSD_JObj* root, s32 i)
{
	HSD_JObj* jobj = NULL;

	lb_80011E24(root, &jobj, kPageJoints[i], -1);
	return jobj;
}

static void saveJoints(HSD_JObj* root)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kPageJoints); i++)
	{
		HSD_JObj* jobj = pageJoint(root, i);

		if (jobj != NULL)
			g_flags[i] = jobj->flags;
	}
}

static void restoreJoints(HSD_JObj* root)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kPageJoints); i++)
	{
		HSD_JObj* jobj = pageJoint(root, i);

		if (jobj != NULL)
			jobj->flags = g_flags[i];
	}
}

// the screen animations own these joints so this runs every frame
static void hideJoints(HSD_JObj* root)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kPageJoints); i++)
	{
		HSD_JObj* jobj = pageJoint(root, i);

		if (jobj != NULL)
			jobj->flags |= JOBJ_HIDDEN;
	}
}

static void openPage(MenuPage page, Menu* menu, HSD_JObj* root)
{
	sfxMove();

	if (page == MenuPageTraining)
		saveJoints(root);
	else
		restoreJoints(root);

	g_page = page;
	g_focus = page == MenuPageTraining ? 0 : ScreenFocusEntry;
	modDisplayMenuFree();
	showDesc(menu);
}

static void move(u64 events, s32 count, Menu* menu)
{
	sfxMove();

	if ((events & MenuInput_Up) != 0)
		g_focus = (g_focus + count - 1) % count;
	else
		g_focus = (g_focus + 1) % count;

	modDisplayMenuFree();
	showDesc(menu);
}

static void step(s32 delta)
{
	const Row* row = &kRows[g_focus];
	s32 count = modDebugCfgCount(row->setting);

	sfxMove();
	modDebugCfgSet(row->setting, (modDebugCfgValue(row->setting) + count + delta) % count);
	modLogInfo("%s set %s", row->label, row->values[modDebugCfgValue(row->setting)]);
	modLabelFree(&g_rows[g_focus]);
}

static bool readScreen(u64 events, Menu* menu, HSD_JObj* root)
{
	if ((events & (MenuInput_Up | MenuInput_Down)) != 0)
	{
		move(events, ScreenFocusCount, menu);
		return true;
	}

	if (g_focus == ScreenFocusEntry && (events & MenuInput_AButton) != 0)
	{
		openPage(MenuPageTraining, menu, root);
		return true;
	}

	return false;
}

static bool readTraining(u64 events, Menu* menu, HSD_JObj* root)
{
	if ((events & MenuInput_Back) != 0)
	{
		openPage(MenuPageScreen, menu, root);
		return true;
	}

	if ((events & (MenuInput_Up | MenuInput_Down)) != 0)
		move(events, kRowCount, menu);
	else if ((events & MenuInput_Left) != 0)
		step(-1);
	else if ((events & (MenuInput_Right | MenuInput_AButton)) != 0)
		step(1);

	// page two swallows everything so deflicker cannot change behind it
	return true;
}

static HSD_Text* createRow(const Row* row, bool focused)
{
	u8 value = modDebugCfgValue(row->setting);
	HSD_Text* text = modLabelCreate(row->label, kLayout.pageFontWidth, kLayout.pageFontHeight);

	HSD_SisLib_803A6B98(text, kLayout.valueGap / kLayout.pageFontWidth, 0.0f, row->values[value]);
	HSD_SisLib_803A74F0(text, 0, focused ? &g_selectedColor : &g_idleColor);
	HSD_SisLib_803A74F0(text, 1, value != 0 ? &g_onColor : &g_offColor);
	return text;
}

static void updateTraining(HSD_JObj* root)
{
	Vec3 pos;
	s32 i;

	hideJoints(root);

	if (g_title == NULL)
	{
		g_title = modLabelCreate("TRAINING DISPLAY", kLayout.rowFontWidth, kLayout.rowFontHeight);
		HSD_SisLib_803A74F0(g_title, 0, &g_headingColor);
	}

	pos.x = kLayout.headingX;
	pos.y = kLayout.headingY;
	pos.z = 0.0f;
	modLabelPlace(g_title, &pos);

	for (i = 0; i < kRowCount; i++)
	{
		if (g_rows[i] == NULL)
			g_rows[i] = createRow(&kRows[i], g_focus == i);

		pos.x = kLayout.rowsX;
		pos.y = kLayout.rowsY - kLayout.rowPitch * i;
		modLabelPlace(g_rows[i], &pos);
	}
}

static void updateScreen(HSD_JObj* root)
{
	HSD_JObj* badge;

	if (g_entry == NULL)
	{
		g_entry = modLabelCreate("Training Display", kLayout.rowFontWidth, kLayout.rowFontHeight);
		HSD_SisLib_803A74F0(g_entry, 0, g_focus == ScreenFocusEntry ? &g_selectedColor : &g_idleColor);
	}

	lb_80011E24(root, &badge, kBadgeJoint, -1);
	modLabelFollow(g_entry, badge);
	g_entry->pos_x += kLayout.entryX * kLayout.rowFontWidth;
	g_entry->pos_y += kLayout.entryOffset;
}

void modDisplayMenuFree(void)
{
	s32 i;

	modLabelFree(&g_entry);
	modLabelFree(&g_title);

	for (i = 0; i < kRowCount; i++)
		modLabelFree(&g_rows[i]);
}

// the previous screen already freed what these pointed at
void modDisplayMenuReset(void)
{
	s32 i;

	g_page = MenuPageScreen;
	g_focus = ScreenFocusDeflicker;
	g_entry = NULL;
	g_title = NULL;

	for (i = 0; i < kRowCount; i++)
		g_rows[i] = NULL;
}

bool modDisplayMenuInput(u64 events, Menu* menu, HSD_JObj* root)
{
	if (g_page == MenuPageTraining)
		return readTraining(events, menu, root);

	return readScreen(events, menu, root);
}

void modDisplayMenuUpdate(HSD_JObj* root)
{
	if (g_page == MenuPageTraining)
		updateTraining(root);
	else
		updateScreen(root);
}
