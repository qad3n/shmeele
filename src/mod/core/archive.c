#include "archive.h"

#include "heap.h"
#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbfile.h>
#include <sysdolphin/baselib/archive.h>

/* disc entry of a file, -1 when the disc lacks it */
s32 modArchive_Entry(const char* file)
{
    return DVDConvertPathToEntrynum(lbFileGetFullName(file));
}

bool modArchive_Exists(const char* file)
{
    return modArchive_Entry(file) != -1;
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
    data = modHeap_Alloc(size);
    archive = data != NULL ? modHeap_Alloc(sizeof(HSD_Archive)) : NULL;
    if (archive == NULL) {
        modHeap_Free(data);
        OSReport("mod: no memory for %s, %d bytes\n", file, size);
        return NULL;
    }
    lbFile_8001668C(file, data, &length);
    if (HSD_ArchiveParse(archive, data, length) == -1) {
        modHeap_Free(archive);
        modHeap_Free(data);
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
