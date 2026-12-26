#ifndef MOD_CORE_INTERRUPTS_H
#define MOD_CORE_INTERRUPTS_H

extern "C"
{
#include <Runtime/platform.h>

#include <dolphin/os.h>
}

namespace interrupts
{
	class Guard
	{
	public:
		Guard() : m_enabled(OSDisableInterrupts()) {}
		~Guard() { OSRestoreInterrupts(m_enabled); }

	private:
		Guard(const Guard& other);
		Guard& operator=(const Guard& other);

		bool m_enabled;
	};
}

#endif
