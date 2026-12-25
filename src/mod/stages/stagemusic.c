#include "stagemusic.h"

#include <stdio.h>
#include <string.h>

#include "stagelist.h"
#include "stageload.h"
#include "stagepage.h"
#include <dolphin/os.h>
#include <dolphin/pad.h>
#include <melee/gm/gm_1A36.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/mn/inlines.h>
#include <mod/core/label.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/sislib.h>

#define NO_BGM (-1)
#define NO_CANVAS (-1)
#define OPEN_BUTTON HSD_PAD_X
/* the merged repeat state of every port, as the menus read it */
#define ALL_PORTS 4
/* font slot 4 like the hud, the stage select loads no sis data */
#define MUSIC_FONT 4

enum {
    ROWS = 10,
    TOP_MAX = 8,
    LIST_MAX = 136,
    NAME_SIZE = 32
};

/* sis line alignment inside the text box */
enum {
    ALIGN_CENTER = 1,
    ALIGN_RIGHT = 2
};

/* the parts that stay while the list is open */
enum {
    PART_DIM,
    PART_BACK,
    PART_TOP,
    PART_BOTTOM,
    PART_LEFT,
    PART_RIGHT,
    PART_RULE,
    PART_TITLE,
    PART_COUNT
};

enum {
    HINT_PAGE,
    HINT_MUSIC,
    HINT_COUNT
};

/* the stage select camera draws gx links 0 and 4, the text goes after every
 * model in link 4 */
static const struct {
    u16 text_class;
    u8 text_link;
    u8 text_prio;
    u8 gx_link;
    u8 gx_prio;
} Canvas = { 7, 8, 0x80, 4, 0xFF };

typedef struct modStageMusic_Font {
    f32 width;
    f32 height;
} modStageMusic_Font;

/* world units on the z 0 plane, which the camera at z 106 with its 25 degree
 * view shows as 47 tall around the screen center, 57 wide at 4:3 and 84 at
 * 16:9 */
static const struct {
    f32 width;
    f32 header;
    f32 pitch;
    f32 footer;
    f32 frame;
    f32 pad;
    f32 rule;
    f32 dim_width;
    f32 dim_height;
    modStageMusic_Font row;
    modStageMusic_Font title;
    modStageMusic_Font hint;
    f32 hint_right;
    f32 hint_bottom;
    f32 hint_pitch;
    f32 hint_width;
} Layout = {
    30.0f,
    3.4f,
    2.2f,
    1.0f,
    0.15f,
    0.8f,
    0.08f,
    96.0f,
    52.0f,
    { 0.045f, 0.05f },
    { 0.052f, 0.058f },
    { 0.036f, 0.04f },
    1.3f,
    -17.8f,
    1.6f,
    16.0f,
};

/* names as the Sound Test spells them, in alphabetical order */
typedef struct modStageMusic_Song {
    s8 bgm;
    const char* name;
} modStageMusic_Song;

