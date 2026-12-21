#include "stagelist.h"

#include <dolphin/os.h>
#include <mod/core/archive.h>
#include <sysdolphin/baselib/archive.h>

typedef struct modStageList_Table {
    /* +0 */ s32 count;
    /* +4 */ modStageList_Row* rows;
} modStageList_Table;

typedef struct modStageList_Art {
    /* +0 */ HSD_ImageDesc* icon;
    /* +4 */ HSD_ImageDesc* banner;
} modStageList_Art;

static const char modStageList_File[] = "MdList.dat";
static const char modStageList_Symbol[] = "modStageList";
static const char modStageList_ArtFile[] = "MnSlMod.dat";
static const char modStageList_ArtSymbol[] = "modStageArt";

/* rows are copied once so no scene has to keep the list archive */
static modStageList_Row modStageList_Rows[MOD_STAGE_MAX];
static u8 modStageList_count;
static bool modStageList_loaded;
static HSD_Archive* modStageList_archive;
static modStageList_Art* modStageList_art;

s32 modStageList_Count(void)
{
    return modStageList_count;
}

StKind modStageList_Kind(s32 index)
{
    return MOD_STAGE_KIND_FIRST + index;
}

/* -1 for every id outside the mod range */
s32 modStageList_Index(StKind kind)
{
    s32 index = kind - MOD_STAGE_KIND_FIRST;

    if (index < 0 || index >= MOD_STAGE_MAX) {
        return -1;
    }
    return index;
}

static bool modStageList_IsVanilla(s32 kind)
{
    return kind >= 0 && kind < MOD_STAGE_KIND_FIRST;
}

const modStageList_Row* modStageList_Find(StKind kind)
{
    s32 index = modStageList_Index(kind);

    if (index < 0 || index >= modStageList_count) {
        return NULL;
    }
    return &modStageList_Rows[index];
}

const char* modStageList_Name(s32 index)
{
    return modStageList_Rows[index].name;
}

HSD_ImageDesc* modStageList_Icon(s32 index)
{
    if (modStageList_art == NULL || index >= modStageList_count) {
        return NULL;
    }
    return modStageList_art[index].icon;
}

HSD_ImageDesc* modStageList_Banner(s32 index)
{
    if (modStageList_art == NULL || index >= modStageList_count) {
        return NULL;
    }
    return modStageList_art[index].banner;
}

/* the disc cannot change so one read serves the whole session */
void modStageList_Load(void)
{
    HSD_Archive* archive;
    modStageList_Table* table;
    s32 count;
    s32 i;

    if (modStageList_loaded) {
        return;
    }
    modStageList_loaded = true;
    table = modArchive_Open(modStageList_File, modStageList_Symbol, &archive);
    if (table == NULL) {
        return;
    }
    count = table->count;
    if (count > MOD_STAGE_MAX) {
        OSReport("mod: stage list drops %d stages past %d\n",
                 count - MOD_STAGE_MAX, MOD_STAGE_MAX);
        count = MOD_STAGE_MAX;
    }
    for (i = 0; i < count; i++) {
        modStageList_Rows[i] = table->rows[i];
        modStageList_Rows[i].name[MOD_STAGE_NAME_SIZE - 1] = '\0';
        /* a stage's index is its file name and save bit so a bad row cannot
         * be dropped alone, and its base indexes the game's stage tables */
        if (!modStageList_IsVanilla(modStageList_Rows[i].base)) {
            OSReport("mod: stage list refused, stage %d has base %d\n", i,
                     modStageList_Rows[i].base);
            count = 0;
        }
    }
    modStageList_count = count;
    modArchive_Close(&archive);
    OSReport("mod: stage list loaded %d stages\n", count);
}

/* called once per stage select scene: a scene left by a soft reset never
 * unloads, and its heap is gone, so an old archive is dropped and not freed */
void modStageList_LoadArt(bool wanted)
{
    modStageList_archive = NULL;
    modStageList_art = NULL;
    if (!wanted || modStageList_count == 0) {
        return;
    }
    modStageList_art = modArchive_Open(
        modStageList_ArtFile, modStageList_ArtSymbol, &modStageList_archive);
}

void modStageList_UnloadArt(void)
{
    modArchive_Close(&modStageList_archive);
    modStageList_art = NULL;
}
