#include "music.h"

#include <stdio.h>
#include <string.h>

#include "loader.h"
#include "page.h"
#include "stages.h"
#include <dolphin/pad.h>
#include <melee/gm/gm_1A36.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/mn/inlines.h>
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <mod/core/versus.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/sislib.h>

#define kNone (-1)
#define kOpen HSD_PAD_X
// the merged repeat state of every port
#define kMerged 4
#define kRows 10
#define kOwn 8
#define kEntries 136
#define kName 32

typedef enum Part
{
	PartDim,
	PartBack,
	PartTop,
	PartBottom,
	PartLeft,
	PartRight,
	PartRule,
	PartTitle,
	PartCount,
} Part;

typedef enum Hint
{
	HintPage,
	HintMusic,
	HintCount,
} Hint;

// the stage select camera draws gx link 4 and this prio puts the text after every model
static const struct
{
	u16 textClass;
	u8 textLink;
	u8 textPrio;
	u8 gxLink;
	u8 gxPrio;
} kCanvas = { 7, 8, 0x80, 4, 0xFF };

typedef struct Font
{
	f32 width;
	f32 height;
} Font;

// in world units at z 0 where the camera shows 57 by 47 on a 4 by 3 screen
static const struct
{
	f32 width;
	f32 header;
	f32 pitch;
	f32 footer;
	f32 frame;
	f32 pad;
	f32 rule;
	f32 dimWidth;
	f32 dimHeight;
	Font row;
	Font title;
	Font hint;
	f32 hintRight;
	f32 hintBottom;
	f32 hintPitch;
	f32 hintWidth;
} kLayout = { 30.0f, 3.4f, 2.2f, 1.0f, 0.15f, 0.8f, 0.08f, 96.0f, 52.0f, { 0.045f, 0.05f }, { 0.052f, 0.058f }, { 0.036f, 0.04f }, 1.3f, -17.8f, 1.6f, 16.0f };

// names as the Sound Test spells them in alphabetical order
typedef struct Song
{
	s8 bgm;
	const char* name;
} Song;

static const Song kSongs[] = {
	{ 0x02, "Balloon Fight" },
	{ 0x3F, "Battle Theme" },
	{ 0x51, "Battlefield" },
	{ 0x03, "Big Blue" },
	{ 0x61, "Brinstar" },
	{ 0x33, "Brinstar Depths" },
	{ 0x06, "Corneria" },
	{ 0x07, "Dr. Mario" },
	{ 0x3A, "Dream Land N64" },
	{ 0x1F, "EarthBound" },
	{ 0x4E, "Final Destination" },
	{ 0x01, "Fire Emblem" },
	{ 0x1E, "Flat Zone" },
	{ 0x31, "Fountain of Dreams" },
	{ 0x22, "Great Bay" },
	{ 0x23, "Green Greens" },
	{ 0x28, "Icicle Mountain" },
	{ 0x32, "Jungle Japes" },
	{ 0x21, "Kongo Jungle" },
	{ 0x39, "Kongo Jungle N64" },
	{ 0x37, "Mach Rider" },
	{ 0x3C, "Mother" },
	{ 0x3D, "Mother 2" },
	{ 0x26, "Multi-Man Melee 1" },
	{ 0x27, "Multi-Man Melee 2" },
	{ 0x29, "Mushroom Kingdom" },
	{ 0x2B, "Mushroom Kingdom II" },
	{ 0x38, "Mute City" },
	{ 0x41, "Poke Floats" },
	{ 0x40, "Pokemon Stadium" },
	{ 0x04, "Princess Peach's Castle" },
	{ 0x42, "Rainbow Cruise" },
	{ 0x4A, "Saria's Theme" },
	{ 0x4D, "Super Mario Bros. 3" },
	{ 0x4B, "Temple" },
	{ 0x54, "Venom" },
	{ 0x5F, "Yoshi's Island" },
	{ 0x3B, "Yoshi's Island N64" },
	{ 0x60, "Yoshi's Story" },
};

