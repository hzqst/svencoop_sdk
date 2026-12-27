// Load with the Linux client_extras launcher and the TestClientDiscord entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "extdll.h"
#include "hud_iface.h"
#include "Discord.h"
#include "IClient.h"
#include "net_api.h"
#include <cassert>
#include <cstring>

class TestEngineClient : public IEngineClient
{
public:
	netadr_t address{};
	int requests = 0;

	netadr_t GetServerAddress() override
	{
		assert(this == g_pEngineClient);
		++requests;
		return address;
	}

	void Con_DnPrintf(int, const char *, ...) override {}
	int DrawCharacterOpq(int, int, int, int, int, int, int) override { return 0; }
	int VGUI2_DrawCharacterOpq(int, int, int, int, int, int, unsigned int) override { return 0; }
	void *LoadClientModel(const char *) override { return nullptr; }
	char *NET_AdrToString(netadr_t, int, char *, size_t) override { return nullptr; }
	qboolean NET_StringToAdr(char *, netadr_t *) override { return false; }
	void ChangeSkymap(const char *) override {}
	void *ChangeSkycolor(float, float, float) override { return nullptr; }
	int QueueDemoSound(float *, int, const char *, float, float, int, int) override { return 0; }
	void PushView(RenderTarget *, bool, bool) override {}
	void PopView() override {}
	void **RenderView(ref_params_s *, bool, bool, int) override { return nullptr; }
};

static bool expectJoin;
static int updates;

void Discord_UpdatePresence(const DiscordRichPresence *presence)
{
	++updates;
	assert(expectJoin == (presence->partyId != nullptr));
	assert(expectJoin == (presence->joinSecret != nullptr));
	if (expectJoin)
		assert(!std::strcmp("test-address", presence->joinSecret));
}

extern "C" void TestClientDiscord()
{
	static TestEngineClient engine;
	static cvar_t mode{};
	static net_api_t net{};
	g_pEngineClient = &engine;
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnRegisterVariable = [](char *, char *, int) { return &mode; };
	gEngfuncs.pfnGetLevelName = []() { return "maps/test.bsp"; };
	gEngfuncs.GetMaxClients = []() { return 1; };
	gEngfuncs.pNetAPI = &net;
	net.AdrToString = [](netadr_t *address) {
		assert(!std::memcmp(&engine.address, address, sizeof(netadr_t)));
		static char text[] = "test-address";
		return text;
	};

	Discord discord;
	discord.DiscordInitCVars();
	mode.value = DISCORD_PRESENCE_STATUS;
	discord.SetGamestatus(true);
	mode.value = DISCORD_PRESENCE_SERVER;
	discord.DiscordUpdateInfo();
	assert(0 == engine.requests);

	mode.value = DISCORD_PRESENCE_JOIN;
	discord.DiscordUpdateInfo();
	assert(1 == engine.requests);

	expectJoin = true;
	engine.address.type = NA_IP;
	engine.address.ip[3] = 1;
	engine.address.port = 27015;
	discord.DiscordUpdateInfo();
	engine.address.type = NA_P2P;
	engine.address.steamid[7] = 42;
	discord.DiscordUpdateInfo();

	expectJoin = false;
	discord.SetGamestatus(false);
	assert(3 == engine.requests);
	assert(6 == updates);
}
