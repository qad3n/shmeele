#ifndef MOD_CORE_GOBJ_H
#define MOD_CORE_GOBJ_H

extern "C"
{
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
}

namespace gobj
{
	template <typename T> inline T* data(HSD_GObj* gobj) { return static_cast<T*>(gobj->user_data); }

	inline HSD_JObj* model(HSD_GObj* gobj) { return static_cast<HSD_JObj*>(gobj->hsd_obj); }
}

#endif
