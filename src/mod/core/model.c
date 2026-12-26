#include "model.h"

#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

HSD_TObj* modModelFind(HSD_JObj* jobj)
{
	HSD_DObj* dobj;
	HSD_JObj* child;

	for (dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next)
	{
		if (dobj->mobj != NULL && dobj->mobj->tobj != NULL)
			return dobj->mobj->tobj;
	}

	for (child = jobj->child; child != NULL; child = child->next)
	{
		HSD_TObj* tobj = modModelFind(child);

		if (tobj != NULL)
			return tobj;
	}

	return NULL;
}
