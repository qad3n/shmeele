#include "archive.h"

#include "heap.h"
#include "log.h"

extern "C"
{
#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbfile.h>
#include <sysdolphin/baselib/archive.h>
}

namespace archive
{
	s32 entry(const char* file) { return DVDConvertPathToEntrynum(lbFileGetFullName(file)); }

	bool exists(const char* file) { return entry(file) != -1; }

	namespace
	{
		// NULL where lbArchive_LoadArchive asserts
		HSD_Archive* load(const char* file)
		{
			size_t length;

			if (!exists(file))
			{
				log::warn("%s is not on the disc", file);
				return NULL;
			}

			size_t size = OSRoundUp32B(lbFileGetSize(file));
			void* data = heap::alloc(size);
			HSD_Archive* archive = data != NULL ? static_cast<HSD_Archive*>(heap::alloc(sizeof(HSD_Archive))) : NULL;

			if (archive == NULL)
			{
				heap::free(data);

				log::error("no memory for %s, %d bytes", file, size);
				return NULL;
			}

			lbFile_8001668C(file, data, &length);
			if (HSD_ArchiveParse(archive, static_cast<u8*>(data), length) == -1)
			{
				heap::free(archive);
				heap::free(data);

				log::error("%s is not an archive", file);
				return NULL;
			}

			log::debug("%s loaded, %d bytes", file, size);
			return archive;
		}
	}

	void* read(const char* file, const char* symbol, HSD_Archive*& archive)
	{
		archive = load(file);
		if (archive == NULL)
			return NULL;

		void* table = HSD_ArchiveGetPublicAddress(archive, symbol);
		if (table == NULL)
		{
			log::error("%s has no %s", file, symbol);

			close(archive);
		}

		return table;
	}

	void close(HSD_Archive*& archive)
	{
		if (archive == NULL)
			return;

		lbArchive_80016EFC(archive);

		archive = NULL;
	}
}
