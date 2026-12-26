#include "costumeart.h"

#include "costumeacc.h"
#include "costumelist.h"
#include <dolphin/dvd.h>
#include <dolphin/gx/GXEnum.h>
#include <dolphin/os.h>
#include <dolphin/os/OSCache.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmresult.h>
#include <melee/gm/types.h>
#include <melee/lb/lb_0195.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/pl/player.h>
#include <mod/core/heap.h>
#include <mod/core/log.h>
#include <mod/core/model.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/gobjuserdata.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

#define kDoors 4
#define kPortraitMax (kDoors * 8)
// ahead of the fighter preloads the select screen queues at priority 2
#define kReadPrio 1
// both fighters of an icon for every player
#define kStockMax (kDoors * 2)
#define kSwapMax 16
// the results panel joint that holds a player's own icon
#define kResultsIcon 7
// the select screen frees these links when it hands over to another menu
#define kPoolClass 4
#define kPoolLink 5
#define kPoolPrio 0x80

// a file of fixed size records tools/costumepack.py writes in list order, each its pixels then its RGB5A3 palette
typedef struct Sheet
{
	const char* file;
	u16 width;
	u16 height;
	GXTexFmt format;
	u16 colors;
	s32 pixels;
	s32 size;
} Sheet;

typedef struct Swap
{
	HSD_TObj* tobj;
	HSD_Tlut* tlut;
	HSD_ImageDesc* image;
	void* lut;
	GXTlutFmt fmt;
	u16 count;
} Swap;

// the file comes first so a landed read leads back to its picture
typedef struct Picture
{
	DVDFileInfo file;
	const Sheet* sheet;
	HSD_ImageDesc image;
	HSD_TlutDesc tlut;
	volatile s16 row;
	volatile s16 reading;
} Picture;

typedef struct Door
{
	bool live;
	s16 row;
	u8 ckind;
	u8 joint;
} Door;

// lower is kept longer
typedef enum Rank
{
	RankShown,
	RankColor,
	RankStale,
	RankFree,
} Rank;

extern struct ResultsData lbl_8046DBE8;

static const Sheet kPortrait = { "MnSlCoMd.dat", 136, 188, GX_TF_C8, 256, 136 * 188, 136 * 188 + 256 * sizeof(u16) };
static const Sheet kStock = { "IfCoMd.dat", 24, 24, GX_TF_C4, 16, 24 * 24 / 2, 24 * 24 / 2 + 16 * sizeof(u16) };

static Picture g_stocks[kStockMax];
static s32 g_stockCount;
static u8* g_stockData;
static Door g_doors[kDoors];
static Picture g_pool[kPortraitMax];
static s32 g_count;
static bool g_wanted;
static DVDFileInfo g_file;
static volatile s32 g_pending;
static volatile bool g_failed;
static bool g_done;
static Swap g_swaps[kSwapMax];
static s32 g_swapped;

// a texture anim picks the palette by index
static HSD_Tlut* findTlut(HSD_TObj* tobj)
{
	if (tobj->tluttbl != NULL && tobj->tlut_no != (u8)-1)
		return tobj->tluttbl[tobj->tlut_no];

	return tobj->tlut;
}

static void apply(HSD_TObj* tobj, Picture* picture)
{
	HSD_Tlut* tlut = findTlut(tobj);
	Swap* swap;

	if (tlut == NULL || g_swapped >= kSwapMax)
		return;

	swap = &g_swaps[g_swapped++];
	swap->tobj = tobj;
	swap->tlut = tlut;
	swap->image = tobj->imagedesc;
	swap->lut = tlut->lut;
	swap->fmt = tlut->fmt;
	swap->count = tlut->n_entries;
	tobj->imagedesc = &picture->image;
	tlut->lut = picture->tlut.lut;
	tlut->fmt = picture->tlut.fmt;
	tlut->n_entries = picture->tlut.n_entries;
}

// gx holds the addresses once the draw returns so no texture anim or free ever sees mod data
static void restore(void)
{
	while (g_swapped > 0)
	{
		Swap* swap = &g_swaps[--g_swapped];

		swap->tobj->imagedesc = swap->image;
		swap->tlut->lut = swap->lut;
		swap->tlut->fmt = swap->fmt;
		swap->tlut->n_entries = swap->count;
	}
}

static void draw(HSD_GObj* gobj, intptr_t code)
{
	HSD_GObj_JObjCallback(gobj, code);
	restore();
}

