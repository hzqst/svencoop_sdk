// Load with the Linux client_extras launcher and the TestClientRedraw entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "hud_iface.h"
#include "voice_status.h"
#include <cassert>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// This test loads HUD sprites without initializing voice panels.
int CVoiceStatus::VidInit() { return 1; }

static std::string digits;
static int diagnostics;

static void DebugPrint(char *, ...)
{
	++diagnostics;
}

static void CheckNumber(int value, int width, const char *expected)
{
	digits.clear();
	int advance = gHUD.DrawNumber(0, 0, value, 255, 255, 255, 0, width, DN_NEGATIVE);
	assert(expected == digits);
	assert(gHUD.GetNumberWidth(value, 0, width, DN_NEGATIVE) == advance);
}

static void TestNumbers()
{
	gEngfuncs.pfnGetScreenInfo = [](SCREENINFO *) { return 1; };
	gEngfuncs.pfnSPR_GetList = [](char *, int *count) {
		static client_sprite_t sprites[12]{};
		*count = 12;
		for (int i = 0; i < *count; ++i)
		{
			sprites[i].iRes = HUD_SPRITE_RES;
			sprites[i].rc.right = 1;
			sprites[i].rc.bottom = 1;
			std::snprintf(sprites[i].szName, sizeof(sprites[i].szName), "number_%d", i);
		}
		std::strcpy(sprites[10].szName, "plus");
		std::strcpy(sprites[11].szName, "minus");
		return sprites;
	};
	gEngfuncs.pfnSPR_Load = [](const char *) -> HSPRITE { static int next; return next++; };
	gEngfuncs.pfnSPR_Set = [](HSPRITE sprite, int, int, int) { digits += "0123456789+-"[sprite]; };
	gEngfuncs.pfnSPR_DrawAdditive = [](int, int, int, const wrect_t *) {};
	gHUD.VidInit();

	CheckNumber(2000000000, 9, "999999999+");
	CheckNumber(2000000000, 10, "2000000000");
	CheckNumber(INT_MAX, 10, "2147483647");
	CheckNumber(INT_MIN, 10, "-2147483648");
	CheckNumber(INT_MIN, 255, "-2147483648");
}

static void TestGeiger()
{
	gEngfuncs.pfnPlaySoundByName = [](char *, float) { assert(false); };
	for (int range : {0, 804, 996, 1000})
	{
		byte message = range / 4;
		gHUD.m_Geiger.MsgFunc_Geiger("Geiger", sizeof(message), &message);
		// Silent readings below 1000 still consume volume and two probability rolls.
		std::srand(42);
		if (range > 800 && range < 1000)
			for (int i = 0; i < 3; ++i)
				std::rand();
		int expected = std::rand();
		std::srand(42);
		gHUD.m_Geiger.Draw(0);
		assert(expected == std::rand());
	}
}

static void TestDiagnostics()
{
	cvar_t developer{};
	g_pDeveloper = &developer;
	gEngfuncs.Con_DPrintf = DebugPrint;
	gHUD.m_pCvarDebug->value = 1;
	gHUD.m_Custom.AssignChannel(0, HUD_ELEMENT_NUMBER);
	gHUD.m_Custom.ClearChannel(0);
	assert(0 == diagnostics);
	developer.value = 1;
	gHUD.m_Custom.AssignChannel(0, HUD_ELEMENT_NUMBER);
	gHUD.m_Custom.ClearChannel(0);
	assert(3 == diagnostics);
	gHUD.m_pCvarDebug->value = 0;
	gHUD.m_Custom.AssignChannel(0, HUD_ELEMENT_NUMBER);
	gHUD.m_Custom.ClearChannel(0);
	assert(3 == diagnostics);
	assert(!gHUD.m_Custom.GetChannel(MAX_HUD_CHANNELS));
	assert(4 == diagnostics);
	g_pDeveloper = nullptr;
}

extern "C" void TestClientRedraw()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](char *) { return 0.0f; };
	gEngfuncs.COM_LoadFile = [](char *, int, int *) -> byte * { return nullptr; };
	cvar_t debug{};
	gHUD.m_pCvarDebug = &debug;
	TestNumbers();
	TestGeiger();
	TestDiagnostics();
	gHUD.m_pCvarDebug = nullptr;
}
