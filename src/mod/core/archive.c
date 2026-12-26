#include "archive.h"

#include "heap.h"
#include "log.h"
#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbfile.h>
#include <sysdolphin/baselib/archive.h>

s32 modArchiveEntry(const char* file) { return DVDConvertPathToEntrynum(lbFileGetFullName(file)); }

bool modArchiveExists(const char* file) { return modArchiveEntry(file) != -1; }

// lbArchive_LoadArchive asserts and stops the game where this gives NULL
static HSD_Archive* load(const char* file)
{
	HSD_Archive* archive;
	void* data;
	size_t size;
	size_t length;

	if (!modArchiveExists(file))
	{
		modLogWarn("%s is not on the disc", file);
		return NULL;
	}

	size = OSRoundUp32B(lbFileGetSize(file));
	data = modHeapAlloc(size);
	archive = data != NULL ? modHeapAlloc(sizeof(HSD_Archive)) : NULL;

	if (archive == NULL)
	{
		modHeapFree(data);
		modLogError("no memory for %s, %d bytes", file, size);
		return NULL;
	}

	lbFile_8001668C(file, data, &length);
	if (HSD_ArchiveParse(archive, data, length) == -1)
	{
		modHeapFree(archive);
		modHeapFree(data);
		modLogError("%s is not an archive", file);
		return NULL;
	}

	modLogDebug("%s loaded, %d bytes", file, size);
	return archive;
}

void* modArchiveOpen(const char* file, const char* symbol, HSD_Archive** archive)
{
	void* table;

	*archive = load(file);
	if (*archive == NULL)
		return NULL;

	table = HSD_ArchiveGetPublicAddress(*archive, symbol);
	if (table == NULL)
	{
		modLogError("%s has no %s", file, symbol);
		modArchiveClose(archive);
	}

	return table;
}

void modArchiveClose(HSD_Archive** archive)
{
	if (*archive == NULL)
		return;

	lbArchive_80016EFC(*archive);
	*archive = NULL;
}
