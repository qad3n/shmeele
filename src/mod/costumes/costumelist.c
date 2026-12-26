#include "costumelist.h"

#include <string.h>

#include "costumevoice.h"
#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <melee/ft/ftdata.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1601.h>
#include <melee/lb/lbaudio_ax.h>
#include <mod/core/archive.h>
#include <mod/core/log.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/archive.h>

// the result screen keeps a costume id in 6 bits
#define kSlotMax 64
#define kReadPrio 2
#define kArenaAlign 32

typedef struct Table
{
	/* +0 */ s32 count;
	/* +4 */ CostumeRow* rows;
} Table;

typedef struct Icon
{
	// fighter of the icon's first list row
	u8 kind;

	// zero for an icon with no mod costume
	u8 extra;
} Icon;

typedef struct KindTables
{
	// the game's own tables
	UnkCostumeStruct* costumes;
	Fighter_CostumeStrings* strings;

	// longer copies that hold the mod slots too
	UnkCostumeStruct* longCostumes;
	Fighter_CostumeStrings* longStrings;

	// list row of each mod slot, negative for none
	s16* rows;

	// zero for a kind with no mod costume
	u8 vanilla;
	u8 count;
} KindTables;

extern Fighter_CostumeStrings* ftData_803C2360[Ft_Kind_Max];

static const char kFile[] = "MdCoList.dat";
static const char kSymbol[] = "modCostumeList";

static CostumeRow* g_rows;
static s32 g_count;
static Icon g_icons[CKind_Playable_Count];
static KindTables g_kinds[Ft_Kind_Max];
static bool g_installed;

// zelda and sheik share one select icon and so one costume list
static u8 groupOf(u8 ckind) { return ckind == CKind_Seak ? CKind_Zelda : ckind; }

static s32 partnerOf(s32 kind)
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

static bool supported(s32 kind) { return kind >= 0 && kind < Ft_Kind_MasterH; }

static s32 findOwn(s32 kind, s32 slot)
{
	KindTables* tables;

	if (!supported(kind))
		return -1;

	tables = &g_kinds[kind];
	if (slot < tables->vanilla || slot >= tables->count)
		return -1;

	return tables->rows[slot - tables->vanilla];
}

static bool modded(FighterKind kind, u32 costume) { return g_installed && kind < Ft_Kind_Max && g_kinds[kind].vanilla != 0 && costume >= g_kinds[kind].vanilla; }

static bool valid(const CostumeRow* row)
{
	u8 vanilla;

	if (!supported(row->kind) || row->ckind >= CKind_Playable_Count || !modCostumeVoiceKnown(row->voice))
		return false;

	vanilla = CostumeListsForeachCharacter[row->kind].numCostumes;

	// the game's own costume loader asserts on a file the disc lacks
	return row->base < vanilla && row->slot >= vanilla && row->slot < kSlotMax && modArchiveExists(row->file);
}

static void unload(UnkCostumeStruct* costume)
{
	costume->joint = NULL;
	costume->x4 = NULL;
	costume->pad_x8 = 0;
	costume->x14_archive = NULL;
}

// a kind without its own row in a slot wears its first vanilla costume
static void fill(s32 kind)
{
	KindTables* tables = &g_kinds[kind];
	s32 slot;

	for (slot = 0; slot < tables->vanilla; slot++)
		tables->longStrings[slot] = tables->strings[slot];

	for (slot = tables->vanilla; slot < tables->count; slot++)
	{
		s32 row = findOwn(kind, slot);

		if (row < 0)
		{
			tables->longStrings[slot] = tables->strings[0];
			continue;
		}

		tables->longStrings[slot] = tables->strings[g_rows[row].base];
		tables->longStrings[slot].dat_filename = g_rows[row].file;
	}
}

// vanilla rows carry their loaded state across so nothing already in memory moves
static void install(s32 kind, bool extended)
{
	struct UnkCostumeList* list = &CostumeListsForeachCharacter[kind];
	KindTables* tables = &g_kinds[kind];
	UnkCostumeStruct* pool = tables->longCostumes;
	s32 i;

	if (tables->vanilla == 0)
		return;

	if (!extended)
	{
		for (i = 0; i < tables->vanilla; i++)
			tables->costumes[i] = pool[i];

		list->costume_list = tables->costumes;
		ftData_803C2360[kind] = tables->strings;
		list->numCostumes = tables->vanilla;
		return;
	}

	for (i = 0; i < tables->vanilla; i++)
		pool[i] = tables->costumes[i];

	for (i = tables->vanilla; i < tables->count; i++)
		unload(&pool[i]);

	list->costume_list = pool;
	ftData_803C2360[kind] = tables->longStrings;
	list->numCostumes = tables->count;
}

