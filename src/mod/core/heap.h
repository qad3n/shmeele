#ifndef MOD_HEAP_H
#define MOD_HEAP_H

#include <Runtime/platform.h>

void* modHeap_Alloc(size_t size);
void modHeap_Free(void* block);

#endif