// runs off the disc interrupt
static void landed(s32 result, DVDFileInfo* file)
{
	Picture* picture = (Picture*)file;

	if (result == picture->sheet->size)
		picture->row = picture->reading;
	else
		g_failed = true;

	picture->reading = -1;
	g_pending--;
}

static Picture* find(Picture* pictures, s32 count, s32 row)
{
	s32 i;

	for (i = 0; i < count; i++)
	{
		if (pictures[i].row == row)
			return &pictures[i];
	}

	return NULL;
}

static Rank rankOf(s32 row)
{
	Rank rank = RankStale;
	s32 door;

	if (row < 0)
		return RankFree;

	for (door = 0; door < kDoors; door++)
	{
		Door* state = &g_doors[door];

		if (!state->live)
			continue;

		if (state->row == row)
			return RankShown;

		if (modCostumeListFind(state->ckind, -1, modCostumeListRow(row)->slot) == row)
			rank = RankColor;
	}

	return rank;
}

static s32 next(Rank* rank)
{
	s32 door;

	*rank = RankShown;

	for (door = 0; door < kDoors; door++)
	{
		Door* state = &g_doors[door];

		if (state->live && state->row >= 0 && find(g_pool, g_count, state->row) == NULL)
			return state->row;
	}

	*rank = RankColor;

	for (door = 0; door < kDoors; door++)
	{
		Door* state = &g_doors[door];
		u8 colors;
		u8 slot;

		if (!state->live)
			continue;

		colors = modCostumeListColors(state->ckind);
		for (slot = gm_GetNumCostumesForCKind(state->ckind); slot < colors; slot++)
		{
			s32 row = modCostumeListFind(state->ckind, -1, slot);

			if (row >= 0 && find(g_pool, g_count, row) == NULL)
				return row;
		}
	}

	return -1;
}

static s32 pickVictim(Rank* rank)
{
	s32 victim = 0;
	s32 i;

	*rank = RankShown;

	for (i = 0; i < g_count; i++)
	{
		Rank held = rankOf(g_pool[i].row);

		if (held > *rank)
		{
			*rank = held;
			victim = i;
		}
	}

	return victim;
}

static bool read(Picture* picture, const DVDFileInfo* file, s32 row)
{
	s32 size = picture->sheet->size;
	bool enabled;
	bool started;

	picture->file = *file;
	picture->row = -1;
	picture->reading = row;
	DCInvalidateRange(picture->image.image_ptr, size);
	enabled = OSDisableInterrupts();
	started = DVDReadAsyncPrio(&picture->file, picture->image.image_ptr, size, row * size, landed, kReadPrio);
	if (started)
		g_pending++;

	OSRestoreInterrupts(enabled);

	if (!started)
	{
		picture->reading = -1;
		modLogWarn("costume picture %d read refused from %s", row, picture->sheet->file);
	}

	return started;
}

static void await(void)
{
	while (g_pending != 0)
		lb_800195D0();
}

static void fetch(void)
{
	Rank wanted;
	Rank held;
	s32 victim;
	s32 row;

	if (g_pending != 0 || g_done)
		return;

	if (g_failed)
	{
		modLogError("costume portrait read failed");
		g_failed = false;
		g_done = true;
		return;
	}

	row = next(&wanted);
	if (row < 0)
	{
		g_done = true;
		return;
	}

	victim = pickVictim(&held);

	// never trade a portrait for one wanted no more than it
	if (held <= wanted || !read(&g_pool[victim], &g_file, row))
		g_done = true;
}

static void setup(Picture* picture, const Sheet* sheet, u8* record)
{
	picture->sheet = sheet;
	picture->row = -1;
	picture->reading = -1;
	picture->image.image_ptr = (HSD_ImageData*)record;
	picture->image.width = sheet->width;
	picture->image.height = sheet->height;
	picture->image.format = sheet->format;
	picture->image.mipmap = 0;
	picture->image.minLOD = 0.0f;
	picture->image.maxLOD = 0.0f;
	picture->tlut.lut = (u16*)(record + sheet->pixels);
	picture->tlut.fmt = GX_TL_RGB5A3;
	picture->tlut.tlut_name = 0;
	picture->tlut.n_entries = sheet->colors;
}

