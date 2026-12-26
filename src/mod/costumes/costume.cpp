#include "costume.h"

#include "voice.h"
#include <mod/core/archive.h>
#include <mod/core/log.h>
#include <mod/core/versus.h>

extern "C"
{
#include <string.h>

#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <melee/ft/ftdata.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1601.h>
#include <melee/lb/lbaudio_ax.h>
#include <sysdolphin/baselib/archive.h>

	extern Fighter_CostumeStrings* ftData_803C2360[Ft_Kind_Max];
}

namespace costume
{
	namespace
	{
		// results screen ids are 6 bits
		const s32 kSlots = 64;
		const s32 kPrio = 2;
		const s32 kAlign = 32;

		struct Table
		{
			/* +0 */ s32 count;
			/* +4 */ Row* rows;
		};

		struct Icon
		{
			// fighter of the icon's first list row
			u8 kind;

			// zero for an icon with no mod costume
			u8 extra;
		};

		struct Kind
		{
			UnkCostumeStruct* costumes;
			Fighter_CostumeStrings* strings;

			struct
			{
				UnkCostumeStruct* costumes;
				Fighter_CostumeStrings* strings;
			} grown;

			// list row of each mod slot or negative
			s16* rows;

			// zero for a kind with no mod costume
			u8 vanilla;
			u8 count;
		};

		const char kFile[] = "MdCoList.dat";
		const char kSymbol[] = "costumeList";

		Row* g_rows;
		s32 g_count;
		Icon g_icons[CKind_Playable_Count];
		Kind g_kinds[Ft_Kind_Max];
		bool g_installed;

		u8 family(u8 ckind) { return ckind == CKind_Seak ? CKind_Zelda : ckind; }

		s32 twin(s32 kind)
		{
			switch (kind)
			{
				case Ft_Kind_Zelda:
					return Ft_Kind_Seak;

				case Ft_Kind_Seak:
					return Ft_Kind_Zelda;

				case Ft_Kind_Popo:
					return Ft_Kind_Nana;

				case Ft_Kind_Nana:
					return Ft_Kind_Popo;

				default:
					return -1;
			}
		}

		bool supported(s32 kind) { return kind >= 0 && kind < Ft_Kind_MasterH; }

		s32 seek(s32 kind, s32 slot)
		{
			if (!supported(kind))
				return -1;

			Kind* tables = &g_kinds[kind];
			if (slot < tables->vanilla || slot >= tables->count)
				return -1;

			return tables->rows[slot - tables->vanilla];
		}

		bool modded(FighterKind kind, u32 costume) { return g_installed && kind < Ft_Kind_Max && g_kinds[kind].vanilla != 0 && costume >= g_kinds[kind].vanilla; }

		bool valid(const Row* row)
		{
			if (!supported(row->kind) || row->ckind >= CKind_Playable_Count || !voice::known(row->voice))
				return false;

			u8 vanilla = CostumeListsForeachCharacter[row->kind].numCostumes;

			// the vanilla loader asserts on missing files
			return row->base < vanilla && row->slot >= vanilla && row->slot < kSlots && archive::exists(row->file);
		}

		void unload(UnkCostumeStruct* costume)
		{
			costume->joint = NULL;
			costume->x4 = NULL;
			costume->pad_x8 = 0;
			costume->x14_archive = NULL;
		}

		// empty slots wear the first vanilla costume
		void fill(s32 kind)
		{
			Kind* tables = &g_kinds[kind];

			for (s32 slot = 0; slot < tables->vanilla; slot++)
				tables->grown.strings[slot] = tables->strings[slot];

			for (s32 slot = tables->vanilla; slot < tables->count; slot++)
			{
				s32 row = seek(kind, slot);

				if (row < 0)
				{
					tables->grown.strings[slot] = tables->strings[0];
					continue;
				}

				tables->grown.strings[slot] = tables->strings[g_rows[row].base];
				tables->grown.strings[slot].dat_filename = g_rows[row].file;
			}
		}

