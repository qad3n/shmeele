#include "costumelist.h"

#include <dolphin/os.h>
#include <melee/ft/ftdata.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/lb/lbaudio_ax.h>
#include <mod/core/archive.h>
#include <mod/core/vsrules.h>
#include <sysdolphin/baselib/archive.h>

/* every kind that takes a mod costume keeps its vanilla rows first, so this
 * holds the 127 vanilla rows of the kinds that take one plus every mod row
 * twice for the zelda and sheik or popo and nana pair */
#define MOD_COSTUME_POOL (127 + 2 * MOD_COSTUME_MAX)

typedef struct modCostumeList_Table {
    /* +0 */ s32 count;
    /* +4 */ modCostumeList_Row* rows;
} modCostumeList_Table;

/* a kind's vanilla tables and where its longer copies sit in the pool */
typedef struct modCostumeList_Kind {
    UnkCostumeStruct* costumes;
    Fighter_CostumeStrings* strings;
    s16 at;
    u8 vanilla; /* zero for a kind with no mod costume */
    u8 count;
} modCostumeList_Kind;

extern Fighter_CostumeStrings* ftData_803C2360[Ft_Kind_Max];

static const char modCostumeList_File[] = "MdCoList.dat";
static const char modCostumeList_Symbol[] = "modCostumeList";

/* rows are copied once so no scene has to keep the list archive */
static modCostumeList_Row modCostumeList_Rows[MOD_COSTUME_MAX];
static u8 modCostumeList_count;
static bool modCostumeList_loaded;
static UnkCostumeStruct modCostumeList_Costumes[MOD_COSTUME_POOL];
static Fighter_CostumeStrings modCostumeList_Strings[MOD_COSTUME_POOL];
static s32 modCostumeList_used;
static modCostumeList_Kind modCostumeList_Kinds[Ft_Kind_Max];
/* the longer tables are in only in the modes that offer the extra colors */
static bool modCostumeList_installed;

/* disc entry of an art file, -1 with no costumes or no file, art only
 * exists beside a list with costumes in it */
s32 modCostumeList_Entry(const char* file)
{
    if (modCostumeList_count == 0) {
        return -1;
    }
    return modArchive_Entry(file);
}

const modCostumeList_Row* modCostumeList_Get(s32 index)
{
    return &modCostumeList_Rows[index];
}

/* zelda and sheik share one select icon and so one costume list */
static u8 modCostumeList_Group(u8 ckind)
{
    return ckind == CKind_Seak ? CKind_Zelda : ckind;
}

