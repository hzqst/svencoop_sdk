// Load with the Linux client_extras launcher and the TestClientStudio entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "r_studioint.h"
#include "StudioModelRenderer.h"
#include <cassert>
#include <cstddef>
#include <cstring>

extern engine_studio_api_t IEngineStudio;

static const char *expectedPaths[2];
static int loads, succeedOn, diagnostics;
static mstudioanim_t animations[2];

static void LoadGroup(char *path, cache_user_t *cache)
{
	assert(loads < 2 && expectedPaths[loads] && !strcmp(expectedPaths[loads], path));
	if (++loads == succeedOn)
		cache->data = animations;
}

static void DebugPrint(char *, ...)
{
	++diagnostics;
}

static void TestGroups()
{
	struct Model
	{
		studiohdr_t header;
		mstudioseqgroup_t groups[2];
	} data{};
	data.header.seqgroupindex = offsetof(Model, groups);
	data.header.numseqgroups = 2;
	strcpy(data.groups[1].name, "models/old/soldier01.mdl");
	model_t model{};
	strcpy(model.name, "models/custom/soldier.v2.mdl");
	cache_user_t cache[MAXSTUDIOGROUPS]{};
	model.submodels = reinterpret_cast<dmodel_t *>(cache);
	CStudioModelRenderer renderer;
	renderer.m_pStudioHeader = &data.header;
	gEngfuncs.Con_DPrintf = DebugPrint;
	IEngineStudio.Cache_Check = [](cache_user_t *entry) { return entry->data; };
	IEngineStudio.LoadCacheFile = LoadGroup;
	mstudioseqdesc_t sequence{};
	sequence.animindex = sizeof(mstudioanim_t);
	assert(reinterpret_cast<byte *>(&data) + sequence.animindex ==
		reinterpret_cast<byte *>(renderer.StudioGetAnim(&model, &sequence)));
	sequence.seqgroup = 1;
	expectedPaths[0] = "models/custom/soldier.v201.mdl";
	expectedPaths[1] = data.groups[1].name;
	succeedOn = 1;
	assert(&animations[1] == renderer.StudioGetAnim(&model, &sequence));
	assert(&animations[1] == renderer.StudioGetAnim(&model, &sequence));
	assert(1 == loads && 1 == diagnostics);

	cache[1].data = nullptr;
	loads = diagnostics = 0;
	succeedOn = 2;
	assert(&animations[1] == renderer.StudioGetAnim(&model, &sequence));
	assert(2 == loads && 2 == diagnostics);

	cache[1].data = nullptr;
	loads = diagnostics = 0;
	succeedOn = 0;
	auto *pose = renderer.StudioGetAnim(&model, &sequence);
	assert(2 == loads && 3 == diagnostics && !cache[1].data);
	assert(pose && 0 == pose[0].offset[0] && 0 == pose[4 * MAXSTUDIOBONES - 1].offset[5]);
	sequence.seqgroup = data.header.numseqgroups;
	assert(pose == renderer.StudioGetAnim(&model, &sequence));
	sequence.seqgroup = 1;

	strcpy(model.name, "soldier");
	expectedPaths[0] = data.groups[1].name;
	loads = diagnostics = 0;
	succeedOn = 1;
	assert(&animations[1] == renderer.StudioGetAnim(&model, &sequence));
	assert(1 == loads && 1 == diagnostics);
}

static void TestBones()
{
	struct Renderer : CStudioModelRenderer
	{
		mstudioseqdesc_t *selected;
		float StudioEstimateFrame(mstudioseqdesc_t *sequence) override
		{
			selected = sequence;
			return 0;
		}
		void StudioCalcRotations(float [][3], vec4_t *, mstudioseqdesc_t *sequence, mstudioanim_t *, float) override
		{
			assert(selected == sequence);
		}
	} renderer;
	struct Model
	{
		studiohdr_t header;
		mstudioseqdesc_t sequences[2];
		mstudiobone_t bone;
	} data{};
	cl_entity_t entity{};
	renderer.m_pCurrentEntity = &entity;
	renderer.m_pStudioHeader = &data.header;
	data.header.numseq = 2;
	data.header.seqindex = offsetof(Model, sequences);
	entity.curstate.gaitsequence = 1;
	renderer.StudioMergeBones(nullptr);
	assert(data.sequences == renderer.selected);
	entity.curstate.iuser1 = 1;
	renderer.StudioMergeBones(nullptr);
	assert(data.sequences + 1 == renderer.selected);
	entity.curstate.gaitsequence = 255;
	renderer.StudioMergeBones(nullptr);
	assert(data.sequences == renderer.selected);
	entity.curstate.sequence = 1;
	entity.curstate.gaitsequence = -1;
	renderer.StudioMergeBones(nullptr);
	assert(data.sequences + 1 == renderer.selected);

	data.header.numbones = 1;
	data.header.boneindex = offsetof(Model, bone);
	strcpy(data.bone.name, "Bip01 Spine");
	float transforms[MAXSTUDIOBONES][3][4]{};
	renderer.m_pbonetransform = renderer.m_plighttransform = &transforms;
	memset(renderer.m_nCachedBoneNames[0], 'x', sizeof(data.bone.name));
	renderer.StudioSaveBones();
	assert(!strcmp("Bip01 Spine", renderer.m_nCachedBoneNames[0]));
	assert(0 == renderer.m_nCachedBoneNames[0][sizeof(data.bone.name) - 1]);
}

static void TestGait()
{
	static cl_entity_t ground{};
	gEngfuncs.GetEntityByIndex = [](int index) { return index == 1 ? &ground : nullptr; };
	CStudioModelRenderer renderer;
	cl_entity_t player{};
	player_info_t info{};
	renderer.m_pCurrentEntity = &player;
	renderer.m_pPlayerInfo = &info;
	renderer.m_nFrameCount = 1;
	renderer.m_clOldTime = 0;
	renderer.m_clTime = 0.125;
	player.curstate.onground = 1;
	ground.curstate.origin[0] = 10;
	player.origin[0] = 10;
	renderer.StudioEstimateGait(&player.curstate);
	assert(0 == renderer.m_flGaitMovement && 10 == ground.prevstate.origin[0]);
	// Exactly 8 units/s is movement. Discard small horizontal drift.
	player.origin[0] += 1;
	player.origin[1] += 0.125f;
	renderer.StudioEstimateGait(&player.curstate);
	assert(1 == renderer.m_flGaitMovement && 0 == info.gaityaw);
	player.curstate.onground = 2;
	player.origin[0] += 0.875f;
	renderer.StudioEstimateGait(&player.curstate);
	assert(0 == renderer.m_flGaitMovement);
}

extern "C" void TestClientStudio()
{
	// HUD shutdown initializes the Discord client when the test module unloads.
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	TestGroups();
	TestBones();
	TestGait();
}