static const modStageMusic_Song modStageMusic_Songs[] = {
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

/* main and alternate songs from each stage's grGroundParam row */
typedef struct modStageMusic_Stage {
    u8 kind;
    s8 main;
    s8 alt;
} modStageMusic_Stage;

static const modStageMusic_Stage modStageMusic_Stages[] = {
    { St_Kind_Izumi, 0x31, NO_BGM },     { St_Kind_PStadium, 0x40, 0x3F },
    { St_Kind_Castle, 0x04, NO_BGM },    { St_Kind_Kongo, 0x21, NO_BGM },
    { St_Kind_Zebes, 0x61, NO_BGM },     { St_Kind_Corneria, 0x06, NO_BGM },
    { St_Kind_Story, 0x60, NO_BGM },     { St_Kind_Onett, 0x3C, 0x3D },
    { St_Kind_MuteCity, 0x38, NO_BGM },  { St_Kind_RCruise, 0x42, NO_BGM },
    { St_Kind_Garden, 0x32, NO_BGM },    { St_Kind_GreatBay, 0x22, 0x4A },
    { St_Kind_Shrine, 0x4B, 0x01 },      { St_Kind_Kraid, 0x33, NO_BGM },
    { St_Kind_Yoster, 0x5F, 0x4D },      { St_Kind_Greens, 0x23, NO_BGM },
    { St_Kind_Fourside, 0x1F, NO_BGM },  { St_Kind_Inishie1, 0x29, 0x07 },
    { St_Kind_Inishie2, 0x2B, 0x07 },    { St_Kind_Venom, 0x54, NO_BGM },
    { St_Kind_Pura, 0x41, NO_BGM },      { St_Kind_BigBlue, 0x03, 0x37 },
    { St_Kind_Icemt, 0x28, 0x02 },       { St_Kind_Flatzone, 0x1E, NO_BGM },
    { St_Kind_OldPupupu, 0x3A, NO_BGM }, { St_Kind_OldYoshi, 0x3B, NO_BGM },
    { St_Kind_OldKongo, 0x39, NO_BGM },  { St_Kind_Battle, 0x51, 0x26 },
    { St_Kind_Last, 0x4E, 0x27 },
};

/* a vanilla song, or a track of a mod stage when bgm is NO_BGM */
typedef struct modStageMusic_Entry {
    s8 bgm;
    s8 stage;
    u8 track;
} modStageMusic_Entry;

static GXColor modStageMusic_Dim = { 0x00, 0x00, 0x00, 0x90 };
static GXColor modStageMusic_Back = { 0x00, 0x00, 0x00, 0xE0 };
/* the light grey of the screen's own frames */
static GXColor modStageMusic_Frame = { 0xCC, 0xCC, 0xCC, 0xFF };
static GXColor modStageMusic_Rule = { 0x80, 0x80, 0x80, 0xFF };
static GXColor modStageMusic_Bar = { 0xFF, 0xFF, 0xFF, 0x38 };
static GXColor modStageMusic_Selected = { 0xFF, 0xFF, 0xFF, 0xFF };
static GXColor modStageMusic_Idle = { 0xA0, 0xA0, 0xA0, 0xFF };
static GXColor modStageMusic_Hint = { 0xB4, 0xB4, 0xB4, 0xFF };

static const char* const modStageMusic_HintTexts[HINT_COUNT] = {
    "Z  %s",
    "X  Music",
};

/* the list holds the hovered stage's songs first, then every song sorted */
static modStageMusic_Entry modStageMusic_list[LIST_MAX];
static s32 modStageMusic_count;
static s32 modStageMusic_own;
static s32 modStageMusic_cursor;
static s32 modStageMusic_scroll;

static s32 modStageMusic_canvas = NO_CANVAS;
static HSD_Text* modStageMusic_parts[PART_COUNT];
static HSD_Text* modStageMusic_rows[ROWS];
static HSD_Text* modStageMusic_bar;
static HSD_Text* modStageMusic_divider;
static HSD_Text* modStageMusic_counter;
static HSD_Text* modStageMusic_hints[HINT_COUNT];
static u8 modStageMusic_hintPage;
static bool modStageMusic_open;

/* a pick made on this visit of the screen and the slot it was made on */
static modStageMusic_Entry modStageMusic_pick;
static bool modStageMusic_picked;
static u8 modStageMusic_slot;
/* the pick the match plays, kept for sudden death until the next visit */
static bool modStageMusic_armed;
static u8 modStageMusic_mode;

static const char* modStageMusic_SongName(s32 bgm)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modStageMusic_Songs); i++) {
        if (modStageMusic_Songs[i].bgm == bgm) {
            return modStageMusic_Songs[i].name;
        }
    }
    return "";
}

static void modStageMusic_Name(const modStageMusic_Entry* entry, char* name)
{
    const modStageList_Row* row;

    if (entry->bgm != NO_BGM) {
        strcpy(name, modStageMusic_SongName(entry->bgm));
        return;
    }
    row = modStageList_Find(modStageList_Kind(entry->stage));
    if (row != NULL && row->tracks > 1) {
        sprintf(name, "%s %d", modStageList_Name(entry->stage),
                entry->track + 1);
        return;
    }
    strcpy(name, modStageList_Name(entry->stage));
}