		// vanilla rows carry their loaded state
		void install(s32 kind, bool extended)
		{
			struct UnkCostumeList* list = &CostumeListsForeachCharacter[kind];
			Kind* tables = &g_kinds[kind];
			UnkCostumeStruct* pool = tables->grown.costumes;

			if (tables->vanilla == 0)
				return;

			if (!extended)
			{
				for (s32 i = 0; i < tables->vanilla; i++)
					tables->costumes[i] = pool[i];

				list->costume_list = tables->costumes;
				ftData_803C2360[kind] = tables->strings;
				list->numCostumes = tables->vanilla;
				return;
			}

			for (s32 i = 0; i < tables->vanilla; i++)
				pool[i] = tables->costumes[i];

			for (s32 i = tables->vanilla; i < tables->count; i++)
				unload(&pool[i]);

			list->costume_list = pool;
			ftData_803C2360[kind] = tables->grown.strings;
			list->numCostumes = tables->count;
		}

		void measure(s32 kind, s32 extra)
		{
			Kind* tables = &g_kinds[kind];

			tables->costumes = CostumeListsForeachCharacter[kind].costume_list;
			tables->strings = ftData_803C2360[kind];
			tables->vanilla = CostumeListsForeachCharacter[kind].numCostumes;
			tables->count = tables->vanilla + extra;
		}

		// both fighters of an icon get every slot
		void survey()
		{
			for (s32 i = 0; i < g_count; i++)
			{
				Row* row = &g_rows[i];
				Icon* icon = &g_icons[family(row->ckind)];
				s32 extra = row->slot + 1 - CostumeListsForeachCharacter[row->kind].numCostumes;

				if (icon->extra == 0)
					icon->kind = row->kind;
				if (extra > icon->extra)
					icon->extra = extra;
			}

			for (s32 i = 0; i < CKind_Playable_Count; i++)
			{
				Icon* icon = &g_icons[i];
				s32 partner = twin(icon->kind);

				if (icon->extra == 0)
					continue;

				measure(icon->kind, icon->extra);

				if (partner >= 0)
					measure(partner, icon->extra);
			}
		}

		void index()
		{
			for (s32 i = 0; i < g_count; i++)
			{
				Kind* tables = &g_kinds[g_rows[i].kind];
				s32 slot = g_rows[i].slot - tables->vanilla;

				// rows under another fighter's icon have no table
				if (g_rows[i].slot < tables->count && tables->rows[slot] < 0)
					tables->rows[slot] = i;
			}
		}

		void extend()
		{
			Fighter_CostumeStrings* strings;
			s16* rows;
			s32 count = 0;
			s32 extra = 0;

			survey();

			for (s32 kind = 0; kind < Ft_Kind_Max; kind++)
			{
				count += g_kinds[kind].count;
				extra += g_kinds[kind].count - g_kinds[kind].vanilla;
			}

			UnkCostumeStruct* costumes = static_cast<UnkCostumeStruct*>(OSAllocFromArenaLo(count * (sizeof(*costumes) + sizeof(*strings)) + extra * sizeof(*rows), kAlign));
			strings = reinterpret_cast<Fighter_CostumeStrings*>(costumes + count);
			rows = reinterpret_cast<s16*>(strings + count);

			memset(rows, -1, extra * sizeof(*rows));

			for (s32 kind = 0; kind < Ft_Kind_Max; kind++)
			{
				Kind* tables = &g_kinds[kind];

				tables->grown.costumes = costumes;
				tables->grown.strings = strings;
				tables->rows = rows;
				costumes += tables->count;
				strings += tables->count;
				rows += tables->count - tables->vanilla;
			}

			index();

			for (s32 kind = 0; kind < Ft_Kind_Max; kind++)
				fill(kind);
		}

		void filter(Table* table)
		{
			g_rows = table->rows;

			for (s32 i = 0; i < table->count; i++)
			{
				Row* row = &table->rows[i];

				row->file[kName - 1] = '\0';

				if (!valid(row))
				{
					log::warn("costume %s refused, kind %d slot %d", row->file, row->kind, row->slot);
					continue;
				}

				g_rows[g_count++] = *row;
			}
		}

		Table* load()
		{
			DVDFileInfo file;
			HSD_Archive archive;
			s32 entry = archive::entry(kFile);

			if (entry == -1 || !DVDFastOpen(entry, &file))
			{
				log::info("no costume list on the disc");
				return NULL;
			}

			s32 size = OSRoundUp32B(file.length);
			void* data = OSAllocFromArenaLo(size, kAlign);

			if (DVDReadPrio(&file, data, size, 0, kPrio) < 0 || HSD_ArchiveParse(&archive, static_cast<u8*>(data), file.length) == -1)
			{
				log::error("%s does not read", kFile);
				return NULL;
			}

			Table* table = static_cast<Table*>(HSD_ArchiveGetPublicAddress(&archive, kSymbol));
			if (table == NULL || table->count > size / static_cast<s32>(sizeof(Row)))
			{
				log::error("%s has no whole %s", kFile, kSymbol);
				return NULL;
			}

			return table;
		}
	}

