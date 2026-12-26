#include "log.h"

extern "C"
{
#include <stdarg.h>
#include <stdio.h>

#include <dolphin/os.h>
}

namespace log
{
	namespace
	{
		const s32 kSize = 256;

		void write(const char* level, const char* format, va_list args)
		{
			char text[kSize];

			vsnprintf(text, sizeof(text), format, args);

			OSReport("mod: %s: %s\n", level, text);
		}
	}

	void debug(const char* format, ...)
	{
		va_list args;

		va_start(args, format);

		write("debug", format, args);

		va_end(args);
	}

	void info(const char* format, ...)
	{
		va_list args;

		va_start(args, format);

		write("info", format, args);

		va_end(args);
	}

	void warn(const char* format, ...)
	{
		va_list args;

		va_start(args, format);

		write("warn", format, args);

		va_end(args);
	}

	void error(const char* format, ...)
	{
		va_list args;

		va_start(args, format);

		write("error", format, args);

		va_end(args);
	}
}