static s32 modStageMusic_Lower(s32 c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

static s32 modStageMusic_Compare(const char* a, const char* b)
{
    while (*a != '\0' && modStageMusic_Lower(*a) == modStageMusic_Lower(*b)) {
        a++;
        b++;
    }
    return modStageMusic_Lower(*a) - modStageMusic_Lower(*b);
}

static void modStageMusic_Add(s32 bgm, s32 stage, s32 track)
{
    modStageMusic_Entry* entry;

    if (modStageMusic_count >= LIST_MAX) {
        return;
    }
    entry = &modStageMusic_list[modStageMusic_count++];
    entry->bgm = bgm;
    entry->stage = stage;
    entry->track = track;
}

/* insertion keeps the full list sorted by name behind the stage's own songs
 */
static void modStageMusic_Insert(s32 bgm, s32 stage, s32 track)
{
    char name[NAME_SIZE];
    char other[NAME_SIZE];
    modStageMusic_Entry entry;
    s32 i;

    if (modStageMusic_count >= LIST_MAX) {
        OSReport("mod: stage music list is full\n");
        return;
    }
    entry.bgm = bgm;
    entry.stage = stage;
    entry.track = track;
    modStageMusic_Name(&entry, name);
    for (i = modStageMusic_count; i > modStageMusic_own; i--) {
        modStageMusic_Name(&modStageMusic_list[i - 1], other);
        if (modStageMusic_Compare(other, name) <= 0) {
            break;
        }
        modStageMusic_list[i] = modStageMusic_list[i - 1];
    }
    modStageMusic_list[i] = entry;
    modStageMusic_count++;
}

static const modStageMusic_Stage* modStageMusic_FindStage(StKind kind)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modStageMusic_Stages); i++) {
        if (modStageMusic_Stages[i].kind == kind) {
            return &modStageMusic_Stages[i];
        }
    }
    return NULL;
}

/* a mod stage without tracks plays the songs of the stage it is built on */
static void modStageMusic_AddOwn(StKind kind)
{
    const modStageList_Row* row = modStageList_Find(kind);
    const modStageMusic_Stage* stage;
    s32 i;

    if (row != NULL && row->tracks != 0) {
        for (i = 0; i < row->tracks && i < TOP_MAX; i++) {
            modStageMusic_Add(NO_BGM, modStageList_Index(kind), i);
        }
        return;
    }
    stage = modStageMusic_FindStage(row != NULL ? row->base : kind);
    if (stage == NULL) {
        return;
    }
    modStageMusic_Add(stage->main, MOD_STAGE_NONE, 0);
    if (stage->alt != NO_BGM) {
        modStageMusic_Add(stage->alt, MOD_STAGE_NONE, 0);
    }
}

static void modStageMusic_Build(StKind kind)
{
    const modStageList_Row* row;
    s32 i;
    s32 track;

    modStageMusic_count = 0;
    modStageMusic_AddOwn(kind);
    modStageMusic_own = modStageMusic_count;
    for (i = 0; i < ARRAY_SIZE(modStageMusic_Songs); i++) {
        modStageMusic_Insert(modStageMusic_Songs[i].bgm, MOD_STAGE_NONE, 0);
    }
    for (i = 0; i < modStageList_Count(); i++) {
        row = modStageList_Find(modStageList_Kind(i));
        for (track = 0; row != NULL && track < row->tracks; track++) {
            modStageMusic_Insert(NO_BGM, i, track);
        }
    }
}

/* the panel is centered on the screen like the game's own pop ups */
static f32 modStageMusic_Top(void)
{
    return (Layout.header + ROWS * Layout.pitch + Layout.footer) / 2;
}

static HSD_Text* modStageMusic_Box(f32 left, f32 top, f32 width, f32 height,
                                   GXColor* color)
{
    HSD_Text* text =
        modLabel_CreateBlank(MUSIC_FONT, modStageMusic_canvas, 1.0f, 1.0f);

    text->pos_x = left;
    text->pos_y = -top;
    text->pos_z = 0.0f;
    text->box_size_x = width;
    text->box_size_y = height;
    text->bg_color = *color;
    return text;
}

