// Load with the Linux client_extras launcher and the TestClientScheme entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "vgui_SchemeManager.h"
#include <cassert>
#include <cstring>
#include <string>
#include <vector>

extern cvar_t *g_CV_BitmapFonts;

static const char *available;
static std::vector<std::string> requests;
static void IgnorePrint(char *, ...) {}

static byte *LoadScheme(char *path, int, int *)
{
	requests.emplace_back(path);
	// Pre-tokenized input for the engine parser stub.
	static char tokens[] = "SchemeName\0=\0Demo\0FontName\0=\0Arial\0FontSize\0=\0" "16\0";
	return !std::strcmp(path, available) ? (byte *)tokens : nullptr;
}

static void CheckScheme(int width, const char *file, const std::vector<std::string> &expected)
{
	available = file;
	requests.clear();
	CSchemeManager schemes(width, 480);
	assert(expected == requests);
}

extern "C" void TestClientScheme()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.Con_Printf = IgnorePrint;
	gEngfuncs.Con_DPrintf = IgnorePrint;
	gEngfuncs.COM_LoadFile = LoadScheme;
	gEngfuncs.COM_ParseFile = [](char *data, char *token) {
		std::strcpy(token, data);
		return data + std::strlen(data) + 1;
	};
	gEngfuncs.COM_FreeFile = [](void *) {};
	cvar_t bitmapFonts{};
	bitmapFonts.value = 1;
	g_CV_BitmapFonts = &bitmapFonts;

	CheckScheme(1920, "1280_textscheme.txt", {
		"1920_textscheme.txt", "1680_textscheme.txt", "1600_textscheme.txt",
		"1280_textscheme.txt", "gfx\\vgui\\fonts\\1280_Demo.tga"});
	CheckScheme(2560, "1920_textscheme.txt", {
		"1920_textscheme.txt", "gfx\\vgui\\fonts\\1920_Demo.tga"});
	CheckScheme(1680, "1680_textscheme.txt", {
		"1680_textscheme.txt", "gfx\\vgui\\fonts\\1680_Demo.tga"});
	CheckScheme(512, "400_textscheme.txt", {
		"512_textscheme.txt", "400_textscheme.txt", "gfx\\vgui\\fonts\\400_Demo.tga"});

	bitmapFonts.value = 0;
	CheckScheme(1366, "1280_textscheme.txt", {"1280_textscheme.txt"});
	CheckScheme(400, "", {"400_textscheme.txt", "320_textscheme.txt"});
	CheckScheme(319, "", {});
	g_CV_BitmapFonts = nullptr;
}
