#include "archive.h"

#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbfile.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/initialize.h>

/* the scene heap the game's own archives load into, taken without the assert
 * HSD_MemAlloc ends a failed allocation on */
static void* modArchive_Alloc(size_t size)
{
    bool enabled = OSDisableInterrupts();
    void* block = OSAllocFromHeap(HSD_GetHeap(), size);

    OSRestoreInterrupts(enabled);
    return block;
}

static void modArchive_Release(void* block)
{
    bool enabled;

    if (block == NULL) {
        return;
    }
    enabled = OSDisableInterrupts();
    OSFreeToHeap(HSD_GetHeap(), block);
    OSRestoreInterrupts(enabled);
}

bool modArchive_Exists(const char* file)
{
    return DVDConvertPathToEntrynum(lbFileGetFullName(file)) != -1;
}

/* every file the mod owns loads through here: a missing file, a heap too
 * full for it or a broken archive gives NULL and the feature stays off,
 * where lbArchive_LoadArchive asserts and stops the game */
HSD_Archive* modArchive_Load(const char* file)
{
    HSD_Archive* archive;
    void* data;
    size_t size;
    size_t length;

    if (!modArchive_Exists(file)) {
        return NULL;
    }
    size = OSRoundUp32B(lbFileGetSize(file));
    data = modArchive_Alloc(size);
    archive = data != NULL ? modArchive_Alloc(sizeof(HSD_Archive)) : NULL;
    if (archive == NULL) {
        modArchive_Release(data);
        OSReport("mod: no memory for %s, %d bytes\n", file, size);
        return NULL;
    }
    lbFile_8001668C(file, data, &length);
    if (HSD_ArchiveParse(archive, data, length) == -1) {
        modArchive_Release(archive);
        modArchive_Release(data);
        OSReport("mod: %s is not an archive\n", file);
        return NULL;
    }
    return archive;
}

/* the archive and its one table, both NULL when either is missing */
void* modArchive_Open(const char* file, const char* symbol,
                      HSD_Archive** archive)
{
    void* table;

    *archive = modArchive_Load(file);
    if (*archive == NULL) {
        return NULL;
    }
    table = HSD_ArchiveGetPublicAddress(*archive, symbol);
    if (table == NULL) {
        OSReport("mod: %s has no %s\n", file, symbol);
        modArchive_Close(archive);
    }
    return table;
}

void modArchive_Close(HSD_Archive** archive)
{
    if (*archive == NULL) {
        return;
    }
    lbArchive_80016EFC(*archive);
    *archive = NULL;
}
