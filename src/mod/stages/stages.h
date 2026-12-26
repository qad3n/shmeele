#ifndef MOD_STAGES_STAGES_H
#define MOD_STAGES_STAGES_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <sysdolphin/baselib/forward.h>

// mod stage ids sit past stage_id_map
#define kStageFirst 286
#define kStageName 24

#define kStageHazards (1 << 0)
// the pack's own init sets stage_info.unk8C.b5 which changes respawns
#define kStageRespawn (1 << 1)
#define kStageUnset (-1)
#define kStageNone (-1)
// stage select and Random Stage Select count mod pages from 1
#define kStageVanilla 0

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
	/* +8 */ char name[kStageName];

	// rows come sorted by this group
	/* +20 */ u8 page;
	/* +21 */ u8 pad[3];
} StageRow;

s32 modStagesCount(void);
StKind modStagesKind(s32 index);
s32 modStagesIndex(StKind kind);
const StageRow* modStagesFind(StKind kind);
const char* modStagesName(s32 index);
s32 modStagesPages(s32 size);
s32 modStagesPage(s32 size, s32 page, s32* first);
s32 modStagesLocate(s32 size, s32 index);
const char* modStagesPageName(s32 index);
HSD_ImageDesc* modStagesIcon(s32 index);
HSD_ImageDesc* modStagesBanner(s32 index);
void modStagesLoad(void);
void modStagesLoadArt(bool wanted);
void modStagesUnloadArt(void);

#endif
