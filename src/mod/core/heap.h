#ifndef MOD_CORE_HEAP_H
#define MOD_CORE_HEAP_H

#include <Runtime/platform.h>

void* modHeapAlloc(size_t size);
void modHeapFree(void* block);

#endif