// songs of each stage's grGroundParam row
typedef struct Stage
{
	u8 kind;
	s8 main;
	s8 alt;
} Stage;

static const Stage kStages[] = {
	{ St_Kind_Izumi, 0x31, kStageSilent },
	{ St_Kind_PStadium, 0x40, 0x3F },
	{ St_Kind_Castle, 0x04, kStageSilent },
	{ St_Kind_Kongo, 0x21, kStageSilent },
	{ St_Kind_Zebes, 0x61, kStageSilent },
	{ St_Kind_Corneria, 0x06, kStageSilent },
	{ St_Kind_Story, 0x60, kStageSilent },
	{ St_Kind_Onett, 0x3C, 0x3D },
	{ St_Kind_MuteCity, 0x38, kStageSilent },
	{ St_Kind_RCruise, 0x42, kStageSilent },
	{ St_Kind_Garden, 0x32, kStageSilent },
	{ St_Kind_GreatBay, 0x22, 0x4A },
	{ St_Kind_Shrine, 0x4B, 0x01 },
	{ St_Kind_Kraid, 0x33, kStageSilent },
	{ St_Kind_Yoster, 0x5F, 0x4D },
	{ St_Kind_Greens, 0x23, kStageSilent },
	{ St_Kind_Fourside, 0x1F, kStageSilent },
	{ St_Kind_Inishie1, 0x29, 0x07 },
	{ St_Kind_Inishie2, 0x2B, 0x07 },
	{ St_Kind_Venom, 0x54, kStageSilent },
	{ St_Kind_Pura, 0x41, kStageSilent },
	{ St_Kind_BigBlue, 0x03, 0x37 },
	{ St_Kind_Icemt, 0x28, 0x02 },
	{ St_Kind_Flatzone, 0x1E, kStageSilent },
	{ St_Kind_OldPupupu, 0x3A, kStageSilent },
	{ St_Kind_OldYoshi, 0x3B, kStageSilent },
	{ St_Kind_OldKongo, 0x39, kStageSilent },
	{ St_Kind_Battle, 0x51, 0x26 },
	{ St_Kind_Last, 0x4E, 0x27 },
};

// a track of a mod stage when bgm is kStageSilent
typedef struct Entry
{
	s8 bgm;
	s8 stage;
	u8 track;
} Entry;

static GXColor g_dim = { 0x00, 0x00, 0x00, 0x90 };
static GXColor g_back = { 0x00, 0x00, 0x00, 0xE0 };
static GXColor g_frame = { 0xCC, 0xCC, 0xCC, 0xFF };
static GXColor g_rule = { 0x80, 0x80, 0x80, 0xFF };
static GXColor g_highlight = { 0xFF, 0xFF, 0xFF, 0x38 };
static GXColor g_selected = { 0xFF, 0xFF, 0xFF, 0xFF };
static GXColor g_idle = { 0xA0, 0xA0, 0xA0, 0xFF };
static GXColor g_hint = { 0xB4, 0xB4, 0xB4, 0xFF };

static const char* const kHints[HintCount] = {
	"Z  %s",
	"X  Music",
};

// the songs of the hovered stage come first
static Entry g_list[kEntries];
static s32 g_count;
static s32 g_own;
static s32 g_cursor;
static s32 g_scroll;

static s32 g_canvas = kNone;
static HSD_Text* g_parts[PartCount];
static HSD_Text* g_rows[kRows];
static HSD_Text* g_bar;
static HSD_Text* g_divider;
static HSD_Text* g_counter;
static HSD_Text* g_hints[HintCount];
static u8 g_page;
static bool g_opened;

static Entry g_pick;
static bool g_picked;
static u8 g_slot;

// kept for sudden death until the next visit
static bool g_armed;
static u8 g_mode;

static const char* title(s32 bgm)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kSongs); i++)
	{
		if (kSongs[i].bgm == bgm)
			return kSongs[i].name;
	}

	return "";
}

