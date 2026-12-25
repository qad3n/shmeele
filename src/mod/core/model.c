#include "model.h"

#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

/* the first texture on a joint or below it, NULL when it draws none */
HSD_TObj* modModel_FindTObj(HSD_JObj* jobj)
{
    HSD_DObj* dobj;
    HSD_JObj* child;
    HSD_TObj* tobj;

    for (dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next) {
        if (dobj->mobj != NULL && dobj->mobj->tobj != NULL) {
            return dobj->mobj->tobj;
        }
    }
    for (child = jobj->child; child != NULL; child = child->next) {
        tobj = modModel_FindTObj(child);
        if (tobj != NULL) {
            return tobj;
        }
    }
    return NULL;
}
