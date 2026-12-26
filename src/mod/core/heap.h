#ifndef MOD_CORE_HEAP_H
#define MOD_CORE_HEAP_H

extern "C"
{
#include <Runtime/platform.h>
}

namespace heap
{
	void* alloc(size_t size);
	void free(void* block);
}

#endif