/* sis aligns a line around its own x origin, so a centered line starts at the
 * middle of the box and a right aligned one at its end */
static f32 modStageMusic_Origin(u8 alignment, f32 box)
{
    switch (alignment) {
    case ALIGN_CENTER:
        return box / 2;
    case ALIGN_RIGHT:
        return box;
    default:
        return 0.0f;
    }
}

/* fitting squeezes a line that is wider than its box */
static HSD_Text* modStageMusic_Text(f32 left, f32 y, f32 width, u8 alignment,
                                    const modStageMusic_Font* font,
                                    const char* str, GXColor* color)
{
    HSD_Text* text = modLabel_CreateBlank(MUSIC_FONT, modStageMusic_canvas,
                                          font->width, font->height);
    s32 line;
    Vec3 pos;

    pos.x = left;
    pos.y = y;
    pos.z = 0.0f;
    modLabel_Place(text, &pos);
    text->box_size_x = width / font->width;
    text->default_alignment = alignment;
    text->default_fitting = true;
    line = HSD_SisLib_803A6B98(
        text, modStageMusic_Origin(alignment, text->box_size_x), 0.0f, "%s",
        str);
    HSD_SisLib_803A74F0(text, line, color);
    return text;
}

static void modStageMusic_Panel(void)
{
    HSD_Text** parts = modStageMusic_parts;
    f32 top = modStageMusic_Top();
    f32 left = -Layout.width / 2;
    f32 edge = Layout.frame;

    parts[PART_DIM] = modStageMusic_Box(
        -Layout.dim_width / 2, Layout.dim_height / 2, Layout.dim_width,
        Layout.dim_height, &modStageMusic_Dim);
    parts[PART_BACK] = modStageMusic_Box(left, top, Layout.width, top * 2,
                                         &modStageMusic_Back);
    parts[PART_TOP] =
        modStageMusic_Box(left, top, Layout.width, edge, &modStageMusic_Frame);
    parts[PART_BOTTOM] = modStageMusic_Box(left, edge - top, Layout.width,
                                           edge, &modStageMusic_Frame);
    parts[PART_LEFT] =
        modStageMusic_Box(left, top, edge, top * 2, &modStageMusic_Frame);
    parts[PART_RIGHT] = modStageMusic_Box(-left - edge, top, edge, top * 2,
                                          &modStageMusic_Frame);
    parts[PART_RULE] = modStageMusic_Box(
        left + Layout.pad, top - Layout.header, Layout.width - Layout.pad * 2,
        Layout.rule, &modStageMusic_Rule);
    parts[PART_TITLE] = modStageMusic_Text(
        left, top - Layout.header / 2, Layout.width, ALIGN_CENTER,
        &Layout.title, "Music", &modStageMusic_Selected);
}

static void modStageMusic_FreeRows(void)
{
    s32 i;

    modLabel_Free(&modStageMusic_bar);
    modLabel_Free(&modStageMusic_divider);
    modLabel_Free(&modStageMusic_counter);
    for (i = 0; i < ROWS; i++) {
        modLabel_Free(&modStageMusic_rows[i]);
    }
}

/* rebuilt only when the cursor moves, a rule parts the stage's own songs
 * from the full list */
static void modStageMusic_Draw(void)
{
    f32 top = modStageMusic_Top() - Layout.header;
    f32 left = -Layout.width / 2 + Layout.pad;
    f32 width = Layout.width - Layout.pad * 2;
    s32 own = modStageMusic_own - modStageMusic_scroll;
    char name[NAME_SIZE];
    s32 index;
    s32 i;

    modStageMusic_FreeRows();
    modStageMusic_bar = modStageMusic_Box(
        left,
        top - Layout.pitch * (modStageMusic_cursor - modStageMusic_scroll),
        width, Layout.pitch, &modStageMusic_Bar);
    if (own > 0 && own < ROWS) {
        modStageMusic_divider =
            modStageMusic_Box(left, top - Layout.pitch * own + Layout.rule / 2,
                              width, Layout.rule, &modStageMusic_Rule);
    }
    for (i = 0; i < ROWS; i++) {
        index = modStageMusic_scroll + i;
        if (index >= modStageMusic_count) {
            break;
        }
        modStageMusic_Name(&modStageMusic_list[index], name);
        modStageMusic_rows[i] = modStageMusic_Text(
            left, top - Layout.pitch * (i + 0.5f), width, ALIGN_CENTER,
            &Layout.row, name,
            index == modStageMusic_cursor ? &modStageMusic_Selected
                                          : &modStageMusic_Idle);
    }
    sprintf(name, "%d/%d", modStageMusic_cursor + 1, modStageMusic_count);
    modStageMusic_counter = modStageMusic_Text(
        left, modStageMusic_Top() - Layout.header / 2, width, ALIGN_RIGHT,
        &Layout.hint, name, &modStageMusic_Idle);
}

