#include "heap.h"

#include "interrupts.h"
#include "log.h"

extern "C"
{
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <sysdolphin/baselib/initialize.h>
}

namespace heap
{
	namespace
	{
		const size_t kReserve = 0x20000;

		void* take(size_t size)
		{
			interrupts::Guard guard;
			OSHeapHandle heap = HSD_GetHeap();
			void* block = OSAllocFromHeap(heap, size);

			if (block == NULL)
				return NULL;

			void* reserve = OSAllocFromHeap(heap, kReserve);
			if (reserve == NULL)
			{
				OSFreeToHeap(heap, block);
				return NULL;
			}

			OSFreeToHeap(heap, reserve);
			return block;
		}
	}

	void* alloc(size_t size)
	{
		void* block = take(size);

		if (block == NULL)
			log::debug("heap refused %d bytes", size);

		return block;
	}

	void free(void* block)
	{
		if (block == NULL)
			return;

		interrupts::Guard guard;

		OSFreeToHeap(HSD_GetHeap(), block);
	}
}