	s32 entry(const char* file)
	{
		if (g_count == 0)
			return -1;

		s32 entry = archive::entry(file);
		if (entry == -1)
			log::warn("%s is not on the disc", file);

		return entry;
	}

	const Row* row(s32 index) { return &g_rows[index]; }

	s32 partner(s32 index) { return seek(twin(g_rows[index].kind), g_rows[index].slot); }

	// negative kind takes the slot's first row
	s32 find(u8 ckind, s32 kind, u8 slot)
	{
		u8 group = family(ckind);

		if (kind >= 0)
			return seek(kind, slot);
		if (group >= CKind_Playable_Count || g_icons[group].extra == 0)
			return -1;

		s32 own = seek(g_icons[group].kind, slot);
		s32 partner = seek(twin(g_icons[group].kind), slot);

		if (own < 0 || (partner >= 0 && partner < own))
			return partner;

		return own;
	}

	s32 slots()
	{
		s32 slots = 0;

		for (s32 i = 0; i < CKind_Playable_Count; i++)
		{
			if (g_icons[i].extra > slots)
				slots = g_icons[i].extra;
		}

		return slots;
	}

	u8 colors(u8 ckind)
	{
		u8 colors = gm_GetNumCostumesForCKind(ckind);

		if (colors == 0 || !g_installed)
			return colors;

		return colors + g_icons[family(ckind)].extra;
	}

	// fighter tables only cover vanilla costumes
	u32 base(FighterKind kind, u32 costume)
	{
		if (!modded(kind, costume))
			return costume;

		s32 row = seek(kind, costume);
		return row < 0 ? 0 : g_rows[row].base;
	}

	GXColor* tint(FighterKind kind, u32 costume, GXColor* vanilla)
	{
		if (!modded(kind, costume))
			return &vanilla[costume];

		s32 row = seek(kind, costume);
		return row < 0 ? &vanilla[0] : &g_rows[row].tint;
	}

	GXColor* outline(FighterKind kind, u32 costume, GXColor* vanilla)
	{
		if (!modded(kind, costume))
			return vanilla;

		s32 row = seek(kind, costume);
		return row < 0 ? vanilla : &g_rows[row].outline;
	}

	u8 voice(FighterKind kind, u32 costume)
	{
		if (!modded(kind, costume))
			return 0;

		s32 row = seek(kind, costume);
		return row < 0 ? 0 : g_rows[row].voice;
	}

	// the cache only holds vanilla costumes
	HSD_Joint* hat(FighterKind kind, u32 costume, char** symbols, HSD_Joint** cache)
	{
		UnkCostumeStruct* list = CostumeListsForeachCharacter[kind].costume_list;
		u32 wear = base(kind, costume);

		if (wear != costume)
			return HSD_ArchiveGetPublicAs(HSD_Joint, list[costume].x14_archive, symbols[wear]);

		if (cache[costume] == NULL)
			cache[costume] = HSD_ArchiveGetPublicAs(HSD_Joint, list[costume].x14_archive, symbols[costume]);

		return cache[costume];
	}

	s32 icon(CharacterKind ckind, s32 kind, s32 costume)
	{
		if (ckind >= CKind_Playable_Count || costume < gm_GetNumCostumesForCKind(ckind))
			return costume;

		s32 own = -1;

		if (family(ckind) == CKind_Zelda)
			own = kind == Ft_Kind_Seak ? Ft_Kind_Seak : Ft_Kind_Zelda;

		s32 row = find(ckind, own, costume);
		return row < 0 ? 0 : g_rows[row].base;
	}

	// runs before the mode preloads a fighter
	void sync(u8 mode)
	{
		bool extended = g_count != 0 && versus::match(mode);

		if (extended == g_installed)
			return;

		g_installed = extended;

		for (s32 kind = 0; kind < Ft_Kind_Max; kind++)
			install(kind, extended);

		log::debug("costume tables %s", extended ? "extended" : "vanilla");
	}

	// runs before the game splits its memory
	void boot()
	{
		Table* table = load();

		if (table == NULL)
			return;

		filter(table);

		extend();

		log::info("costume list loaded %d costumes", g_count);
	}
}
