// Load with the Linux client_extras launcher and the TestClientViewport entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "cl_entity.h"
#include "vgui_VotePanel.h"
#include "vgui_MediaSelect.h"
#include "vgui_ScorePanel.h"
#include "client_sound.h"
#include <cassert>
#include <cstring>
#include <string>
#include <vector>

// Construct the menus under test separately, without a live engine surface.
void TeamFortressViewport::CreateSpectatorMenu() {}
void TeamFortressViewport::CreateTeamMenu() {}
void TeamFortressViewport::CreateCommandMenu() {}
void TeamFortressViewport::CreateMediaSelectMenu() {}
void TeamFortressViewport::CreateVoteMenu() {}
void TeamFortressViewport::CreateCameraMenu() {}
void TeamFortressViewport::CreateInventoryMenu() {}
void TeamFortressViewport::HideTopMenu() {}
// Resizing does not need a playlist or the game filesystem.
void CMediaSelect::Rebuild() {}

class HeadlessInventory : public CInventoryPanel
{
public:
	using CInventoryPanel::CInventoryPanel;
	void repaintAll() override {}
};

static void IgnorePrint(char *, ...) {}
static int stops, sounds;
static std::vector<std::string> commands, files;

void FMOD_StopSound()
{
	++stops;
}

void CClient_SoundEngine::Play2DSound(const char *sample, float volume)
{
	assert(!std::strcmp("misc/talk.wav", sample));
	assert(1.0f == volume);
	++sounds;
}

static void CheckResize(TeamFortressViewport &viewport)
{
	cvar_t draw{};
	gHUD.m_pCvarDraw = &draw;
	gEngfuncs.pfnGetScreenInfo = [](SCREENINFO *info) {
		info->iWidth = 1280;
		info->iHeight = 720;
		return 1;
	};
	CMediaSelect media(210, false, 0, 0, ScreenWidth, ScreenHeight);
	CVotePanel vote(210, false, 0, 0, ScreenWidth, ScreenHeight);
	viewport.m_pMediaSelect = &media;
	viewport.m_pVotePanel = &vote;
	gHUD.Redraw(1, 0);
	assert(1280 == media.getWide() && 720 == media.getTall());
	assert(1280 == vote.getWide() && 720 == vote.getTall());
	assert(960 == viewport.GetScoreBoard()->getWide());
	viewport.m_pMediaSelect = nullptr;
	viewport.m_pVotePanel = nullptr;
	gEngfuncs.pfnGetScreenInfo = [](SCREENINFO *info) {
		info->iWidth = 640;
		info->iHeight = 480;
		return 1;
	};
	gHUD.Redraw(2, 0);
	assert(640 == viewport.getWide() && 480 == viewport.getTall());
	gHUD.m_pCvarDraw = nullptr;
}

