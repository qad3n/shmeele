#include "model.h"

extern "C"
{
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>
}

namespace model
{
	HSD_TObj* find(HSD_JObj* jobj)
	{
		for (HSD_DObj* dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next)
		{
			if (dobj->mobj != NULL && dobj->mobj->tobj != NULL)
				return dobj->mobj->tobj;
		}

		for (HSD_JObj* child = jobj->child; child != NULL; child = child->next)
		{
			HSD_TObj* tobj = find(child);

			if (tobj != NULL)
				return tobj;
		}

		return NULL;
	}
}
