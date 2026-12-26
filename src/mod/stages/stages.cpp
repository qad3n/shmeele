#include "stages.h"

#include <mod/core/archive.h>
#include <mod/core/log.h>

extern "C"
{
#include <string.h>

#include <sysdolphin/baselib/archive.h>
}

namespace stages
{
	namespace
	{
		// last id stays before St_Kind_Unk328
		const s32 kStages = 42;
		const s32 kPages = 8;

		struct Table
		{
			/* +0 */ s32 count;
			/* +4 */ Pack* rows;
			/* +8 */ s32 pages;
			/* +C */ char names[kPages][kName];
		};

		struct Art
		{
			/* +0 */ HSD_ImageDesc* icon;
			/* +4 */ HSD_ImageDesc* banner;
		};

		const char kFile[] = "MdList.dat";
		const char kSymbol[] = "stageList";
		const char kArt[] = "MnSlMod.dat";
		const char kRoot[] = "stageArt";

		Pack g_rows[kStages];
		u8 g_count;
		char g_pages[kPages][kName];
		bool g_loaded;
		HSD_Archive* g_archive;
		Art* g_art;

		bool vanilla(s32 kind) { return kind >= 0 && kind < kFirst; }

		bool breaks(s32 index, s32 used, s32 size) { return index > 0 && (used == size || g_rows[index].page != g_rows[index - 1].page); }
	}

	s32 count() { return g_count; }

	StKind kind(s32 index) { return static_cast<StKind>(kFirst + index); }

	s32 index(StKind kind)
	{
		s32 index = kind - kFirst;

		if (index < 0 || index >= kStages)
			return -1;

		return index;
	}

	const Pack* find(StKind kind)
	{
		s32 row = index(kind);

		if (row < 0 || row >= g_count)
			return NULL;

		return &g_rows[row];
	}

	const char* name(s32 index) { return g_rows[index].name; }

	s32 locate(s32 size, s32 index)
	{
		s32 page = 0;
		s32 used = 0;

		for (s32 i = 0; i <= index; i++)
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

	s32 pages(s32 size)
	{
		if (g_count == 0)
			return 0;

		return locate(size, g_count - 1) + 1;
	}

	s32 page(s32 size, s32 page, s32* first)
	{
		s32 at = 0;
		s32 used = 0;
		s32 count = 0;

		*first = g_count;

		for (s32 i = 0; i < g_count; i++)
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

	const char* title(s32 index) { return g_pages[g_rows[index].page]; }

	HSD_ImageDesc* icon(s32 index)
	{
		if (g_art == NULL || index >= g_count)
			return NULL;

		return g_art[index].icon;
	}

	HSD_ImageDesc* banner(s32 index)
	{
		if (g_art == NULL || index >= g_count)
			return NULL;

		return g_art[index].banner;
	}

	void load()
	{
		HSD_Archive* archive;

		if (g_loaded)
			return;

		g_loaded = true;

		Table* table = archive::open<Table>(kFile, kSymbol, archive);
		if (table == NULL)
			return;

		s32 count = table->count;
		if (count > kStages)
		{
			log::warn("stage list drops %d stages past %d", count - kStages, kStages);

			count = kStages;
		}

		s32 pages = table->pages < kPages ? table->pages : kPages;
		for (s32 i = 0; i < pages; i++)
		{
			memcpy(g_pages[i], table->names[i], kName);

			g_pages[i][kName - 1] = '\0';
		}

		for (s32 i = 0; i < count; i++)
		{
			g_rows[i] = table->rows[i];
			g_rows[i].name[kName - 1] = '\0';

			// the index is file name and save bit
			if (!vanilla(g_rows[i].base))
			{
				log::error("stage list refused, stage %d has base %d", i, g_rows[i].base);

				count = 0;
			}

			if (g_rows[i].page >= pages)
			{
				log::error("stage list refused, stage %d has page %d", i, g_rows[i].page);

				count = 0;
			}
		}

		g_count = count;

		archive::close(archive);

		log::info("stage list loaded %d stages", count);
	}

	// a soft reset never unloads the old archive
	void open(bool wanted)
	{
		g_archive = NULL;
		g_art = NULL;

		if (!wanted || g_count == 0)
			return;

		g_art = archive::open<Art>(kArt, kRoot, g_archive);
	}

	void close()
	{
		archive::close(g_archive);

		g_art = NULL;
	}
}
