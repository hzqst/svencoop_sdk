// Standalone Linux i386 test. Build this file twice with assertions enabled.
// 1. Use the client flags (CLIENT_DLL) and link a shared test module with client.so
//    and the server's CServerCrypto.cpp.o. Loading the whole server would mix game globals.
// 2. Without CLIENT_DLL, link the launcher with vgui.so and libdl. Pass the test module's
//    path and optionally the test entry point. VGUI must exist before the client initializes its controls.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#ifndef CLIENT_DLL
#include "VGUI_App.h"
#include <cstdio>
#include <dlfcn.h>

class TestApp : public vgui::App
{
public:
	TestApp() : vgui::App(true) {}
	void main(int, char **) override {}
	// Headless tests have no VGUI surface to supply a cursor position.
	void getCursorPos(int &x, int &y) override { x = y = -1; }
};

int main(int argc, char **argv)
{
	if (argc != 2 && argc != 3)
		return 1;

	TestApp app;
	void *module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!module)
	{
		fprintf(stderr, "%s\n", dlerror());
		return 1;
	}

	auto run = reinterpret_cast<void (*)()>(dlsym(module, argc == 3 ? argv[2] : "TestClientExtras"));
	if (run)
		run();
	else
		fprintf(stderr, "%s\n", dlerror());

	dlclose(module);
	return run ? 0 : 1;
}
#else
#include "hud.h"
#include "cl_util.h"
#include "hud_iface.h"
#include "vgui_TeamFortressViewport.h"
#include "CServerCrypto.h"
#include <cassert>
#include <cstring>
#include <vector>

static void AppendField(std::vector<unsigned char> &wire, unsigned int size, const unsigned char *bytes = nullptr)
{
	const unsigned char *length = reinterpret_cast<const unsigned char *>(&size);
	wire.insert(wire.end(), length, length + sizeof(size));
	if (bytes)
		wire.insert(wire.end(), bytes, bytes + size);
}

void Message_Begin_Intercept(int, int, const float *, edict_t *) {}
static void IgnorePrint(char *, ...) {}

static int debugMessages, consoleMessages;
static void CountDebug(char *, ...) { ++debugMessages; }
static void CountConsole(char *, ...) { ++consoleMessages; }

static void TestMessageDiagnostics()
{
	unsigned char empty = 0;
	assert(!gHUD.MsgFunc_ClServerInfo("ClServerInfo", 0, &empty));

	cvar_t developer{};
	g_pDeveloper = &developer;
	gEngfuncs.Con_Printf = CountConsole;
	gEngfuncs.Con_DPrintf = CountDebug;
	unsigned char *output = nullptr;
	assert(!gHUD.m_Crypto.Decrypt(nullptr, &output, nullptr, 0));
	assert(0 == debugMessages && 0 == consoleMessages);
	developer.value = 1;
	assert(!gHUD.m_Crypto.SetCryptData(nullptr, 0, nullptr, 0, nullptr, 0, nullptr));
	assert(1 == debugMessages && 0 == consoleMessages);
	assert(!gHUD.m_Crypto.Decrypt(nullptr, &output, nullptr, 0));
	assert(2 == debugMessages && 0 == consoleMessages);
	g_pDeveloper = nullptr;
}

extern "C" void TestClientExtras()
{
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	TestMessageDiagnostics();
	gEngfuncs.Con_Printf = IgnorePrint;
	gEngfuncs.Con_DPrintf = IgnorePrint;
	gEngfuncs.pfnConsolePrint = [](const char *) {};
	static char name[] = "test";
	gEngfuncs.pfnGetCvarString = [](const char *) { return name; };
	unsigned char *key = gHUD.GetCryptKey(0, true);
	assert(key && key == gHUD.GetCryptKey(0, true));

	// Use a cached key so the message handler only checks that a viewport is present.
	alignas(TeamFortressViewport) static unsigned char storage[sizeof(TeamFortressViewport)];
	gViewPort = reinterpret_cast<TeamFortressViewport *>(storage);
	gHUD.m_pCryptKeys[1] = new unsigned char[SERVER_CRYPTO_DIGEST_SIZE];
	memcpy(gHUD.m_pCryptKeys[1], key, SERVER_CRYPTO_DIGEST_SIZE);

	CServerCrypto crypto;
	servercryptdata_t encrypted;
	const char payload[] = "1\nVALVE_ID_LAN\n\"Player\"\n\"-\"\n2";
	assert(crypto.Encrypt(encrypted, reinterpret_cast<const unsigned char *>(payload),
		sizeof(payload) - 1, key, SERVER_CRYPTO_DIGEST_SIZE));
	std::vector<unsigned char> wire;
	AppendField(wire, encrypted.plainLength);
	AppendField(wire, encrypted.ivLength, encrypted.iv);
	AppendField(wire, encrypted.encryptedDataLength, encrypted.encryptedData);
	AppendField(wire, SERVER_CRYPTO_DIGEST_SIZE, encrypted.encryptedDigest);

	extra_player_info_t &player = g_PlayerExtraInfo[1];
	player.adminlevel = 1;
	assert(gHUD.MsgFunc_ClExtrasInfo("ClExtrasInfo", wire.size(), wire.data()));
	assert(1 == player.adminlevel && 2 == player.extraslevel);
	wire.back() ^= 1;
	assert(!gHUD.MsgFunc_ClExtrasInfo("ClExtrasInfo", wire.size(), wire.data()));
	assert(1 == player.adminlevel && 2 == player.extraslevel);
	wire.back() ^= 1;
	assert(!gHUD.MsgFunc_ClExtrasInfo("ClExtrasInfo", wire.size() - 1, wire.data()));
	assert(gHUD.MsgFunc_ClExtrasInfo("ClExtrasInfo", wire.size(), wire.data()));

	gHUD.ReleaseCryptKey(1);
	gHUD.ReleaseCryptKey(0);
	gViewPort = nullptr;
}
#endif
