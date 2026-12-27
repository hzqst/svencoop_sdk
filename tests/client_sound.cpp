// Load with the Linux client_extras launcher and the TestClientSound entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "extdll.h"
#include "hud_iface.h"
#include "client_messagebox.h"
#include "client_sound.h"
#include <cassert>
#include <cstring>

static int dialogs, diagnostics;

// Capture the critical error without opening an SDL dialog or exiting the test.
int UTIL_MessageBox(const char *message, const char *title, int icon, int buttons)
{
	assert(message && message[0] && !strcmp("FMOD Ex Critical Error", title));
	assert(MSGBOX_ICONERROR == icon && MSGBOX_YESNO == buttons);
	++dialogs;
	return MSGBOX_IDYES;
}

static void DebugPrint(char *, ...)
{
	++diagnostics;
}

static void CheckInvalidLookups(CClient_SoundEngine &engine)
{
	assert(!engine.LookupSoundByIndex(-1));
	assert(!engine.LookupSoundByIndex(MAX_SOUNDLIST_SOUNDS));
	assert(-1 == engine.LookupSoundIndexByName(nullptr));
	assert(!engine.LookupSoundBySample(""));
	assert(!engine.LoadSound(nullptr, false));
}

extern "C" void TestClientSound()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	gEngfuncs.Con_DPrintf = DebugPrint;
	gEngfuncs.GetClientTime = []() { return 0.0f; };
	auto &engine = *CClient_SoundEngine::GetSoundEngine();
	cvar_t developer{};
	g_pDeveloper = &developer;
	CheckInvalidLookups(engine);
	assert(0 == diagnostics);
	developer.value = 1;
	CheckInvalidLookups(engine);
	assert(5 == diagnostics);
	assert(engine.LookupSoundByIndex(MAX_SOUNDLIST_SOUNDS - 1));
	assert(5 == diagnostics);
	assert(!engine.HasCriticalStatusResult(FMOD_OK, nullptr));
	assert(0 == dialogs);
	assert(engine.HasCriticalStatusResult(FMOD_ERR_INTERNAL, nullptr));
	assert(1 == dialogs);
	g_pDeveloper = nullptr;
}
