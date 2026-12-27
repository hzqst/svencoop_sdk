// Build with the client flags and client.so. Use the client_extras launcher with TestClientParticles.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "particle_engine.h"
#include "triangleapi.h"
#include <cassert>
#include <cmath>

static void TestParticleUpdates()
{
	CParticleSystem system;
	CParticleUnit particle;
	particle.m_bActive = true;
	particle.m_flExtraVelocityUntil = 10;
	particle.m_flFrameRate = 30;
	particle.m_flAlpha = 25500;
	ParticleEngine()->m_flFrameTime = 1.0f / 60;
	system.m_iType = PSYS_EXPLOSION;
	system.SystemSpecific(&particle);
	system.SystemSpecific(&particle);
#ifdef _WIN32
	assert(1 == particle.m_flFrame);
#else
	assert(0 == particle.m_flFrame);
#endif
	particle.m_flFrame = 100;
	particle.m_flAlpha = 80;
	system.m_iType = PSYS_WEAPON_SMOKE;
	system.SystemSpecific(&particle);
	assert(100 == particle.m_flFrame);
#ifdef _WIN32
	assert(77.5f == particle.m_flAlpha);
#else
	assert(77 == particle.m_flAlpha);
#endif
	system.m_iType = PSYS_TINTED_SMOKE;
	particle.m_flAlpha = 1;
	system.SystemSpecific(&particle);
	assert(0 == particle.m_flAlpha && !particle.m_bActive);

	system.m_iType = PSYS_WATER_SPLASH;
	particle.m_bActive = true;
	particle.m_flAlpha = 80;
	particle.m_iFlags = PARTICLE_ALTERNATE;
	system.SystemSpecific(&particle);
#ifdef _WIN32
	assert(fabsf(78.93333f - particle.m_flAlpha) < 0.001f);
#else
	assert(78 == particle.m_flAlpha);
#endif
	particle.m_iFlags = PARTICLE_DROPLET;
	particle.m_flAlpha = 80;
	particle.m_vecVelocity.z = 1;
	system.SystemSpecific(&particle);
	assert(80 == particle.m_flAlpha);
	particle.m_vecVelocity.z = -1;
	system.SystemSpecific(&particle);
#ifdef _WIN32
	assert(fabsf(69.33333f - particle.m_flAlpha) < 0.001f);
#else
	assert(69 == particle.m_flAlpha);
#endif
	CParticleBloodSplurt blood{};
	blood.m_pszSprite = "blooddrop.spr";
	assert(16 == blood.DefaultParticle().m_flSizeSpeed);
}

static void TestStreakBrightness()
{
	static float brightness;
	triangleapi_t api{};
	api.RenderMode = [](int) {};
	api.CullFace = [](TRICULLSTYLE) {};
	api.Begin = [](int) {};
	api.Color4ub = [](byte, byte, byte, byte) {};
	api.Brightness = [](float value) { brightness = value; };
	api.TexCoord2f = [](float, float) {};
	api.Vertex3fv = [](float *) {};
	api.End = []() {};
	gEngfuncs.pTriAPI = &api;
	gEngfuncs.GetViewAngles = [](float *angles) { angles[0] = angles[1] = angles[2] = 0; };
	gEngfuncs.pfnAngleVectors = [](const float *, float *forward, float *right, float *up) {
		Vector(1, 0, 0).CopyToArray(forward);
		Vector(0, 1, 0).CopyToArray(right);
		Vector(0, 0, 1).CopyToArray(up);
	};
	gEngfuncs.GetLocalPlayer = []() -> cl_entity_t * { return nullptr; };
	char mode[] = "0";
	cvar_t renderMode{};
	renderMode.string = mode;
	psys_rendermode = &renderMode;
	CParticleSystem system;
	system.m_iType = PSYS_STREAK;
	CParticleUnit streak;
	streak.m_vecVelocity = Vector(1, 0, 0);
	assert(system.SystemSpecificDraw(&streak));
	assert(200 == brightness);
	psys_rendermode = nullptr;
	gEngfuncs.pTriAPI = nullptr;
}

extern "C" void TestClientParticles()
{
	gEngfuncs.GetClientTime = []() { return 1.0f; };
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	TestParticleUpdates();
	TestStreakBrightness();
}