/* button hints sit right aligned against the left end of the STAGE SELECT
 * logo, in the dark gap under the stage name, the last hint lowest */
static void modStageMusic_AddHint(s32 hint, const char* text)
{
    modStageMusic_hints[hint] = modStageMusic_Text(
        Layout.hint_right - Layout.hint_width,
        Layout.hint_bottom + Layout.hint_pitch * (HINT_COUNT - 1 - hint),
        Layout.hint_width, ALIGN_RIGHT, &Layout.hint, text,
        &modStageMusic_Hint);
}

/* the page hint names the group the page button turns to */
static void modStageMusic_PageHint(void)
{
    char text[NAME_SIZE];

    modLabel_Free(&modStageMusic_hints[HINT_PAGE]);
    modStageMusic_hintPage = modStagePage_Current();
    sprintf(text, modStageMusic_HintTexts[HINT_PAGE], modStagePage_NextName());
    modStageMusic_AddHint(HINT_PAGE, text);
}

static void modStageMusic_CreateHints(void)
{
    modStageMusic_AddHint(HINT_MUSIC, modStageMusic_HintTexts[HINT_MUSIC]);
    if (modStagePage_Pages() != 0) {
        modStageMusic_PageHint();
    }
}

static void modStageMusic_ShowHints(bool shown)
{
    s32 i;

    for (i = 0; i < HINT_COUNT; i++) {
        if (modStageMusic_hints[i] != NULL) {
            modStageMusic_hints[i]->hidden = !shown;
        }
    }
}

static void modStageMusic_Hide(void)
{
    s32 i;

    modStageMusic_FreeRows();
    for (i = 0; i < PART_COUNT; i++) {
        modLabel_Free(&modStageMusic_parts[i]);
    }
    modStageMusic_ShowHints(true);
    modStageMusic_open = false;
}

static void modStageMusic_Show(u8 hover)
{
    StKind kind = modStagePage_Kind(hover);

    if (kind == MOD_STAGE_NONE || modStageMusic_canvas == NO_CANVAS) {
        return;
    }
    modStageMusic_Build(kind);
    if (modStageMusic_count == 0) {
        return;
    }
    modStageMusic_cursor = 0;
    modStageMusic_scroll = 0;
    modStageMusic_ShowHints(false);
    modStageMusic_Panel();
    modStageMusic_Draw();
    modStageMusic_open = true;
    sfxForward();
    OSReport("mod: stage music list for stage %d, %d songs\n", kind,
             modStageMusic_count);
}

static void modStageMusic_Move(s32 step)
{
    s32 count = modStageMusic_count;

    modStageMusic_cursor = (modStageMusic_cursor + step + count) % count;
    if (modStageMusic_cursor < modStageMusic_scroll) {
        modStageMusic_scroll = modStageMusic_cursor;
    } else if (modStageMusic_cursor >= modStageMusic_scroll + ROWS) {
        modStageMusic_scroll = modStageMusic_cursor - ROWS + 1;
    }
    modStageMusic_Draw();
    sfxMove();
}

static void modStageMusic_Choose(u8 hover)
{
    char name[NAME_SIZE];

    modStageMusic_pick = modStageMusic_list[modStageMusic_cursor];
    modStageMusic_picked = true;
    modStageMusic_slot = hover;
    modStageMusic_Name(&modStageMusic_pick, name);
    OSReport("mod: stage music picks %s\n", name);
}

