// Load with the Linux client_extras launcher and the TestClientVoice entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "voice_status.h"
#include <cassert>

class WideSpeakerLabel : public vgui::Label
{
public:
	WideSpeakerLabel() : Label("") {}

	void getContentSize(int &wide, int &tall) override
	{
		wide = ScreenWidth;
		tall = 16;
	}
};

extern "C" void TestClientVoice()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	ScreenWidth = 640;
	ScreenHeight = 480;
	cvar_t border{};
	gHUD.m_pCvarBorderSize = &border;
	vgui::Panel viewport;
	vgui::Panel *parent = &viewport;
	CVoiceStatus *voice = GetClientVoiceMgr();
	voice->m_pParentPanel = &parent;
	voice->m_pLocalLabel = new vgui::ImagePanel(nullptr);

	static const char *level;
	static cl_entity_t player{};
	static int lookups;
	player.index = 1;
	gEngfuncs.pfnGetLevelName = []() { return level; };
	gEngfuncs.pfnGetCvarFloat = [](char *) { return 0.0f; };
	gEngfuncs.GetLocalPlayer = []() { ++lookups; return &player; };

	voice->UpdateSpeakerStatus(-2, true);
	assert(0 == lookups && !voice->m_bServerAcked);
	voice->UpdateServerState(true);
	level = "";
	voice->UpdateSpeakerStatus(-2, true);
	voice->UpdateServerState(true);
	assert(0 == lookups && !voice->m_bServerAcked);
	assert(-1 == voice->m_bServerModEnable);

	level = "maps/test.bsp";
	gEngfuncs.GetLocalPlayer = []() -> cl_entity_t * { return nullptr; };
	voice->UpdateSpeakerStatus(-2, true);
	assert(!voice->m_bServerAcked);
	gEngfuncs.GetLocalPlayer = []() { return &player; };
	voice->UpdateSpeakerStatus(-2, true);
	assert(voice->m_bServerAcked);

	CVoiceLabel &speaker = voice->m_Labels[0];
	speaker.m_clientindex = 1;
	speaker.m_pBackground = new vgui::Label("");
	speaker.m_pLabel = new WideSpeakerLabel;
	speaker.m_pLabel->setParent(speaker.m_pBackground);
	border.value = 20;
	voice->RepositionLabels();
	int x, y, wide, tall;
	speaker.m_pBackground->getBounds(x, y, wide, tall);
	assert(620 == x + wide);
	assert(400 == speaker.m_pLabel->getWide());

	border.value = 0;
	voice->RepositionLabels();
	speaker.m_pBackground->getBounds(x, y, wide, tall);
	assert(640 == x + wide);
	assert(426 == speaker.m_pLabel->getWide());
	voice->Shutdown();
	voice->m_pParentPanel = nullptr;
	gHUD.m_pCvarBorderSize = nullptr;
}