static void write(const Entry* entry, char* name)
{
	const StageRow* row;

	if (entry->bgm != kStageSilent)
	{
		strcpy(name, title(entry->bgm));
		return;
	}

	row = modStagesFind(modStagesKind(entry->stage));
	if (row != NULL && row->tracks > 1)
	{
		sprintf(name, "%s %d", modStagesName(entry->stage), entry->track + 1);
		return;
	}

	strcpy(name, modStagesName(entry->stage));
}

static s32 lower(s32 letter) { return letter >= 'A' && letter <= 'Z' ? letter - 'A' + 'a' : letter; }

static s32 compare(const char* left, const char* right)
{
	while (*left != '\0' && lower(*left) == lower(*right))
	{
		left++;
		right++;
	}

	return lower(*left) - lower(*right);
}

static void add(s32 bgm, s32 stage, s32 track)
{
	Entry* entry;

	if (g_count >= kEntries)
	{
		modLogWarn("stage music list is full");
		return;
	}

	entry = &g_list[g_count++];
	entry->bgm = bgm;
	entry->stage = stage;
	entry->track = track;
}

static void insert(s32 bgm, s32 stage, s32 track)
{
	char name[kName];
	char other[kName];
	Entry entry;
	s32 i;

	if (g_count >= kEntries)
	{
		modLogWarn("stage music list is full");
		return;
	}

	entry.bgm = bgm;
	entry.stage = stage;
	entry.track = track;
	write(&entry, name);

	for (i = g_count; i > g_own; i--)
	{
		write(&g_list[i - 1], other);

		if (compare(other, name) <= 0)
			break;

		g_list[i] = g_list[i - 1];
	}

	g_list[i] = entry;
	g_count++;
}

static const Stage* find(StKind kind)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kStages); i++)
	{
		if (kStages[i].kind == kind)
			return &kStages[i];
	}

	return NULL;
}

static void gather(StKind kind)
{
	const StageRow* row = modStagesFind(kind);
	const Stage* stage;
	s32 i;

	if (row != NULL && row->tracks != 0)
	{
		for (i = 0; i < row->tracks && i < kOwn; i++)
			add(kStageSilent, modStagesIndex(kind), i);

		return;
	}

	stage = find(row != NULL ? row->base : kind);
	if (stage == NULL)
		return;

	add(stage->main, kStageNone, 0);

	if (stage->alt != kStageSilent)
		add(stage->alt, kStageNone, 0);
}

static void build(StKind kind)
{
	s32 i;

	g_count = 0;
	gather(kind);
	g_own = g_count;

	for (i = 0; i < ARRAY_SIZE(kSongs); i++)
		insert(kSongs[i].bgm, kStageNone, 0);

	for (i = 0; i < modStagesCount(); i++)
	{
		const StageRow* row = modStagesFind(modStagesKind(i));
		s32 track;

		for (track = 0; row != NULL && track < row->tracks; track++)
			insert(kStageSilent, i, track);
	}
}

static f32 panelTop(void) { return (kLayout.header + kRows * kLayout.pitch + kLayout.footer) / 2; }

static HSD_Text* box(f32 left, f32 top, f32 width, f32 height, GXColor* color)
{
	HSD_Text* text = modLabelBlank(kLabelSpare, g_canvas, 1.0f, 1.0f);

	text->pos_x = left;
	text->pos_y = -top;
	text->pos_z = 0.0f;
	text->box_size_x = width;
	text->box_size_y = height;
	text->bg_color = *color;
	return text;
}

// sis aligns a line around its own x origin and not the box
static f32 origin(LabelAlign align, f32 box)
{
	switch (align)
	{
		case LabelAlignCenter:
			return box / 2;

		case LabelAlignRight:
			return box;

		default:
			return 0.0f;
	}
}

static HSD_Text* print(f32 left, f32 y, f32 width, LabelAlign align, const Font* font, const char* str, GXColor* color)
{
	HSD_Text* text = modLabelBlank(kLabelSpare, g_canvas, font->width, font->height);
	s32 line;
	Vec3 pos;

	pos.x = left;
	pos.y = y;
	pos.z = 0.0f;
	modLabelPlace(text, &pos);
	text->box_size_x = width / font->width;
	text->default_alignment = align;
	text->default_fitting = true;
	line = HSD_SisLib_803A6B98(text, origin(align, text->box_size_x), 0.0f, "%s", str);
	HSD_SisLib_803A74F0(text, line, color);
	return text;
}

