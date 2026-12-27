// Load with the Linux client_extras launcher and the TestClientHud entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "com_weapons.h"
#include "cl_entity.h"
#include "event_api.h"
#include "ev_sven_events.h"
#include "client_sound.h"
#include "particle_engine.h"
#include "ammohistory.h"
#include <cassert>
#include <cstring>

static float clientTime;
static int spinSounds;

// Capture the loop without starting an audio device.
void CClient_SoundEngine::PlayFMODSound(int, int, const float *, int, const char *sample,
	float, float, int, int, int, float)
{
	assert(!strcmp("hassault/hw_spin.wav", sample));
	++spinSounds;
}

static void TestViewMode()
{
	static int commands;
	static const char *expected;
	gEngfuncs.pfnClientCmd = [](char *command) {
		assert(expected && !strcmp(expected, command));
		++commands;
		return 1;
	};

	byte mode = 0;
	expected = "firstperson";
	gHUD.MsgFunc_ViewMode("ViewMode", 1, &mode);
	assert(1 == commands);
	mode = 1;
	expected = "thirdperson";
	gHUD.MsgFunc_ViewMode("ViewMode", 1, &mode);
	mode = 255;
	gHUD.MsgFunc_ViewMode("ViewMode", 1, &mode);
	assert(3 == commands);
	expected = nullptr;
	gHUD.MsgFunc_ViewMode("ViewMode", 0, nullptr);
	gHUD.MsgFunc_ViewMode("ViewMode", 1, nullptr);
	byte oversized[] = { 1, 0 };
	gHUD.MsgFunc_ViewMode("ViewMode", sizeof(oversized), oversized);
	assert(3 == commands);
}

static void TestMapReset()
{
	static cl_entity_t view{};
	gEngfuncs.GetViewModel = []() { return &view; };
	gEngfuncs.pfnGetLevelName = []() { return "maps/test.bsp"; };
	gEngfuncs.pfnClientCmd = [](char *command) {
		assert(!strcmp("con_color \"180 220 255\"", command));
		return 1;
	};
	event_api_t events{};
	events.EV_KillEvents = [](int, const char *) {};
	gEngfuncs.pEventAPI = &events;
	event_args_t args{};
	clientTime = 100;
	EV_MinigunSpin(&args);
	assert(1 == spinSounds);

	cvar_t prediction{};
	cl_lw = &prediction;
	gHUD.MsgFunc_ResetHUD("ResetHUD", 0, nullptr);
	assert(1 == prediction.value);
	clientTime = 100.2f;
	EV_MinigunSpin(&args);
	assert(1 == spinSounds);

	// A new level can start earlier than the previous loop's restart time.
	prediction.value = 0;
	clientTime = 1;
	ParticleEngine()->m_bInitialized = true;
	gHUD.MsgFunc_InitHUD("InitHUD", 0, nullptr);
	assert(1 == prediction.value && !ParticleEngine()->m_bInitialized);
	EV_MinigunSpin(&args);
	assert(2 == spinSounds);
	clientTime = 1.39f;
	EV_MinigunSpin(&args);
	assert(2 == spinSounds);
	clientTime = 1.4f;
	EV_MinigunSpin(&args);
	assert(3 == spinSounds);

	cl_lw = nullptr;
	gHUD.MsgFunc_ResetHUD("ResetHUD", 0, nullptr);
	gHUD.MsgFunc_InitHUD("InitHUD", 0, nullptr);
	gEngfuncs.pEventAPI = nullptr;
	ParticleEngine_Shutdown();
}

static void TestSharedAmmoSprites()
{
	gWR.Init();
	const int ammo = 7;
	WEAPON &first = *gWR.GetWeapon(1);
	WEAPON &last = *gWR.GetWeapon(MAX_WEAPONS - 1);
	first.iAmmoType = first.iAmmo2Type = last.iAmmoType = ammo;
	last.hAmmo = 10;
	last.rcAmmo.left = 8;
	wrect_t rect{};
	assert(&last.hAmmo == gWR.GetAmmoPicFromWeapon(ammo, rect));
	assert(8 == rect.left);

	first.hAmmo2 = 11;
	first.rcAmmo2.left = 12;
	assert(&first.hAmmo2 == gWR.GetAmmoPicFromWeapon(ammo, rect));
	assert(12 == rect.left);
	first.hAmmo = 12;
	first.rcAmmo.left = 16;
	assert(&first.hAmmo == gWR.GetAmmoPicFromWeapon(ammo, rect));
	assert(16 == rect.left);

	first.hAmmo = first.hAmmo2 = last.hAmmo = 0;
	assert(!gWR.GetAmmoPicFromWeapon(ammo, rect));
	assert(16 == rect.left);
}

extern "C" void TestClientHud()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnRandomFloat = [](float low, float) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	gEngfuncs.GetClientTime = []() { return clientTime; };
	gEngfuncs.Cvar_SetValue = [](char *, float) {};
	TestViewMode();
	TestMapReset();
	TestSharedAmmoSprites();

	gHUD.m_iHideHUDDisplay = HIDEHUD_WEAPONS;
	assert(HUD_IsWeaponSelectionBlocked());
	gHUD.m_iHideHUDDisplay = HIDEHUD_WEAPON_SELECT;
	assert(HUD_IsWeaponSelectionBlocked());
	gHUD.m_iHideHUDDisplay = HIDEHUD_CROSSHAIR;
	assert(!HUD_IsWeaponSelectionBlocked());
	gHUD.m_iHideHUDDisplay = 0;
	assert(!HUD_IsWeaponSelectionBlocked());
}
