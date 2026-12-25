#ifndef MOD_ARCHIVE_H
#define MOD_ARCHIVE_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

s32 modArchive_Entry(const char* file);
bool modArchive_Exists(const char* file);
HSD_Archive* modArchive_Load(const char* file);
void* modArchive_Open(const char* file, const char* symbol,
                      HSD_Archive** archive);
void modArchive_Close(HSD_Archive** archive);

#endif
