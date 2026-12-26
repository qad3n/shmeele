#ifndef MOD_CORE_ARCHIVE_H
#define MOD_CORE_ARCHIVE_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

s32 modArchiveEntry(const char* file);
bool modArchiveExists(const char* file);
void* modArchiveOpen(const char* file, const char* symbol, HSD_Archive** archive);
void modArchiveClose(HSD_Archive** archive);

#endif
