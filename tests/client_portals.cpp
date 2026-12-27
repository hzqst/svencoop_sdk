// Load with the Linux client_extras launcher and the TestClientPortals entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "hud_iface.h"
#include "parsemsg.h"
#include "portal_manager.h"
#include <SDL2/SDL_opengl.h>
#include <cassert>
#include <cstring>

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

// Route HUD messages to a headless manager without initializing the engine's GL context.
ClientPortalManager *GetPortalManager()
{
	static ClientPortalManager manager;
	return &manager;
}

static void TestAngleReader()
{
	unsigned char bytes[] = { 0x40, 0x80, 0xff, 42 };
	Vector angles;
	BEGIN_READ(bytes, sizeof(bytes));
	READ_ANGLES(angles);
	assert(Vector(90.0f, -180.0f, -1.40625f) == angles);
	assert(42 == READ_BYTE() && READ_OK());

	for (int size = 0; size < 3; ++size)
	{
		BEGIN_READ(bytes, size);
		READ_ANGLES(angles);
		assert(!READ_OK());
	}
}

static void TestPortalUpdate(PortalMode mode)
{
	const int entity = 17;
	unsigned char packet[128];
	BufferWriter writer(packet, sizeof(packet));
	writer.WriteLong(entity);
	writer.WriteByte(1);
	// Both the portal origin and its angles use eighths, even for negative values.
	writer.WriteLong(1);
	writer.WriteLong(-2);
	writer.WriteLong(181);
	writer.WriteLong(-1081);
	writer.WriteLong(720);
	writer.WriteLong(2879);
	writer.WriteByte(mode);
	writer.WriteByte(PORTAL_TEXTURE_NAMED);
	const float zoom = 1.5f;
	unsigned char zoomBytes[sizeof(zoom)];
	memcpy(zoomBytes, &zoom, sizeof(zoom));
	for (unsigned char value : zoomBytes)
		writer.WriteByte(value);
	writer.WriteByte(32); // FPS
	writer.WriteLong(15);
	writer.WriteLong(400);
	writer.WriteByte(1); // Half frame
	if (mode != PORTAL_MIRROR)
	{
		writer.WriteByte(1);
		writer.WriteLong(9); // Source entity
		writer.WriteLong(4);
		writer.WriteLong(-24);
		writer.WriteLong(-1);
		// Source angles are signed bytes in units of 1/256 turn.
		writer.WriteByte(0x80);
		writer.WriteByte(0xff);
		writer.WriteByte(0x7f);
	}
	if (mode == PORTAL_MONITOR)
	{
		writer.WriteByte(1);
		writer.WriteLong(256);
		writer.WriteLong(128);
	}
	else if (mode == PORTAL_PORTAL)
	{
		writer.WriteByte(1); // No planes
		writer.WriteByte(0); // No shooting through
	}
	writer.WriteString("screen");
	gHUD.MsgFunc_PrtlUpdt("PrtlUpdt", writer.GetSpaceUsed(), packet);
	assert(READ_OK());

	const ClientPortal &portal = GetPortalManager()->m_Portals.at(entity);
	assert(portal.m_bActive && mode == portal.m_Mode);
	assert(Vector(0.125f, -0.25f, 22.625f) == portal.m_vecOrigin);
	assert(Vector(-135.125f, 90.0f, 359.875f) == portal.m_vecAngles);
	assert(zoom == portal.m_flZoom && 32 == portal.m_iFPS && portal.m_bHalfFrame);
	assert(15 == portal.m_iMinDistance && 400 == portal.m_iMaxDistance);
	if (mode != PORTAL_MIRROR)
	{
		assert(Vector(0.5f, -3.0f, -0.125f) == portal.m_vecSourceOrigin);
		assert(Vector(-180.0f, -1.40625f, 178.59375f) == portal.m_vecSourceAngles);
	}
	if (mode == PORTAL_MONITOR)
		assert(256 == portal.m_iMonitorWidth && 128 == portal.m_iMonitorHeight);
	assert((mode == PORTAL_PORTAL) == portal.m_bNoPlanes);
	assert((mode != PORTAL_PORTAL) == portal.m_bShootThrough);
	assert(0 == strcmp("screen", portal.m_szTextureName));

	writer.Init(packet, sizeof(packet));
	writer.WriteLong(entity);
	writer.WriteByte(0);
	gHUD.MsgFunc_PrtlUpdt("PrtlUpdt", writer.GetSpaceUsed(), packet);
	assert(READ_OK() && !portal.m_bActive);
	GetPortalManager()->KillPortal(entity);
}

extern "C" void TestClientPortals()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	gEngfuncs.Con_DPrintf = DebugPrint;
	gEngfuncs.Con_Printf = UnexpectedPrint;
	g_pDeveloper = nullptr;
	gEngfuncs.GetEntityByIndex = [](int) -> cl_entity_t * { return nullptr; };
	TestAngleReader();
	TestPortalUpdate(PORTAL_MIRROR);
	TestPortalUpdate(PORTAL_MONITOR);
	TestPortalUpdate(PORTAL_PORTAL);
	ClientPortalManager &manager = *GetPortalManager();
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
