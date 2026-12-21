#ifndef MOD_CORE_ARCHIVE_H
#define MOD_CORE_ARCHIVE_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

bool modArchive_Exists(const char* file);
HSD_Archive* modArchive_Load(const char* file);
void* modArchive_Open(const char* file, const char* symbol,
                      HSD_Archive** archive);
void modArchive_Close(HSD_Archive** archive);

#endif
