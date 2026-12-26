#include "stages.h"

#include <string.h>

#include <mod/core/archive.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/archive.h>

// keeps the last mod stage id before St_Kind_Unk328
#define kStages 42
#define kPages 8

typedef struct Table
{
	/* +0 */ s32 count;
	/* +4 */ StageRow* rows;
	/* +8 */ s32 pages;
	/* +C */ char names[kPages][kStageName];
} Table;

typedef struct Art
{
	/* +0 */ HSD_ImageDesc* icon;
	/* +4 */ HSD_ImageDesc* banner;
} Art;

static const char kFile[] = "MdList.dat";
static const char kSymbol[] = "modStageList";
static const char kArtFile[] = "MnSlMod.dat";
static const char kArtSymbol[] = "modStageArt";

// rows are copied once so no scene has to keep the list archive
static StageRow g_rows[kStages];
static u8 g_count;
static char g_pages[kPages][kStageName];
static bool g_loaded;
static HSD_Archive* g_archive;
static Art* g_art;

static bool vanilla(s32 kind) { return kind >= 0 && kind < kStageFirst; }

// each group starts a new page
static bool breaks(s32 index, s32 used, s32 size) { return index > 0 && (used == size || g_rows[index].page != g_rows[index - 1].page); }

s32 modStagesCount(void) { return g_count; }

StKind modStagesKind(s32 index) { return kStageFirst + index; }

s32 modStagesIndex(StKind kind)
{
	s32 index = kind - kStageFirst;

	if (index < 0 || index >= kStages)
		return -1;

	return index;
}

const StageRow* modStagesFind(StKind kind)
{
	s32 index = modStagesIndex(kind);

	if (index < 0 || index >= g_count)
		return NULL;

	return &g_rows[index];
}

const char* modStagesName(s32 index) { return g_rows[index].name; }

s32 modStagesLocate(s32 size, s32 index)
{
	s32 page = 0;
	s32 used = 0;
	s32 i;

	for (i = 0; i <= index; i++)
	{
		if (breaks(i, used, size))
		{
			page++;
			used = 0;
		}

		used++;
	}

	return page;
}

s32 modStagesPages(s32 size)
{
	if (g_count == 0)
		return 0;

	return modStagesLocate(size, g_count - 1) + 1;
}

s32 modStagesPage(s32 size, s32 page, s32* first)
{
	s32 at = 0;
	s32 used = 0;
	s32 count = 0;
	s32 i;

	*first = g_count;

	for (i = 0; i < g_count; i++)
	{
		if (breaks(i, used, size))
		{
			at++;
			used = 0;
		}

		used++;

		if (at != page)
			continue;

		if (count == 0)
			*first = i;

		count++;
	}

	return count;
}

const char* modStagesPageName(s32 index) { return g_pages[g_rows[index].page]; }

HSD_ImageDesc* modStagesIcon(s32 index)
{
	if (g_art == NULL || index >= g_count)
		return NULL;

	return g_art[index].icon;
}

HSD_ImageDesc* modStagesBanner(s32 index)
{
	if (g_art == NULL || index >= g_count)
		return NULL;

	return g_art[index].banner;
}

// the disc cannot change so one read serves the whole session
void modStagesLoad(void)
{
	HSD_Archive* archive;
	Table* table;
	s32 count;
	s32 pages;
	s32 i;

	if (g_loaded)
		return;

	g_loaded = true;
	table = modArchiveOpen(kFile, kSymbol, &archive);
	if (table == NULL)
		return;

	count = table->count;
	if (count > kStages)
	{
		modLogWarn("stage list drops %d stages past %d", count - kStages, kStages);
		count = kStages;
	}

	pages = table->pages < kPages ? table->pages : kPages;
	for (i = 0; i < pages; i++)
	{
		memcpy(g_pages[i], table->names[i], kStageName);
		g_pages[i][kStageName - 1] = '\0';
	}

	for (i = 0; i < count; i++)
	{
		g_rows[i] = table->rows[i];
		g_rows[i].name[kStageName - 1] = '\0';

		// the index of a stage is its file name and save bit so a bad row cannot be dropped alone
		if (!vanilla(g_rows[i].base))
		{
			modLogError("stage list refused, stage %d has base %d", i, g_rows[i].base);
			count = 0;
		}

		if (g_rows[i].page >= pages)
		{
			modLogError("stage list refused, stage %d has page %d", i, g_rows[i].page);
			count = 0;
		}
	}

	g_count = count;
	modArchiveClose(&archive);
	modLogInfo("stage list loaded %d stages", count);
}

// a scene left by a soft reset never unloads so an old archive is dropped and not freed
void modStagesLoadArt(bool wanted)
{
	g_archive = NULL;
	g_art = NULL;

	if (!wanted || g_count == 0)
		return;

	g_art = modArchiveOpen(kArtFile, kArtSymbol, &g_archive);
}

void modStagesUnloadArt(void)
{
	modArchiveClose(&g_archive);
	g_art = NULL;
}
