// Load with the Linux client_extras launcher and the TestClientMedia entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "client_media.h"
#include "client_sound.h"
#include <cassert>
#include <cstring>

static const char *expected;
static int messages;

void CHudBaseTextBlock::Print(const char *text, int, int)
{
	assert(this == &gHUD.m_SayText);
	assert(!strcmp(expected, text));
	++messages;
}

extern "C" void TestClientMedia()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	gEngfuncs.GetClientTime = []() { return 0.0f; };

	// A loaded list without an FMOD system makes PlayMedia fail without opening a file.
	auto &engine = *CClient_SoundEngine::GetSoundEngine();
	assert(!engine.m_pSystem);
	engine.m_bSoundListLoaded = true;
	MediaPlayer.m_bPlaylistLoaded = true;
	MediaPlayer.m_iSongCount = 2;
	strcpy(MediaPlayer.m_Songs[0], "first.ogg");
	strcpy(MediaPlayer.m_Songs[1], "second.ogg");
	MediaPlayer.m_iSongIndex = 1;
	MediaPlayer.m_State = MEDIA_PAUSED;
	MediaPlayer.m_iPausePosition = 500;
	expected = "* Unknown file: second.ogg:\n";
	assert(!MediaPlayer.PlaySong());
	assert(1 == messages && MEDIA_STOPPED == MediaPlayer.m_State);
	assert(0 == MediaPlayer.m_iPausePosition);

	MediaPlayer.m_iSongIndex = MediaPlayer.m_iSongCount;
	expected = "* Unknown file: first.ogg:\n";
	assert(!MediaPlayer.PlaySong());
	assert(2 == messages && 0 == MediaPlayer.m_iSongIndex);
	assert(MEDIA_STOPPED == MediaPlayer.m_State);

	// Stop the playlist before HUD_Shutdown tears down the sound engine.
	MediaPlayer.m_bPlaylistLoaded = true;
	MediaPlayer.m_State = MEDIA_PAUSED;
	MediaPlayer.m_iPausePosition = 500;
	gHUD.Shutdown();
	assert(MEDIA_STOPPED == MediaPlayer.m_State);
	assert(!MediaPlayer.m_bPlaylistLoaded && 0 == MediaPlayer.m_iPausePosition);
	assert(engine.m_bSoundListLoaded);
	gHUD.Shutdown();
	assert(MEDIA_STOPPED == MediaPlayer.m_State);
	engine.m_bSoundListLoaded = false;
}
