// Load with the Linux client_extras launcher and the TestClientPortals entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "hud_iface.h"
#include "portal_manager.h"
#include <SDL2/SDL_opengl.h>
#include <cassert>

// Simulate a texture unit that cannot be switched back to GL_TEXTURE0.
extern "C" void glGetIntegerv(GLenum name, GLint *value)
{
	*value = name == GL_MAX_TEXTURE_SIZE ? 256 : GL_TEXTURE1;
}

static int diagnostics;
static void DebugPrint(char *, ...)
{
	++diagnostics;
}

static void UnexpectedPrint(char *, ...)
{
	assert(false);
}

extern "C" void TestClientPortals()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	gEngfuncs.Con_DPrintf = DebugPrint;
	gEngfuncs.Con_Printf = UnexpectedPrint;
	g_pDeveloper = nullptr;
	ClientPortalManager manager;
	assert(0 == diagnostics);
	cvar_t developer{};
	g_pDeveloper = &developer;
	const auto unknown = static_cast<PortalMode>(3);
	assert(&manager.m_MirrorSettings == manager.GetSettings(unknown));
	assert(0 == diagnostics);
	developer.value = 1;
	assert(&manager.m_PortalSettings == manager.GetSettings(PORTAL_PORTAL));
	assert(0 == diagnostics);
	assert(&manager.m_MirrorSettings == manager.GetSettings(unknown));
	assert(1 == diagnostics);

	manager.GenerateInvisibleTexture();
	assert(2 == diagnostics);
	manager.m_Portals[1];
	assert(!manager.DrawPortals());
	assert(3 == diagnostics);

	Vector zero(0, 0, 0);
	PortalSource source(&manager.m_MirrorSettings, zero, zero, zero, true, 513, 127, false);
	assert(256 == source.m_iWidth && 128 == source.m_iHeight);
	source.CreateTexture();
	assert(4 == diagnostics && 0 == source.m_iTexture);
	msurface_t surface{};
	source.m_iClipPlanes = 6;
	source.CalculateClipPlane(PORTAL_MIRROR, zero, zero, zero, zero, zero, zero, 1, &surface);
	assert(5 == diagnostics && 6 == source.m_iClipPlanes);
	developer.value = 0;
	source.CreateTexture();
	source.CalculateClipPlane(PORTAL_MIRROR, zero, zero, zero, zero, zero, zero, 1, &surface);
	assert(5 == diagnostics);
	g_pDeveloper = nullptr;
}