static void create(void)
{
	HSD_Text** parts = g_parts;
	f32 top = panelTop();
	f32 left = -kLayout.width / 2;
	f32 edge = kLayout.frame;

	parts[PartDim] = box(-kLayout.dimWidth / 2, kLayout.dimHeight / 2, kLayout.dimWidth, kLayout.dimHeight, &g_dim);
	parts[PartBack] = box(left, top, kLayout.width, top * 2, &g_back);
	parts[PartTop] = box(left, top, kLayout.width, edge, &g_frame);
	parts[PartBottom] = box(left, edge - top, kLayout.width, edge, &g_frame);
	parts[PartLeft] = box(left, top, edge, top * 2, &g_frame);
	parts[PartRight] = box(-left - edge, top, edge, top * 2, &g_frame);
	parts[PartRule] = box(left + kLayout.pad, top - kLayout.header, kLayout.width - kLayout.pad * 2, kLayout.rule, &g_rule);
	parts[PartTitle] = print(left, top - kLayout.header / 2, kLayout.width, LabelAlignCenter, &kLayout.title, "Music", &g_selected);
}

static void clear(void)
{
	s32 i;

	modLabelFree(&g_bar);
	modLabelFree(&g_divider);
	modLabelFree(&g_counter);

	for (i = 0; i < kRows; i++)
		modLabelFree(&g_rows[i]);
}

static void draw(void)
{
	f32 top = panelTop() - kLayout.header;
	f32 left = -kLayout.width / 2 + kLayout.pad;
	f32 width = kLayout.width - kLayout.pad * 2;
	s32 own = g_own - g_scroll;
	char name[kName];
	s32 i;

	clear();
	g_bar = box(left, top - kLayout.pitch * (g_cursor - g_scroll), width, kLayout.pitch, &g_highlight);

	if (own > 0 && own < kRows)
		g_divider = box(left, top - kLayout.pitch * own + kLayout.rule / 2, width, kLayout.rule, &g_rule);

	for (i = 0; i < kRows; i++)
	{
		s32 index = g_scroll + i;

		if (index >= g_count)
			break;

		write(&g_list[index], name);
		g_rows[i] = print(left, top - kLayout.pitch * (i + 0.5f), width, LabelAlignCenter, &kLayout.row, name, index == g_cursor ? &g_selected : &g_idle);
	}

	sprintf(name, "%d/%d", g_cursor + 1, g_count);
	g_counter = print(left, panelTop() - kLayout.header / 2, width, LabelAlignRight, &kLayout.hint, name, &g_idle);
}

// hints end at the left end of the STAGE SELECT logo
static void addHint(Hint hint, const char* text) { g_hints[hint] = print(kLayout.hintRight - kLayout.hintWidth, kLayout.hintBottom + kLayout.hintPitch * (HintCount - 1 - hint), kLayout.hintWidth, LabelAlignRight, &kLayout.hint, text, &g_hint); }

static void updateHint(void)
{
	char text[kName];

	modLabelFree(&g_hints[HintPage]);
	g_page = modPageCurrent();
	sprintf(text, kHints[HintPage], modPageNext());
	addHint(HintPage, text);
}

static void createHints(void)
{
	addHint(HintMusic, kHints[HintMusic]);

	if (modPageCount() != 0)
		updateHint();
}

static void showHints(bool shown)
{
	s32 i;

	for (i = 0; i < HintCount; i++)
	{
		if (g_hints[i] != NULL)
			g_hints[i]->hidden = !shown;
	}
}

static void hide(void)
{
	s32 i;

	clear();

	for (i = 0; i < PartCount; i++)
		modLabelFree(&g_parts[i]);

	showHints(true);
	g_opened = false;
}