static Picture* grow(void)
{
	u8* record = modHeapAlloc(kPortrait.size);
	Picture* portrait;

	if (record == NULL)
		return NULL;

	portrait = &g_pool[g_count++];
	setup(portrait, &kPortrait, record);
	return portrait;
}

static void fill(void)
{
	s32 count = kDoors * modCostumeListSlots();

	if (count > kPortraitMax)
		count = kPortraitMax;

	while (g_count < count && grow() != NULL)
	{}

	modLogDebug("costume portraits %d of %d", g_count, count);
}

static void cancel(Picture* pictures, s32 count)
{
	s32 i;

	for (i = 0; i < count; i++)
	{
		if (pictures[i].reading >= 0)
			DVDCancel(&pictures[i].file.cb);
	}
}

static void drop(void)
{
	s32 door;

	cancel(g_pool, g_count);
	g_pending = 0;
	g_failed = false;
	g_done = false;
	g_wanted = false;
	g_count = 0;

	for (door = 0; door < kDoors; door++)
	{
		g_doors[door].live = false;
		g_doors[door].row = -1;
	}
}

// the menus that replace the select screen inside its scene get the whole heap back
static void release(void* pool)
{
	s32 count = g_count;
	s32 i;

	drop();

	for (i = 0; i < count; i++)
		modHeapFree(g_pool[i].image.image_ptr);
}

static bool claimed(s32 row)
{
	s32 i;

	for (i = 0; i < g_count; i++)
	{
		if (g_pool[i].row == row || g_pool[i].reading == row)
			return true;
	}

	return false;
}

static bool stockSized(HSD_TObj* tobj)
{
	HSD_ImageDesc* image = tobj->imagedesc;

	return image != NULL && image->width == kStock.width && image->height == kStock.height && image->format == kStock.format;
}

static void swapStocks(HSD_JObj* jobj, Picture* stock)
{
	HSD_DObj* dobj;
	HSD_JObj* child;

	for (dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next)
	{
		HSD_TObj* tobj = dobj->mobj != NULL ? dobj->mobj->tobj : NULL;

		if (tobj != NULL && stockSized(tobj))
			apply(tobj, stock);
	}

	for (child = jobj->child; child != NULL; child = child->next)
		swapStocks(child, stock);
}

static void swapStock(HSD_JObj* jobj, s32 row)
{
	Picture* stock = row < 0 ? NULL : find(g_stocks, g_stockCount, row);

	if (stock != NULL)
		swapStocks(jobj, stock);
}

static s32 resultRow(struct MatchPlayerData* player) { return modCostumeListFind(player->ckind, player->ftkind, player->x3_u.x0.x3_b0); }

static bool open(const Sheet* sheet, DVDFileInfo* file)
{
	s32 entry = modCostumeListEntry(sheet->file);

	return entry != -1 && DVDFastOpen(entry, file);
}

static s32 collect(s16* rows, s32 count, s32 row)
{
	s32 i;

	if (row < 0)
		return count;

	for (i = 0; i < count; i++)
	{
		if (rows[i] == row)
			return count;
	}

	rows[count] = row;
	return count + 1;
}

static void loadStocks(const s16* rows, s32 count)
{
	DVDFileInfo file;
	s32 i;

	if (count == 0 || !open(&kStock, &file))
		return;

	g_stockData = modHeapAlloc(count * kStock.size);
	if (g_stockData == NULL)
	{
		modLogWarn("costume stocks left out, no memory");
		return;
	}

	g_stockCount = count;

	for (i = 0; i < count; i++)
		setup(&g_stocks[i], &kStock, g_stockData + i * kStock.size);

	for (i = 0; i < count && read(&g_stocks[i], &file, rows[i]); i++)
	{}

	await();

	if (g_failed)
	{
		modLogError("costume stock read failed");
		g_failed = false;
	}

	modLogDebug("costume stocks %d", count);
}

// the pool waits until the screen's own objects took their memory
void modCostumeArtOpenCss(void)
{
	HSD_GObj* gobj;

	drop();

	if (!open(&kPortrait, &g_file))
		return;

	gobj = GObj_Create(kPoolClass, kPoolLink, kPoolPrio);
	GObj_InitUserData(gobj, kPoolClass, release, g_pool);
	g_wanted = true;
}

