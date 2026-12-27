// Load with the Linux client_extras launcher and the TestClientUpdates entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "studio_event.h"
#include "r_efx.h"
#include "event_api.h"
#include "Exports.h"
#include "particle_engine.h"
#include "client_sound.h"
#include "Discord.h"
#include <SDL2/SDL_opengl.h>
#include <cassert>

extern cvar_t *cl_texture_lod;
static int fogUpdates, particleUpdates, soundUpdates, presenceUpdates;

extern "C" void glDisable(GLenum capability)
{
	assert(GL_FOG == capability);
	++fogUpdates;
}

extern "C" void glTexEnvf(GLenum, GLenum, GLfloat bias)
{
	assert(1 == fogUpdates && 0.5f == bias);
	++particleUpdates;
}

// Interpose these calls to exercise the transparent pass without external services.
void CClient_SoundEngine::Update()
{
	assert(1 == particleUpdates);
	++soundUpdates;
}

void Discord::DiscordUpdateInfo()
{
	assert(1 == soundUpdates);
	++presenceUpdates;
}

static void TestTempEntities()
{
	static int pushes, pops, predictions, solids;
	event_api_t events{};
	gEngfuncs.pEventAPI = &events;
	gEngfuncs.GetViewAngles = [](float *) { assert(false && "unexpected ParticleMan view angle query"); };
	gEngfuncs.PM_PointContents = [](float *, int *) { return CONTENTS_EMPTY; };
	events.EV_SetUpPlayerPrediction = [](int predict, int local) {
		assert(!predict && local);
		++predictions;
	};
	events.EV_PushPMStates = []() { ++pushes; };
	events.EV_SetSolidPlayers = [](int index) {
		assert(-1 == index);
		++solids;
	};
	events.EV_PopPMStates = []() { ++pops; };

	TEMPENTITY temp{};
	temp.flags = FTENT_GRAVITY | FTENT_NOMODEL;
	temp.die = 2;
	TEMPENTITY *active = &temp, *freeList = nullptr;
	HUD_TempEntUpdate(0, 1, 800, &freeList, &active, nullptr, nullptr);
	assert(0 == temp.entity.baseline.origin[2]);
	HUD_TempEntUpdate(0.125, 1, 800, &freeList, &active, nullptr, nullptr);
	assert(-100 == temp.entity.baseline.origin[2]);
	assert(&temp == active && !freeList);
	assert(2 == predictions && 2 == pushes && 2 == solids && 2 == pops);
	gEngfuncs.pEventAPI = nullptr;
}

extern "C" void TestClientUpdates()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	gEngfuncs.GetClientTime = []() { return 1.0f; };
	TestTempEntities();

	cvar_t lod{};
	lod.value = 0.5f;
	cl_texture_lod = &lod;
	HUD_DrawTransparentTriangles();
	assert(ParticleEngine()->m_bInitialized);
	assert(1 == fogUpdates && 1 == particleUpdates && 1 == soundUpdates && 1 == presenceUpdates);
	cl_texture_lod = nullptr;
}
