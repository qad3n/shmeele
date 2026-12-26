#include "heap.h"

#include "log.h"
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <sysdolphin/baselib/initialize.h>

// the game asserts on a full heap so this much always stays free for it
#define kReserve 0x20000

void* modHeapAlloc(size_t size)
{
	bool enabled = OSDisableInterrupts();
	OSHeapHandle heap = HSD_GetHeap();
	void* block = OSAllocFromHeap(heap, size);

	if (block != NULL)
	{
		void* reserve = OSAllocFromHeap(heap, kReserve);

		if (reserve != NULL)
			OSFreeToHeap(heap, reserve);
		else
		{
			OSFreeToHeap(heap, block);
			block = NULL;
		}
	}

	OSRestoreInterrupts(enabled);

	if (block == NULL)
		modLogDebug("heap refused %d bytes", size);

	return block;
}

void modHeapFree(void* block)
{
	bool enabled;

	if (block == NULL)
		return;

	enabled = OSDisableInterrupts();
	OSFreeToHeap(HSD_GetHeap(), block);
	OSRestoreInterrupts(enabled);
}