static void measure(s32 kind, s32 extra)
{
	KindTables* tables = &g_kinds[kind];

	tables->costumes = CostumeListsForeachCharacter[kind].costume_list;
	tables->strings = ftData_803C2360[kind];
	tables->vanilla = CostumeListsForeachCharacter[kind].numCostumes;
	tables->count = tables->vanilla + extra;
}

// both fighters of an icon get every slot of it
static void measureIcons(void)
{
	s32 i;

	for (i = 0; i < g_count; i++)
	{
		CostumeRow* row = &g_rows[i];
		Icon* icon = &g_icons[groupOf(row->ckind)];
		s32 extra = row->slot + 1 - CostumeListsForeachCharacter[row->kind].numCostumes;

		if (icon->extra == 0)
			icon->kind = row->kind;
		if (extra > icon->extra)
			icon->extra = extra;
	}

	for (i = 0; i < CKind_Playable_Count; i++)
	{
		Icon* icon = &g_icons[i];
		s32 partner = partnerOf(icon->kind);

		if (icon->extra == 0)
			continue;

		measure(icon->kind, icon->extra);

		if (partner >= 0)
			measure(partner, icon->extra);
	}
}

static void index(void)
{
	s32 i;

	for (i = 0; i < g_count; i++)
	{
		KindTables* tables = &g_kinds[g_rows[i].kind];
		s32 slot = g_rows[i].slot - tables->vanilla;

		// a row whose icon belongs to another fighter has no table
		if (g_rows[i].slot < tables->count && tables->rows[slot] < 0)
			tables->rows[slot] = i;
	}
}

static void extend(void)
{
	UnkCostumeStruct* costumes;
	Fighter_CostumeStrings* strings;
	s16* rows;
	s32 count = 0;
	s32 extra = 0;
	s32 kind;

	measureIcons();

	for (kind = 0; kind < Ft_Kind_Max; kind++)
	{
		count += g_kinds[kind].count;
		extra += g_kinds[kind].count - g_kinds[kind].vanilla;
	}

	costumes = OSAllocFromArenaLo(count * (sizeof(*costumes) + sizeof(*strings)) + extra * sizeof(*rows), kArenaAlign);
	strings = (Fighter_CostumeStrings*)(costumes + count);
	rows = (s16*)(strings + count);
	memset(rows, -1, extra * sizeof(*rows));

	for (kind = 0; kind < Ft_Kind_Max; kind++)
	{
		KindTables* tables = &g_kinds[kind];

		tables->longCostumes = costumes;
		tables->longStrings = strings;
		tables->rows = rows;
		costumes += tables->count;
		strings += tables->count;
		rows += tables->count - tables->vanilla;
	}

	index();

	for (kind = 0; kind < Ft_Kind_Max; kind++)
		fill(kind);
}

// keeps the good rows in place
static void filter(Table* table)
{
	s32 i;

	g_rows = table->rows;

	for (i = 0; i < table->count; i++)
	{
		CostumeRow* row = &table->rows[i];

		row->file[kCostumeFileSize - 1] = '\0';

		if (!valid(row))
		{
			modLogWarn("costume %s refused, kind %d slot %d", row->file, row->kind, row->slot);
			continue;
		}

		g_rows[g_count++] = *row;
	}
}

static Table* load(void)
{
	DVDFileInfo file;
	HSD_Archive archive;
	Table* table;
	void* data;
	s32 entry = modArchiveEntry(kFile);
	s32 size;

	if (entry == -1 || !DVDFastOpen(entry, &file))
	{
		modLogInfo("no costume list on the disc");
		return NULL;
	}

	size = OSRoundUp32B(file.length);
	data = OSAllocFromArenaLo(size, kArenaAlign);

	if (DVDReadPrio(&file, data, size, 0, kReadPrio) < 0 || HSD_ArchiveParse(&archive, data, file.length) == -1)
	{
		modLogError("%s does not read", kFile);
		return NULL;
	}

	table = HSD_ArchiveGetPublicAddress(&archive, kSymbol);
	if (table == NULL || table->count > size / (s32)sizeof(CostumeRow))
	{
		modLogError("%s has no whole %s", kFile, kSymbol);
		return NULL;
	}

	return table;
}

s32 modCostumeListEntry(const char* file)
{
	s32 entry;

	if (g_count == 0)
		return -1;

	entry = modArchiveEntry(file);
	if (entry == -1)
		modLogWarn("%s is not on the disc", file);

	return entry;
}

