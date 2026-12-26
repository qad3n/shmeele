#include "log.h"

#include <stdarg.h>
#include <stdio.h>

#include <dolphin/os.h>

#define kTextSize 256

// one report per line so an interrupt never splits one and tools/modlog.py reads the level back
static void write(const char* level, const char* format, va_list args)
{
	char text[kTextSize];

	vsnprintf(text, sizeof(text), format, args);
	OSReport("mod: %s: %s\n", level, text);
}

void modLogDebug(const char* format, ...)
{
	va_list args;

	va_start(args, format);
	write("debug", format, args);
	va_end(args);
}

void modLogInfo(const char* format, ...)
{
	va_list args;

	va_start(args, format);
	write("info", format, args);
	va_end(args);
}

void modLogWarn(const char* format, ...)
{
	va_list args;

	va_start(args, format);
	write("warn", format, args);
	va_end(args);
}

void modLogError(const char* format, ...)
{
	va_list args;

	va_start(args, format);
	write("error", format, args);
	va_end(args);
}
