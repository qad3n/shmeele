#include "drift.h"

#include "costume.h"

extern "C"
{
#include <melee/ft/types.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>
}

namespace drift
{
	namespace
	{
		// world units a frame
		const f32 kX = 0.012f;
		const f32 kY = 0.02f;

		// mirrors MARK in tools/costumepack.py
		const u32 kLayer = 1 << 30;
	}

	// set by add_layer in tools/costumepack.py
	bool layer(HSD_TObj* tobj) { return (tobj->flags & kLayer) != 0; }

	void update(Fighter* fighter)
	{
		if (costume::base(fighter->kind, fighter->costume_id) == fighter->costume_id)
			return;

		for (u32 i = 0; i < fighter->dobj_list.count; i++)
		{
			HSD_MObj* mobj = fighter->dobj_list.data[i]->mobj;
			HSD_TObj* tobj = mobj != NULL ? mobj->tobj : NULL;

			for (; tobj != NULL; tobj = tobj->next)
			{
				if (tobj_coord(tobj) == TEX_COORD_SHADOW)
				{
					tobj->translate.x += kX;
					tobj->translate.y += kY;
					tobj->flags |= TEX_MTX_DIRTY;
				}
			}
		}
	}
}
