#ifndef MOD_CORE_LOG_H
#define MOD_CORE_LOG_H

#include <Runtime/platform.h>

void modLogDebug(const char* format, ...);
void modLogInfo(const char* format, ...);
void modLogWarn(const char* format, ...);
void modLogError(const char* format, ...);

#endif