// all queued at once so no fighter preload gets in between
void modCostumeArtReadyCss(void)
{
	s32 door;

	if (!g_wanted)
		return;

	for (door = 0; door < kDoors; door++)
	{
		Door* state = &g_doors[door];
		Picture* portrait;

		if (!state->live || state->row < 0 || claimed(state->row))
			continue;

		portrait = grow();
		if (portrait == NULL || !read(portrait, &g_file, state->row))
			break;
	}

	await();
}

// runs at every scene end so no read still writes into a heap that is gone
void modCostumeArtCloseCss(void)
{
	cancel(g_stocks, g_stockCount);
	g_stockCount = 0;
	g_stockData = NULL;
	drop();
	modCostumeAccForget();
}

u8 modCostumeArtDoor(s32 door, u8 joint, u8 ckind, u8 color)
{
	Door* state = &g_doors[door];
	s32 row = -1;

	if (modVsRulesAppliesMatch(gm_GetCurrentGameMode()))
		row = modCostumeListFind(ckind, -1, color);

	if (!state->live || row != state->row || ckind != state->ckind)
		g_done = false;

	state->live = true;
	state->row = row;
	state->ckind = ckind;
	state->joint = joint;

	if (row < 0)
		return modCostumeListIcon(ckind, -1, color);

	return modCostumeListRow(row)->base;
}

void modCostumeArtDrawCss(HSD_GObj* gobj, intptr_t code)
{
	HSD_JObj* root = HSD_GObjGetHSDObj(gobj);
	s32 door;

	if (g_wanted)
	{
		g_wanted = false;
		fill();
	}

	if (g_count != 0)
		fetch();

	for (door = 0; door < kDoors; door++)
	{
		Door* state = &g_doors[door];
		HSD_JObj* jobj;
		HSD_TObj* tobj;
		Picture* portrait;

		if (!state->live || state->row < 0)
			continue;

		portrait = find(g_pool, g_count, state->row);
		if (portrait == NULL)
			continue;

		lb_80011E24(root, &jobj, state->joint, -1);
		tobj = jobj != NULL ? modModelFind(jobj) : NULL;
		if (tobj != NULL)
			apply(tobj, portrait);
	}

	draw(gobj, code);
}

// zelda and sheik swap mid match so both fighters of an icon load
void modCostumeArtLoadStocks(void)
{
	s16 rows[kStockMax];
	s32 count = 0;
	s32 player;

	if (!modVsRulesAppliesMatch(gm_GetCurrentGameMode()))
		return;

	for (player = 0; player < kDoors; player++)
	{
		s32 row;

		if (Player_GetPlayerSlotType(player) == Gm_PKind_NA)
			continue;

		row = modCostumeListFind(Player_GetPlayerCharacter(player), -1, Player_GetCostumeId(player));
		if (row < 0)
			continue;

		count = collect(rows, count, row);
		count = collect(rows, count, modCostumeListPartner(row));
	}

	loadStocks(rows, count);
}

void modCostumeArtLoadResults(void)
{
	struct MatchPlayerData* players = lbl_8046DBE8.x94->player_standings;
	s16 rows[kStockMax];
	s32 count = 0;
	s32 slot;

	if (!modVsRulesAppliesMatch(gm_GetCurrentGameMode()))
		return;

	for (slot = 0; slot < kDoors; slot++)
	{
		if (players[slot].pkind != Gm_PKind_NA)
			count = collect(rows, count, resultRow(&players[slot]));
	}

	loadStocks(rows, count);
}

void modCostumeArtUnloadStocks(void)
{
	modHeapFree(g_stockData);
	g_stockData = NULL;
	g_stockCount = 0;
}

void modCostumeArtDrawStock(HSD_GObj* gobj, intptr_t code, s32 player)
{
	if (g_stockCount != 0)
		swapStock(HSD_GObjGetHSDObj(gobj), modCostumeListFind(Player_GetPlayerCharacter(player), Player_80036394(player), Player_GetCostumeId(player)));

	draw(gobj, code);
}

void modCostumeArtDrawResults(HSD_GObj* gobj, intptr_t code)
{
	struct ResultsData* data = &lbl_8046DBE8;
	s32 slot;

	for (slot = 0; g_stockCount != 0 && slot < kDoors; slot++)
	{
		struct MatchPlayerData* player = &data->x94->player_standings[slot];
		HSD_JObj* icon = data->player_data[slot].jobjs[kResultsIcon];

		if (player->pkind != Gm_PKind_NA && icon != NULL)
			swapStock(icon, resultRow(player));
	}

	fn_80175038(gobj, code);
	restore();
}