static void CheckVotes(TeamFortressViewport &viewport)
{
	static char a[] = "A", b[] = "B", c[] = "C";
	static char *names[] = {nullptr, a, b, c};
	static uint64 ids[] = {0, 1, 2, 3};
	gEngfuncs.pfnGetPlayerInfo = [](int index, hud_player_info_t *info) {
		*info = {};
		if (index > 0 && index <= 3)
		{
			info->name = names[index];
			info->m_nSteamID = ids[index];
		}
	};

	CVotePanel vote(210, false, 0, 0, ScreenWidth, ScreenHeight);
	viewport.m_pVotePanel = &vote;
	vote.setVisible(true);
	vote.Open();
	std::vector<CommandButton *> buttons;
	for (int i = 0; i < vote.getChildCount(); ++i)
	{
		auto button = dynamic_cast<CommandButton *>(vote.getChild(i));
		if (button && button->isVisible())
			buttons.push_back(button);
	}
	assert(3 == buttons.size());
	char team[] = {2, 'T', 0};
	auto refresh = [&]() { assert(1 == viewport.MsgFunc_TeamInfo("TeamInfo", sizeof(team), team)); };

	vote.SetActiveButton(buttons[1]);
	refresh();
	vote.FireAction("votekick");
	assert(1 == commands.size() && "votekick \"B\"" == commands.front());
	assert(1 == sounds);
	commands.clear();
	sounds = 0;

	// The second button now represents C. Never send the vote intended for B.
	vote.SetActiveButton(buttons[1]);
	names[1] = nullptr;
	refresh();
	assert(!buttons[2]->isVisible());
	vote.FireAction("votekick");
	assert(commands.empty());

	// Recheck at click time even when no TeamInfo message was received.
	vote.SetActiveButton(buttons[0]);
	ids[2] = 4;
	vote.FireAction("voteban");
	assert(commands.empty());
	vote.SetActiveButton(buttons[0]);
	names[2] = a;
	vote.FireAction("votekill");
	assert(commands.empty());

	// A removed row must not regain selection when it becomes visible again.
	vote.SetActiveButton(buttons[1]);
	names[3] = nullptr;
	refresh();
	names[3] = c;
	refresh();
	vote.FireAction("votekick");
	assert(commands.empty() && 0 == sounds);

	// Players without Steam IDs can still occupy different slots with the same name.
	ids[2] = ids[3] = 0;
	vote.Update();
	vote.SetActiveButton(buttons[0]);
	names[2] = nullptr;
	names[3] = a;
	vote.FireAction("votekick");
	assert(commands.empty() && 0 == sounds);
	viewport.m_pVotePanel = nullptr;
}

extern "C" void TestClientViewport()
{
	ScreenWidth = 640;
	ScreenHeight = 480;
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.Con_DPrintf = IgnorePrint;
	gEngfuncs.Con_Printf = IgnorePrint;
	gEngfuncs.pfnRegisterVariable = [](char *, char *, int) -> cvar_t * { return nullptr; };
	gEngfuncs.COM_LoadFile = [](char *path, int, int *) -> byte * { files.emplace_back(path); return nullptr; };
	gEngfuncs.pfnGetLevelName = []() { return "maps/test.bsp"; };
	gEngfuncs.pfnTextMessageGet = [](const char *) -> client_textmessage_t * { return nullptr; };
	gEngfuncs.GetEntityByIndex = [](int) { static cl_entity_t entity{}; return &entity; };
	gEngfuncs.GetPlayerUniqueID = [](int, char *) -> qboolean { return false; };
	gEngfuncs.GetClientTime = []() { return 1.0f; };
	gEngfuncs.pfnClientCmd = [](char *command) { commands.emplace_back(command); return 1; };
	gEngfuncs.pfnPlaySoundByName = [](char *, float) { assert(false); };

	TeamFortressViewport viewport(0, 0, ScreenWidth, ScreenHeight);
	CheckResize(viewport);
	CheckVotes(viewport);
	assert(1 == stops);
	viewport.Initialize();
	assert(2 == stops);

	files.clear();
	gEngfuncs.pfnGetLevelName = []() -> const char * { return nullptr; };
	assert(!viewport.CreateTextWindow(0) && files.empty());
	gEngfuncs.pfnGetLevelName = []() { return "maps/test.bsp"; };
	assert(!viewport.CreateTextWindow(0));
	assert(2 == files.size() && "maps/test_motd.txt" == files[0] && "maps/test.txt" == files[1]);
	files.clear();
	std::strcpy(viewport.m_sMapName, "briefing");
	assert(!viewport.CreateTextWindow(0));
	assert(2 == files.size() && "maps/briefing_motd.txt" == files[0] && "maps/briefing.txt" == files[1]);

	HeadlessInventory inventory(210, false, 0, 0, ScreenWidth, ScreenHeight);
	inventory.FireAction("activate");
	assert(commands.empty() && 0 == sounds);
	inventory.FireAction("dropall");
	assert(1 == commands.size() && "dropitem \"*\"" == commands.front());
	assert(1 == sounds);
}
