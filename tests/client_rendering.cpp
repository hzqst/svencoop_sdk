// Load with the Linux client_extras launcher and the TestClientRendering entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "r_studioint.h"
#include "StudioModelRenderer.h"
#include "vr_manager.h"
#include <SDL2/SDL_opengl.h>
#include <cassert>
#include <cstddef>

extern engine_studio_api_t IEngineStudio;

static_assert(46 * sizeof(void *) == offsetof(engine_studio_api_t, StudioDrawEntityBBox), "Sven Co-op studio callback offset");
static_assert(47 * sizeof(void *) == sizeof(engine_studio_api_t), "Sven Co-op studio API size");

static int absBoxes, entityBoxes, shadows, draws, restores, flags, modeChanges;
static cl_entity_t entity, view;
static bool isView;

static void TestRendering()
{
	CStudioModelRenderer renderer;
	studiohdr_t header{};
	header.numbodyparts = 1;
	renderer.m_pStudioHeader = &header;
	renderer.m_pCurrentEntity = &entity;
	cvar_t drawEntities{};
	renderer.m_pCvarDrawEntities = &drawEntities;
	triangleapi_t triangles{};
	gEngfuncs.pTriAPI = &triangles;
	gEngfuncs.GetViewModel = []() { return &view; };
	IEngineStudio.GetCurrentEntity = []() { return isView ? &view : &entity; };
	IEngineStudio.SetupRenderer = [](int) {};
	IEngineStudio.RestoreRenderer = []() { ++restores; };
	IEngineStudio.GetForceFaceFlags = []() { return flags; };
	IEngineStudio.SetForceFaceFlags = [](int f) { flags = f; };
	IEngineStudio.SetChromeOrigin = []() {};
	IEngineStudio.StudioSetupModel = [](int, void **, void **) {};
	IEngineStudio.GL_SetRenderMode = [](int) {};
	IEngineStudio.StudioDrawPoints = []() { ++draws; };
	IEngineStudio.GL_StudioDrawShadow = []() { ++shadows; };
	IEngineStudio.StudioDrawAbsBBox = []() { ++absBoxes; };
	IEngineStudio.StudioDrawEntityBBox = []() { ++entityBoxes; };
	IEngineStudio.IsHardware = []() { return 1; };

	drawEntities.value = 5;
	renderer.StudioRenderFinal_Hardware();
	assert(1 == absBoxes && 0 == entityBoxes && 1 == shadows);
	isView = true;
	drawEntities.value = 6;
	renderer.StudioRenderFinal_Hardware();
	renderer.StudioRenderFinal_Software();
	assert(1 == absBoxes && 2 == entityBoxes && 1 == shadows);
	assert(3 == draws && 3 == restores);
	drawEntities.value = 0;
	renderer.m_pStudioHeader = nullptr;
	renderer.StudioRenderFinal_Hardware();
	assert(3 == draws && 4 == restores);

	renderer.m_pStudioHeader = &header;
	triangles.RenderMode = [](int mode) {
		assert((modeChanges == 0 ? kRenderTransAdd : kRenderNormal) == mode);
		++modeChanges;
	};
	triangles.SpriteTexture = [](model_t *, int frame) {
		assert(1 == modeChanges && 0 == frame && STUDIO_NF_CHROME == flags);
		return 1;
	};
	entity.curstate.renderfx = kRenderFxGlowShell;
	renderer.StudioRenderModel();
	assert(2 == modeChanges && 5 == draws && 6 == restores);
	assert(kRenderFxGlowShell == entity.curstate.renderfx);
	gEngfuncs.pTriAPI = nullptr;
}

static int textures;
extern "C" void glGenTextures(GLsizei, GLuint *texture) { *texture = 1; }
extern "C" void glEnable(GLenum) {}
extern "C" void glBindTexture(GLenum, GLuint) {}
extern "C" void glTexParameteri(GLenum, GLenum, GLint) {}
extern "C" void glTexImage2D(GLenum target, GLint level, GLint format, GLsizei width, GLsizei height,
	GLint border, GLenum pixels, GLenum type, const GLvoid *data)
{
	assert(GL_TEXTURE_2D == target && 0 == level && 0 == border);
	assert(GL_RGBA == format && GL_RGBA == pixels && GL_BYTE == type);
	assert(640 == width && 480 == height && !data);
	++textures;
}

extern "C" void TestClientRendering()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnGetCvarFloat = [](const char *) { return 0.0f; };
	TestRendering();
	VRManager manager{};
	unsigned int texture = 0;
	manager.GenerateTexture(&texture, 640, 480);
	assert(1 == textures && 1 == texture);
}
