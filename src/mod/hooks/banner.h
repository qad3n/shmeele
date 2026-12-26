#ifndef MOD_HOOKS_BANNER_H
#define MOD_HOOKS_BANNER_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <sysdolphin/baselib/forward.h>

	void banner_load(void);
	void banner_unload(void);
	void banner_apply(HSD_GObj* gobj);

#ifdef __cplusplus
}
#endif

#endif
