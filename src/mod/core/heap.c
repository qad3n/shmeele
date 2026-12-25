#include "heap.h"

#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <sysdolphin/baselib/initialize.h>

/* one free block of this size always stays behind for the game */
#define GAME_RESERVE 0x20000

/* takes scene heap memory only while the game keeps its reserve since the
 * game's own allocations stop on an assert when the heap is full */
void* modHeap_Alloc(size_t size)
{
    bool enabled = OSDisableInterrupts();
    OSHeapHandle heap = HSD_GetHeap();
    void* block = OSAllocFromHeap(heap, size);
    void* reserve;

    if (block != NULL) {
        reserve = OSAllocFromHeap(heap, GAME_RESERVE);
        if (reserve != NULL) {
            OSFreeToHeap(heap, reserve);
        } else {
            OSFreeToHeap(heap, block);
            block = NULL;
        }
    }
    OSRestoreInterrupts(enabled);
    return block;
}

void modHeap_Free(void* block)
{
    bool enabled;

    if (block == NULL) {
        return;
    }
    enabled = OSDisableInterrupts();
    OSFreeToHeap(HSD_GetHeap(), block);
    OSRestoreInterrupts(enabled);
}
