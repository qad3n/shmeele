#ifndef MOD_CORE_LOG_H
#define MOD_CORE_LOG_H

extern "C"
{
#include <Runtime/platform.h>
}

namespace log
{
	void debug(const char* format, ...);
	void info(const char* format, ...);
	void warn(const char* format, ...);
	void error(const char* format, ...);
}

#endif
