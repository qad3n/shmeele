#ifndef MOD_CORE_ARCHIVE_H
#define MOD_CORE_ARCHIVE_H

extern "C"
{
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>
}

namespace archive
{
	s32 entry(const char* file);
	bool exists(const char* file);
	void* read(const char* file, const char* symbol, HSD_Archive*& archive);
	void close(HSD_Archive*& archive);

	template <typename T> inline T* open(const char* file, const char* symbol, HSD_Archive*& archive) { return static_cast<T*>(read(file, symbol, archive)); }
}

#endif
