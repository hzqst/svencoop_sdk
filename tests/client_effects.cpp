// Build a Linux i386 shared module with the client flags and client.so.
// Run the launcher from client_extras.cpp with the module path and TestClientEffects.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "cl_entity.h"
#include "pm_defs.h"
#include "eventscripts.h"
#include "ev_hldm.h"
#include "ev_sven_events.h"
#include "r_efx.h"
#include "event_api.h"
#include "client_sound.h"
#include "client_hwfire.h"
#include "client_effects.h"
#include "dlight.h"
#include "parsemsg.h"
#include <cassert>
#include <cmath>

static float soundVolume;
static Vector bulletSpread;

// Capture the client's effect parameters before playback and bullet tracing.
void CClient_SoundEngine::PlayFMODSound(int, int, const float *, int, const char *,
	float volume, float, int, int, int, float)
{
	soundVolume = volume;
}

void TE_FireBullet(Vector, Vector, int shots, Vector spread, int tracerFrequency, int entity)
{
	assert(2 == shots && 2 == tracerFrequency && 1 == entity);
	bulletSpread = spread;
}

static void TestStickyGib(float speed, float expectedVolume)
{
	TEMPENTITY gib{};
	pmtrace_t trace{};
	gib.entity.baseline.origin.x = speed;
	soundVolume = 0;
	EV_TE_StickyGibHitCallback(&gib, &trace);
	assert(std::fabs(expectedVolume - soundVolume) < 0.000001f);
}

static void TestHeavyGruntFire()
{
	gEngfuncs.GetEntityByIndex = [](int index) {
		static cl_entity_t entities[3]{};
		assert(1 == index || 2 == index);
		return &entities[index];
	};

	CClientHWFire fire;
	fire.m_iEntity = 1;
	fire.m_iTarget = 2;
	fire.EffectThink();
	assert(VECTOR_CONE_5DEGREES == bulletSpread);
}

static void TestDetonation(efx_api_t &effects)
{
	static int beams;
	beams = 0;
	gEngfuncs.pfnRandomFloat = [](float low, float) { return low; };
	effects.CL_AllocDlight = [](int) {
		static dlight_t light{};
		return &light;
	};
	effects.R_TempSprite = [](float *, float *, float, int, int, int, float, float, int) -> TEMPENTITY * { return nullptr; };
	effects.R_StreakSplash = [](float *, float *, int, int, float, int, int) {};
	effects.R_BeamPoints = [](float *, float *, int, float, float, float, float, float, int,
		float, float red, float green, float blue) -> BEAM * {
		assert(std::fabs(96.0f - 255 * red) < 0.001f);
		assert(std::fabs(180.0f - 255 * green) < 0.001f);
		assert(1.0f == blue);
		++beams;
		return nullptr;
	};

	// The rifle sends three 32-bit coordinates followed by a charge byte.
	unsigned char message[13]{};
	message[12] = 64;
	assert(1 == __MsgFunc_SRDetonate("SRDetonate", sizeof(message), message));
	assert(READ_OK());
	assert(6 == beams);
}

static void TestShockRifleBeams(event_api_t &events, efx_api_t &effects)
{
	static bool hit;
	static int draws, samples;
	static Vector firstBeam;
	hit = false;
	draws = samples = 0;
	gEngfuncs.GetMaxClients = []() { return 32; };
	gEngfuncs.pfnRandomFloat = [](float, float) {
		static const float offsets[] = {0.0625f, 0.03125f, -0.0625f};
		return offsets[samples++ % ARRAYSIZE(offsets)];
	};
	events.EV_IsLocal = [](int) { return 0; };
	events.EV_PushPMStates = []() {};
	events.EV_PopPMStates = []() {};
	events.EV_SetSolidPlayers = [](int) {};
	events.EV_SetTraceHull = [](int) {};
	events.EV_GetPhysent = [](int) {
		static physent_t target{};
		return hit ? &target : nullptr;
	};
	events.EV_PlayerTrace = [](float *start, float *end, int, int, pmtrace_t *trace) {
		*trace = {};
		trace->fraction = hit ? 0.5f : 1.0f;
		trace->endpos = Vector(start) + (Vector(end) - Vector(start)) * trace->fraction;
	};
	effects.R_BeamEntPoint = [](int, float *end, int, float, float, float, float, float, int,
		float, float, float, float) -> BEAM * {
		if (draws++ == 0)
			firstBeam = Vector(end);
		return nullptr;
	};

	event_args_t args{};
	args.entindex = 1;
	EV_FireShockRifleBeam(&args);
	assert(4 == draws && 12 == samples);
	// The first ray starts along X. Jitter is sampled in Z, Y, X order.
	Vector origin;
	EV_GetGunPosition(&args, origin, args.origin);
	assert(Vector(0.9375f, 0.03125f, 0.0625f) * 1024 == firstBeam - origin);

	hit = true;
	EV_FireShockRifleBeam(&args);
	assert(8 == draws && 12 == samples);
}

extern "C" void TestClientEffects()
{
	static event_api_t events{};
	static efx_api_t effects{};
	gEngfuncs.pEventAPI = &events;
	gEngfuncs.pEfxAPI = &effects;
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.GetClientTime = []() { return 1.0f; };
	gEngfuncs.pfnAngleVectors = [](const float *, float *forward, float *right, float *up) {
		Vector(1, 0, 0).CopyToArray(forward);
		Vector(0, 1, 0).CopyToArray(right);
		Vector(0, 0, 1).CopyToArray(up);
	};
	events.EV_FindModelIndex = [](const char *) { return 1; };

	TestStickyGib(99.75f, 1.0f / 3);
	TestStickyGib(100.0f, 1.0f / 3);
	TestStickyGib(150.75f, 0.5f);
	TestStickyGib(299.99f, 299.0f / 300);
	TestStickyGib(300.5f, 1.0f);
	TestHeavyGruntFire();
	TestDetonation(effects);
	TestShockRifleBeams(events, effects);
}