/* the other kind behind the same select icon */
static s32 modCostumeList_Partner(s32 kind)
{
    switch (kind) {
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

/* row index for a slot of an icon, -1 when none, kind -1 takes any kind */
s32 modCostumeList_Find(u8 ckind, s32 kind, u8 slot)
{
    u8 group = modCostumeList_Group(ckind);
    s32 i;

    for (i = 0; i < modCostumeList_count; i++) {
        modCostumeList_Row* row = &modCostumeList_Rows[i];

        if (row->ckind == group && row->slot == slot &&
            (kind < 0 || row->kind == kind))
        {
            return i;
        }
    }
    return -1;
}

/* slots, not rows, since popo and nana fill one slot with two rows */
static s32 modCostumeList_GroupCount(u8 ckind)
{
    u8 group = modCostumeList_Group(ckind);
    s32 count = 0;
    s32 i;

    for (i = 0; i < modCostumeList_count; i++) {
        modCostumeList_Row* row = &modCostumeList_Rows[i];

        if (row->ckind == group &&
            modCostumeList_Find(group, -1, row->slot) == i)
        {
            count++;
        }
    }
    return count;
}

/* most extra slots any one select icon has */
s32 modCostumeList_Slots(void)
{
    s32 slots = 0;
    s32 i;

    for (i = 0; i < modCostumeList_count; i++) {
        s32 count = modCostumeList_GroupCount(modCostumeList_Rows[i].ckind);

        if (count > slots) {
            slots = count;
        }
    }
    return slots;
}

/* the select screen count, vanilla while the vanilla tables are in */
u8 modCostumeList_Colors(u8 ckind)
{
    u8 colors = gm_GetNumCostumesForCKind(ckind);

    if (colors == 0 || !modCostumeList_installed) {
        return colors;
    }
    return colors + modCostumeList_GroupCount(ckind);
}

/* row of a kind's own recolor in a slot, -1 when none */
static s32 modCostumeList_Own(s32 kind, s32 slot)
{
    s32 i;

    for (i = 0; i < modCostumeList_count; i++) {
        if (modCostumeList_Rows[i].kind == kind &&
            modCostumeList_Rows[i].slot == slot)
        {
            return i;
        }
    }
    return -1;
}

/* a slot past the kind's vanilla costumes, never while the vanilla tables
 * are in */
static bool modCostumeList_IsExtra(FighterKind kind, u32 costume)
{
    return modCostumeList_installed && kind < Ft_Kind_Max &&
           modCostumeList_Kinds[kind].vanilla != 0 &&
           costume >= modCostumeList_Kinds[kind].vanilla;
}

/* fighter tables are sized by the vanilla costumes, so a recolor reads the
 * rows of the costume whose shape it keeps */
u32 modCostumeList_Base(FighterKind kind, u32 costume)
{
    s32 row;

    if (!modCostumeList_IsExtra(kind, costume)) {
        return costume;
    }
    row = modCostumeList_Own(kind, costume);
    return row < 0 ? 0 : modCostumeList_Rows[row].base;
}

/* a vanilla costume reads the fighter's own color table */
GXColor* modCostumeList_Tint(FighterKind kind, u32 costume, GXColor* vanilla)
{
    s32 row;

    if (!modCostumeList_IsExtra(kind, costume)) {
        return &vanilla[costume];
    }
    row = modCostumeList_Own(kind, costume);
    return row < 0 ? &vanilla[0] : &modCostumeList_Rows[row].tint;
}

GXColor* modCostumeList_Outline(FighterKind kind, u32 costume,
                                GXColor* vanilla)
{
    s32 row;

    if (!modCostumeList_IsExtra(kind, costume)) {
        return vanilla;
    }
    row = modCostumeList_Own(kind, costume);
    return row < 0 ? vanilla : &modCostumeList_Rows[row].outline;
}

/* sound bank of the voice a recolor speaks with, zero for its own */
u8 modCostumeList_Voice(FighterKind kind, u32 costume)
{
    s32 row;

    if (!modCostumeList_IsExtra(kind, costume)) {
        return 0;
    }
    row = modCostumeList_Own(kind, costume);
    return row < 0 ? 0 : modCostumeList_Rows[row].voice;
}

/* jigglypuff's hat lives in each costume's own file under a per costume
 * symbol, so a recolor reads its base's symbol from its own file and skips
 * the vanilla cache that only has room for vanilla costumes */
HSD_Joint* modCostumeList_Hat(FighterKind kind, u32 costume, char** symbols,
                              HSD_Joint** cache)
{
    UnkCostumeStruct* list = CostumeListsForeachCharacter[kind].costume_list;
    u32 base = modCostumeList_Base(kind, costume);

    if (base != costume) {
        return HSD_ArchiveGetPublicAs(HSD_Joint, list[costume].x14_archive,
                                      symbols[base]);
    }
    if (cache[costume] == NULL) {
        cache[costume] = HSD_ArchiveGetPublicAs(
            HSD_Joint, list[costume].x14_archive, symbols[costume]);
    }
    return cache[costume];
}

/* icon frames are vanilla costume frames, the art swap draws the recolor */
s32 modCostumeList_Icon(CharacterKind ckind, s32 kind, s32 costume)
{
    s32 row;
    s32 own;

    if (ckind >= CKind_Playable_Count ||
        costume < gm_GetNumCostumesForCKind(ckind))
    {
        return costume;
    }
    own = -1;
    if (modCostumeList_Group(ckind) == CKind_Zelda) {
        own = kind == Ft_Kind_Seak ? Ft_Kind_Seak : Ft_Kind_Zelda;
    }
    row = modCostumeList_Find(ckind, own, costume);
    return row < 0 ? 0 : modCostumeList_Rows[row].base;
}

static bool modCostumeList_Supported(s32 kind)
{
    return kind >= 0 && kind < Ft_Kind_MasterH;
}

static bool modCostumeList_Valid(const modCostumeList_Row* row)
{
    u8 vanilla;

    if (!modCostumeList_Supported(row->kind) ||
        lbAudioAx_800230C8(row->voice, NULL, NULL) != 0)
    {
        return false;
    }
    vanilla = CostumeListsForeachCharacter[row->kind].numCostumes;
    /* the game's own costume loader asserts on a file the disc lacks */
    return row->base < vanilla && row->slot >= vanilla &&
           row->slot < MOD_COSTUME_MAX && modArchive_Exists(row->file);
}

static void modCostumeList_Unload(UnkCostumeStruct* costume)
{
    costume->joint = NULL;
    costume->x4 = NULL;
    costume->pad_x8 = 0;
    costume->x14_archive = NULL;
}

/* a kind without its own row in a slot wears its first vanilla costume */
static void modCostumeList_Fill(s32 kind, s32 slot, s32 at)
{
    s32 row = modCostumeList_Own(kind, slot);
    Fighter_CostumeStrings* vanilla = ftData_803C2360[kind];

    if (row < 0) {
        modCostumeList_Strings[at] = vanilla[0];
        return;
    }
    modCostumeList_Strings[at] = vanilla[modCostumeList_Rows[row].base];
    modCostumeList_Strings[at].dat_filename = modCostumeList_Rows[row].file;
}

/* builds the kind's longer tables in the pool and leaves the game's own in
 * place, modCostumeList_Install swaps them */
static void modCostumeList_Build(s32 kind, s32 extra)
{
    struct UnkCostumeList* list = &CostumeListsForeachCharacter[kind];
    modCostumeList_Kind* tables = &modCostumeList_Kinds[kind];
    u8 vanilla = list->numCostumes;
    s32 count = vanilla + extra;
    s32 at = modCostumeList_used;
    s32 i;

    if (tables->vanilla != 0) {
        return;
    }
    if (at + count > MOD_COSTUME_POOL) {
        OSReport("mod: costume pool full, kind %d keeps vanilla\n", kind);
        return;
    }
    for (i = 0; i < vanilla; i++) {
        modCostumeList_Strings[at + i] = ftData_803C2360[kind][i];
    }
    for (i = vanilla; i < count; i++) {
        modCostumeList_Fill(kind, i, at + i);
    }
    modCostumeList_used += count;
    tables->costumes = list->costume_list;
    tables->strings = ftData_803C2360[kind];
    tables->at = at;
    tables->vanilla = vanilla;
    tables->count = count;
}

/* the vanilla rows carry their loaded state across so nothing already in
 * memory moves, a mod row always starts unloaded */
static void modCostumeList_Install(s32 kind, bool extended)
{
    struct UnkCostumeList* list = &CostumeListsForeachCharacter[kind];
    modCostumeList_Kind* tables = &modCostumeList_Kinds[kind];
    UnkCostumeStruct* pool = &modCostumeList_Costumes[tables->at];
    s32 i;

    if (tables->vanilla == 0) {
        return;
    }
    if (!extended) {
        for (i = 0; i < tables->vanilla; i++) {
            tables->costumes[i] = pool[i];
        }
        list->costume_list = tables->costumes;
        ftData_803C2360[kind] = tables->strings;
        list->numCostumes = tables->vanilla;
        return;
    }
    for (i = 0; i < tables->vanilla; i++) {
        pool[i] = tables->costumes[i];
    }
    for (i = tables->vanilla; i < tables->count; i++) {
        modCostumeList_Unload(&pool[i]);
    }
    list->costume_list = pool;
    ftData_803C2360[kind] = &modCostumeList_Strings[tables->at];
    list->numCostumes = tables->count;
}

/* called when a game mode starts, before it preloads a fighter: every mode
 * but the ones that offer the extra colors runs on the game's own tables, so
 * its loaders and costume counts are vanilla */
void modCostumeList_Sync(u8 mode)
{
    bool extended = modCostumeList_count != 0 && modVsRules_AppliesMatch(mode);
    s32 kind;

    if (extended == modCostumeList_installed) {
        return;
    }
    modCostumeList_installed = extended;
    for (kind = 0; kind < Ft_Kind_Max; kind++) {
        modCostumeList_Install(kind, extended);
    }
    OSReport("mod: costume tables %s\n", extended ? "extended" : "vanilla");
}

static void modCostumeList_BuildAll(void)
{
    s32 i;

    for (i = 0; i < modCostumeList_count; i++) {
        modCostumeList_Row* row = &modCostumeList_Rows[i];
        s32 extra = modCostumeList_GroupCount(row->ckind);
        s32 partner = modCostumeList_Partner(row->kind);

        modCostumeList_Build(row->kind, extra);
        if (partner >= 0) {
            modCostumeList_Build(partner, extra);
        }
    }
}

static void modCostumeList_Copy(modCostumeList_Table* table)
{
    s32 count = table->count;
    s32 i;

    if (count > MOD_COSTUME_MAX) {
        OSReport("mod: costume list drops %d costumes past %d\n",
                 count - MOD_COSTUME_MAX, MOD_COSTUME_MAX);
        count = MOD_COSTUME_MAX;
    }
    for (i = 0; i < count; i++) {
        modCostumeList_Row* row = &modCostumeList_Rows[modCostumeList_count];

        *row = table->rows[i];
        row->file[MOD_COSTUME_FILE_SIZE - 1] = '\0';
        if (!modCostumeList_Valid(row)) {
            OSReport("mod: costume %s refused, kind %d slot %d\n", row->file,
                     row->kind, row->slot);
            continue;
        }
        modCostumeList_count++;
    }
}

/* the disc cannot change so one read serves the whole session, and the
 * tables are in before the select screen can offer a new slot */
void modCostumeList_Load(void)
{
    HSD_Archive* archive;
    modCostumeList_Table* table;

    if (modCostumeList_loaded) {
        return;
    }
    modCostumeList_loaded = true;
    table =
        modArchive_Open(modCostumeList_File, modCostumeList_Symbol, &archive);
    if (table == NULL) {
        return;
    }
    modCostumeList_Copy(table);
    modArchive_Close(&archive);
    modCostumeList_BuildAll();
    OSReport("mod: costume list loaded %d costumes\n", modCostumeList_count);
    modCostumeList_Sync(gm_GetCurrentGameMode());
}