static void show(u8 hover)
{
	StKind kind = modPageKind(hover);

	if (kind == kStageNone || g_canvas == kNone)
		return;

	build(kind);

	if (g_count == 0)
		return;

	g_cursor = 0;
	g_scroll = 0;
	showHints(false);
	create();
	draw();
	g_opened = true;
	sfxForward();
	modLogDebug("stage music list for stage %d, %d songs", kind, g_count);
}

static void move(s32 step)
{
	s32 count = g_count;

	g_cursor = (g_cursor + step + count) % count;
	if (g_cursor < g_scroll)
		g_scroll = g_cursor;
	else if (g_cursor >= g_scroll + kRows)
		g_scroll = g_cursor - kRows + 1;

	draw();
	sfxMove();
}

static void choose(u8 hover)
{
	char name[kName];

	g_pick = g_list[g_cursor];
	g_picked = true;
	g_slot = hover;
	write(&g_pick, name);
	modLogInfo("stage music picks %s", name);
}

// a soft reset never closes the screen so the next one drops its texts too
static void forget(void)
{
	s32 i;

	g_picked = false;
	g_opened = false;
	g_canvas = kNone;
	g_bar = NULL;
	g_divider = NULL;
	g_counter = NULL;

	for (i = 0; i < PartCount; i++)
		g_parts[i] = NULL;

	for (i = 0; i < kRows; i++)
		g_rows[i] = NULL;

	for (i = 0; i < HintCount; i++)
		g_hints[i] = NULL;
}

void modMusicCreate(HSD_GObj* camera)
{
	forget();

	if (!modVersusMatch(gm_GetCurrentGameMode()))
		return;

	g_canvas = HSD_SisLib_803A611C(kLabelSpare, camera, kCanvas.textClass, kCanvas.textLink, kCanvas.textPrio, kCanvas.gxLink, kCanvas.gxPrio, 0);
	createHints();
}

// a pick hands the screen an A press so the stage starts as if chosen
void modMusicThink(u32* trigger, s8* stickX, s8* stickY, s32 port, bool busy, u8 hover)
{
	u64 repeat;

	if (g_hints[HintPage] != NULL && g_page != modPageCurrent())
		updateHint();

	if (!g_opened)
	{
		if (busy || (*trigger & kOpen) == 0)
			return;

		show(hover);

		if (!g_opened)
			return;

		*trigger = 0;
		*stickX = 0;
		*stickY = 0;
		return;
	}

	repeat = gm_801A36C0(port < 0 ? kMerged : port);

	if ((*trigger & HSD_PAD_A) != 0)
	{
		choose(hover);
		hide();
		*trigger = HSD_PAD_A;
	}
	else if ((*trigger & (HSD_PAD_B | kOpen)) != 0)
	{
		hide();
		sfxBack();
		*trigger = 0;
	}
	else
	{
		if ((repeat & PAD_ANY_UP) != 0)
			move(-1);
		else if ((repeat & PAD_ANY_DOWN) != 0)
			move(1);
		else if ((repeat & PAD_ANY_LEFT) != 0)
			move(-kRows);
		else if ((repeat & PAD_ANY_RIGHT) != 0)
			move(kRows);

		*trigger = 0;
	}

	*stickX = 0;
	*stickY = 0;
}

void modMusicClose(bool start, u8 hover)
{
	g_armed = start && g_picked && hover == g_slot;
	g_mode = gm_GetCurrentGameMode();

	if (g_armed)
		modLogDebug("stage music armed");

	forget();
}

// the vanilla pick has already run so its rng calls stay as they were
s32 modMusicStart(s32 bgm)
{
	const Entry* pick = &g_pick;

	if (!g_armed || gm_GetCurrentGameMode() != g_mode)
	{
		modLoaderArm(bgm);
		return bgm;
	}

	modLoaderReady();

	if (pick->bgm == kStageSilent)
	{
		modLoaderArmTrack(bgm, pick->stage, pick->track);
		return bgm;
	}

	modLogInfo("stage music plays bgm %d", pick->bgm);
	return pick->bgm;
}
