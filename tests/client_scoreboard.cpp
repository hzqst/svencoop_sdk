// Load with the Linux client_extras launcher and the TestClientScoreboard entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "cl_entity.h"
#include "vgui_TeamFortressViewport.h"
#include "vgui_ScorePanel.h"
#include "voice_status.h"
#include <cassert>
#include <cstring>

// Only the scoreboard is needed for these viewport tests.
void TeamFortressViewport::CreateSpectatorMenu() {}
void TeamFortressViewport::CreateTeamMenu() {}
void TeamFortressViewport::CreateCommandMenu() {}
void TeamFortressViewport::CreateMediaSelectMenu() {}
void TeamFortressViewport::CreateVoteMenu() {}
void TeamFortressViewport::CreateCameraMenu() {}
void TeamFortressViewport::CreateInventoryMenu() {}

static void IgnorePrint(char *, ...) {}
static bool squelch;
static bool muted;
static int toggles;
static char feedback[MAX_TEXT_LINE_LENGTH];
static vgui::Label *speaker;

void CVoiceStatus::UpdateSpeakerImage(vgui::Label *label, int player)
{
	if (player == 2)
		speaker = label;
}

void CVoiceStatus::StartSquelchMode() { squelch = true; }
bool CVoiceStatus::IsInSquelchMode() { return squelch; }
bool CVoiceStatus::IsPlayerBlocked(int) { return muted; }

void CVoiceStatus::SetPlayerBlockedState(int player, bool blocked)
{
	assert(2 == player);
	++toggles;
	muted = blocked;
}

void CHudBaseTextBlock::Print(const char *text, int, int)
{
	UTIL_CopyString(feedback, text, sizeof(feedback));
}

extern "C" void TestClientScoreboard()
{
	ScreenWidth = 640;
	ScreenHeight = 480;
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.GetClientTime = []() { return 1.0f; };
	gEngfuncs.Con_DPrintf = IgnorePrint;
	gEngfuncs.Con_Printf = IgnorePrint;
	gEngfuncs.pfnRegisterVariable = [](char *, char *, int) -> cvar_t * { return nullptr; };
	gEngfuncs.COM_LoadFile = [](char *, int, int *) -> byte * { return nullptr; };
	gEngfuncs.pfnGetLevelName = []() { return "maps/test.bsp"; };
	gEngfuncs.pfnTextMessageGet = [](const char *name) -> client_textmessage_t * {
		static client_textmessage_t title{};
		if (!std::strcmp("Muted", name))
			title.pMessage = "Muted player";
		else if (!std::strcmp("Unmuted", name))
			title.pMessage = "Unmuted player";
		else
			return nullptr;
		return &title;
	};
	gEngfuncs.GetEntityByIndex = [](int) { static cl_entity_t entity{}; return &entity; };
	gEngfuncs.GetPlayerUniqueID = [](int, char *) -> qboolean { return false; };
	gEngfuncs.pfnGetPlayerInfo = [](int index, hud_player_info_t *info) {
		static char local[] = "Local";
		static char other[] = "100% Player";
		*info = {};
		info->thisplayer = index == 1;
		info->name = index == 1 ? local : index == 2 ? other : nullptr;
	};

	TeamFortressViewport viewport(0, 0, ScreenWidth, ScreenHeight);
	ScorePanel *board = viewport.GetScoreBoard();
	board->Update();
	assert(2 == board->m_iRows);
	assert(!std::strcmp("test", viewport.m_sMapName));
	assert(1 == board->m_iSortedRows[0] && 2 == board->m_iSortedRows[1]);

	char next[] = "next%map";
	assert(1 == viewport.MsgFunc_NextMap("NextMap", sizeof(next), next));
	UTIL_CopyString(viewport.m_sMapName, "briefing", sizeof(viewport.m_sMapName));
	UTIL_CopyString(viewport.m_szServerName, "100% Server", sizeof(viewport.m_szServerName));
	gHUD.m_flTime = 10;
	viewport.SetEndOfTime(75);
	g_PlayerExtraInfo[2].teamnumber = 2;
	board->DeathMsg(2, 1);
	board->Update();
	assert(!std::strcmp("briefing", viewport.m_sMapName));
	assert(!std::strcmp(next, viewport.m_sNextMapName));
	assert(speaker);
	int r, g, b, a;
	speaker->getBgColor(r, g, b, a);
	assert(iTeamColors[2][0] == r && iTeamColors[2][1] == g && iTeamColors[2][2] == b);
	assert(105 == a);

	auto click = [board]() { board->mousePressed(vgui::MOUSE_LEFT, board); };
	click();
	assert(squelch && 0 == toggles);
	board->MouseOverCell(0, COLUMN_NAME);
	click();
	assert(0 == toggles);
	board->MouseOverCell(1, COLUMN_NAME);
	gHUD.m_iIntermission = 1;
	click();
	assert(0 == toggles);
	gHUD.m_iIntermission = 0;
	click();
	assert(1 == toggles && muted);
	assert(!std::strcmp("** Muted player 100% Player\n", feedback));
	click();
	assert(2 == toggles && !muted);
	assert(!std::strcmp("** Unmuted player 100% Player\n", feedback));

	board->cursorMoved(-1, -1, board);
	click();
	assert(2 == toggles);
	board->MouseOverCell(1, COLUMN_NAME);
	g_PlayerInfoList[2].name = nullptr;
	click();
	assert(2 == toggles);
	gHUD.m_flTime = 75;
	board->Update();
	speaker->getBgColor(r, g, b, a);
	assert(255 == a);
	board->MouseOverCell(1, COLUMN_NAME);
	board->MouseOverCell(1, NUM_COLUMNS);
	click();
	assert(2 == toggles);
	board->MouseOverCell(1, COLUMN_NAME);
	board->m_iSortedRows[1] = MAX_PLAYERS + 1;
	click();
	board->MouseOverCell(NUM_ROWS, COLUMN_NAME);
	click();
	assert(2 == toggles);

	viewport.Initialize();
	assert(!viewport.m_sMapName[0] && !viewport.m_sNextMapName[0]);
	assert(0 == gHUD.m_flTimeEnd);
	gEngfuncs.pfnGetLevelName = []() -> const char * { return nullptr; };
	board->Update();
	assert(!viewport.m_sMapName[0]);
	gEngfuncs.pfnGetLevelName = []() { return "maps/second.bsp"; };
	board->Update();
	assert(!std::strcmp("second", viewport.m_sMapName));
}