/* the texts die with the scene heap, and a soft reset never closes the screen
 * so the next one drops them too */
static void modStageMusic_Forget(void)
{
    s32 i;

    modStageMusic_picked = false;
    modStageMusic_open = false;
    modStageMusic_canvas = NO_CANVAS;
    modStageMusic_bar = NULL;
    modStageMusic_divider = NULL;
    modStageMusic_counter = NULL;
    for (i = 0; i < PART_COUNT; i++) {
        modStageMusic_parts[i] = NULL;
    }
    for (i = 0; i < ROWS; i++) {
        modStageMusic_rows[i] = NULL;
    }
    for (i = 0; i < HINT_COUNT; i++) {
        modStageMusic_hints[i] = NULL;
    }
}

void modStageMusic_Create(HSD_GObj* camera)
{
    modStageMusic_Forget();
    if (!modVsRules_AppliesMatch(gm_GetCurrentGameMode())) {
        return;
    }
    modStageMusic_canvas = HSD_SisLib_803A611C(
        MUSIC_FONT, camera, Canvas.text_class, Canvas.text_link,
        Canvas.text_prio, Canvas.gx_link, Canvas.gx_prio, 0);
    modStageMusic_CreateHints();
}

/* the open list takes every press and stick move from the screen, and a
 * pick hands the screen an A press so the stage starts as if chosen */
void modStageMusic_Think(u32* trigger, s8* stick_x, s8* stick_y, s32 port,
                         bool busy, u8 hover)
{
    u64 repeat;

    if (modStageMusic_hints[HINT_PAGE] != NULL &&
        modStageMusic_hintPage != modStagePage_Current())
    {
        modStageMusic_PageHint();
    }
    if (!modStageMusic_open) {
        if (busy || !(*trigger & OPEN_BUTTON)) {
            return;
        }
        modStageMusic_Show(hover);
        if (!modStageMusic_open) {
            return;
        }
        *trigger = 0;
        *stick_x = 0;
        *stick_y = 0;
        return;
    }
    repeat = gm_801A36C0(port < 0 ? ALL_PORTS : port);
    if (*trigger & HSD_PAD_A) {
        modStageMusic_Choose(hover);
        modStageMusic_Hide();
        *trigger = HSD_PAD_A;
    } else if (*trigger & (HSD_PAD_B | OPEN_BUTTON)) {
        modStageMusic_Hide();
        sfxBack();
        *trigger = 0;
    } else {
        if (repeat & PAD_ANY_UP) {
            modStageMusic_Move(-1);
        } else if (repeat & PAD_ANY_DOWN) {
            modStageMusic_Move(1);
        } else if (repeat & PAD_ANY_LEFT) {
            modStageMusic_Move(-ROWS);
        } else if (repeat & PAD_ANY_RIGHT) {
            modStageMusic_Move(ROWS);
        }
        *trigger = 0;
    }
    *stick_x = 0;
    *stick_y = 0;
}

/* the scene frees its texts on exit so only the pointers go */
void modStageMusic_Close(bool start, u8 hover)
{
    modStageMusic_armed =
        start && modStageMusic_picked && hover == modStageMusic_slot;
    modStageMusic_mode = gm_GetCurrentGameMode();
    if (modStageMusic_armed) {
        OSReport("mod: stage music armed\n");
    }
    modStageMusic_Forget();
}

/* the vanilla pick has already run so its rng calls stay as they were */
s32 modStageMusic_Start(s32 bgm)
{
    const modStageMusic_Entry* pick = &modStageMusic_pick;

    if (!modStageMusic_armed || gm_GetCurrentGameMode() != modStageMusic_mode)
    {
        modStageLoad_ArmMusic(bgm);
        return bgm;
    }
    modStageLoad_Ready();
    if (pick->bgm == NO_BGM) {
        modStageLoad_ArmTrack(bgm, pick->stage, pick->track);
        return bgm;
    }
    OSReport("mod: stage music plays bgm %d\n", pick->bgm);
    return pick->bgm;
}