const CostumeRow* modCostumeListRow(s32 index) { return &g_rows[index]; }

// row of the icon's other fighter in the same slot
s32 modCostumeListPartner(s32 index) { return findOwn(partnerOf(g_rows[index].kind), g_rows[index].slot); }

// a negative kind takes the slot's first row
s32 modCostumeListFind(u8 ckind, s32 kind, u8 slot)
{
	u8 group = groupOf(ckind);
	s32 own;
	s32 partner;

	if (kind >= 0)
		return findOwn(kind, slot);
	if (group >= CKind_Playable_Count || g_icons[group].extra == 0)
		return -1;

	own = findOwn(g_icons[group].kind, slot);
	partner = findOwn(partnerOf(g_icons[group].kind), slot);

	if (own < 0 || (partner >= 0 && partner < own))
		return partner;

	return own;
}

s32 modCostumeListSlots(void)
{
	s32 slots = 0;
	s32 i;

	for (i = 0; i < CKind_Playable_Count; i++)
	{
		if (g_icons[i].extra > slots)
			slots = g_icons[i].extra;
	}

	return slots;
}

u8 modCostumeListColors(u8 ckind)
{
	u8 colors = gm_GetNumCostumesForCKind(ckind);

	if (colors == 0 || !g_installed)
		return colors;

	return colors + g_icons[groupOf(ckind)].extra;
}

// fighter tables are sized by the vanilla costumes so a recolor reads the rows of its base
u32 modCostumeListBase(FighterKind kind, u32 costume)
{
	s32 row;

	if (!modded(kind, costume))
		return costume;

	row = findOwn(kind, costume);
	return row < 0 ? 0 : g_rows[row].base;
}

GXColor* modCostumeListTint(FighterKind kind, u32 costume, GXColor* vanilla)
{
	s32 row;

	if (!modded(kind, costume))
		return &vanilla[costume];

	row = findOwn(kind, costume);
	return row < 0 ? &vanilla[0] : &g_rows[row].tint;
}

GXColor* modCostumeListOutline(FighterKind kind, u32 costume, GXColor* vanilla)
{
	s32 row;

	if (!modded(kind, costume))
		return vanilla;

	row = findOwn(kind, costume);
	return row < 0 ? vanilla : &g_rows[row].outline;
}

u8 modCostumeListVoice(FighterKind kind, u32 costume)
{
	s32 row;

	if (!modded(kind, costume))
		return 0;

	row = findOwn(kind, costume);
	return row < 0 ? 0 : g_rows[row].voice;
}

// the vanilla cache only has room for vanilla costumes so a recolor skips it
HSD_Joint* modCostumeListHat(FighterKind kind, u32 costume, char** symbols, HSD_Joint** cache)
{
	UnkCostumeStruct* list = CostumeListsForeachCharacter[kind].costume_list;
	u32 base = modCostumeListBase(kind, costume);

	if (base != costume)
		return HSD_ArchiveGetPublicAs(HSD_Joint, list[costume].x14_archive, symbols[base]);

	if (cache[costume] == NULL)
		cache[costume] = HSD_ArchiveGetPublicAs(HSD_Joint, list[costume].x14_archive, symbols[costume]);

	return cache[costume];
}

s32 modCostumeListIcon(CharacterKind ckind, s32 kind, s32 costume)
{
	s32 row;
	s32 own;

	if (ckind >= CKind_Playable_Count || costume < gm_GetNumCostumesForCKind(ckind))
		return costume;

	own = -1;

	if (groupOf(ckind) == CKind_Zelda)
		own = kind == Ft_Kind_Seak ? Ft_Kind_Seak : Ft_Kind_Zelda;

	row = modCostumeListFind(ckind, own, costume);
	return row < 0 ? 0 : g_rows[row].base;
}

// has to run before the mode preloads a fighter
void modCostumeListSync(u8 mode)
{
	bool extended = g_count != 0 && modVsRulesAppliesMatch(mode);
	s32 kind;

	if (extended == g_installed)
		return;

	g_installed = extended;

	for (kind = 0; kind < Ft_Kind_Max; kind++)
		install(kind, extended);

	modLogDebug("costume tables %s", extended ? "extended" : "vanilla");
}

// runs before the game splits its memory so the tables fit the list and last the session
void modCostumeListBoot(void)
{
	Table* table = load();

	if (table == NULL)
		return;

	filter(table);
	extend();
	modLogInfo("costume list loaded %d costumes", g_count);
}
