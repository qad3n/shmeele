#ifndef MOD_STAGES_STAGELIST_H
#define MOD_STAGES_STAGELIST_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <sysdolphin/baselib/forward.h>

// mod stage ids sit past stage_id_map
#define kStageKindFirst 286
#define kStageNameSize 24

#define kStageHazards (1 << 0)
// the pack's own init sets stage_info.unk8C.b5 which changes respawns
#define kStageRespawn (1 << 1)
#define kStageNoSet (-1)
#define kStageNone (-1)
// stage select and Random Stage Select count mod pages from 1
#define kStageVanillaPage 0

// written by tools/stagepack.py so both sides share this layout
typedef struct StageRow
{
	// stage whose code and param rows the archive uses
	/* +0 */ s16 base;
	/* +2 */ u8 tracks;
	/* +3 */ u8 flags;

	// nonzero runs the generic init on that many sets
	/* +4 */ u8 sets;

	// set drawn as the far backdrop
	/* +5 */ s8 sky;

	// set giving lights and fog to a generic init
	/* +6 */ s8 lights;

	// bit per set a generic init binds
	/* +7 */ u8 collision;
	/* +8 */ char name[kStageNameSize];

	// rows come sorted by this group
	/* +20 */ u8 page;
	/* +21 */ u8 pad[3];
} StageRow;

s32 modStageListCount(void);
StKind modStageListKind(s32 index);
s32 modStageListIndex(StKind kind);
const StageRow* modStageListFind(StKind kind);
const char* modStageListName(s32 index);
s32 modStageListPages(s32 size);
s32 modStageListPage(s32 size, s32 page, s32* first);
s32 modStageListPageOf(s32 size, s32 index);
const char* modStageListPageName(s32 index);
HSD_ImageDesc* modStageListIcon(s32 index);
HSD_ImageDesc* modStageListBanner(s32 index);
void modStageListLoad(void);
void modStageListLoadArt(bool wanted);
void modStageListUnloadArt(void);

#endif
