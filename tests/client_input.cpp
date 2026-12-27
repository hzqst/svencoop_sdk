// Load with the Linux client_extras launcher and the TestClientInput entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "usercmd.h"
#include "camera.h"
#include "kbutton.h"
#include "Exports.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

void InitInput();
void ShutdownInput();
void KB_Add(const char *name, kbutton_t *key);
extern cvar_t *cl_particles_max, *cl_texture_lod;
extern "C" void IN_ClearStates();
void IN_JoyMove(float frametime, usercmd_t *cmd);
void IN_MouseMove(float frametime, usercmd_t *cmd);
void Joy_AdvancedUpdate_f();
extern int joy_avail, joy_advancedinit, pdwRawValue[];
extern cvar_t *cl_pitchup, *cl_pitchdown;
extern cvar_t *m_pitch, *m_yaw, *m_forward, *lookstrafe;

static std::map<std::string, cvar_t> variables;
static std::vector<std::string> registrations;
static std::vector<int> events;
static bool attached = true;

// Feed samples into the same buffer filled by IN_Commands, without a physical controller.
int IN_ReadJoystick()
{
	return attached;
}

static usercmd_t Move()
{
	usercmd_t cmd{};
	events.clear();
	IN_JoyMove(0.01f, &cmd);
	return cmd;
}

static void TestRegistration()
{
	for (const char *name : {"cl_hidextra", "cl_hideadmin", "hud_weaponautoswitch"})
	{
		assert(variables.count(name));
		const auto &var = variables.at(name);
		assert((FCVAR_ARCHIVE | FCVAR_USERINFO) == var.flags);
		const char *expected = std::strcmp(name, "hud_weaponautoswitch") == 0 ? "1" : "0";
		assert(0 == std::strcmp(expected, var.string));
	}
	for (const char *name : {"cl_upspeed", "cl_forwardspeed", "cl_backspeed", "cl_sidespeed", "cl_chasedist"})
		assert(!variables.count(name));
	assert(&variables.at("cl_particles_max") == cl_particles_max && 800 == cl_particles_max->value);
	assert(&variables.at("cl_texture_lod") == cl_texture_lod && 0 == std::strcmp("-0.6", cl_texture_lod->string));
	auto position = [](const char *name) {
		auto it = std::find(registrations.begin(), registrations.end(), name);
		assert(it != registrations.end());
		return it;
	};
	assert(position("cl_waterdist") < position("cl_portal_quality"));
	assert(position("cl_portal_quality") < position("cl_vr"));
	assert(position("cl_vr") < position("cl_discord"));

	assert(KB_Find("in_graph") && KB_Find("in_mlook") && KB_Find("in_jlook"));
	static kbutton_t key{}, duplicate{};
	const std::string longName(35, 'a');
	const std::string stored = longName.substr(0, 31);
	KB_Add(longName.c_str(), &key);
	KB_Add(longName.c_str(), &duplicate);
	KB_Add(stored.c_str(), &duplicate);
	assert(&key == KB_Find(stored.c_str()));
}

static void TestJoystick()
{
	assert(variables.count("joybindthreshold") && std::fabs(variables.at("joybindthreshold").value - 0.15f) < 0.000001f);
	assert(variables.count("joyaxisoffset") && 0 == variables.at("joyaxisoffset").value);
	variables.at("joystick").value = 1;
	variables.at("joyadvanced").value = 1;
	variables.at("joyadvaxisx").value = 3; // strafe
	variables.at("joyadvaxisy").value = 1; // forward
	variables.at("joybindthreshold").value = 0.25f;
	Joy_AdvancedUpdate_f();
	joy_avail = joy_advancedinit = 1;

	for (int axis = 0; axis < 6; ++axis)
	{
		const int positive = 191 + axis * 2;
		const int negative = positive + 1;
		pdwRawValue[axis] = 8192;
		Move();
		assert(events.empty());
		pdwRawValue[axis] = 16384;
		usercmd_t cmd = Move();
		assert(std::vector<int>{positive} == events);
		if (axis == 0)
			assert(-127.5f == cmd.sidemove);
		if (axis == 1)
			assert(-127.5f == cmd.forwardmove);
		Move();
		assert(events.empty());
		pdwRawValue[axis] = -16384;
		Move();
		assert((std::vector<int>{-positive, negative} == events));
		pdwRawValue[axis] = 0;
		Move();
		assert(std::vector<int>{-negative} == events);
	}

	pdwRawValue[4] = 8192;
	variables.at("joyaxisoffset").value = 1;
	Move();
	assert(std::vector<int>{199} == events);
	variables.at("joyaxisoffset").value = 0;
	variables.at("joystick").value = 0;
	Move();
	assert(std::vector<int>{-199} == events);
	variables.at("joystick").value = 1;
	Move();
	assert(events.empty());

	pdwRawValue[5] = 32767;
	Move();
	assert(std::vector<int>{201} == events);
	attached = false;
	Move();
	assert(std::vector<int>{-201} == events);
	attached = true;
	pdwRawValue[5] = 32767;
	Move();
	events.clear();
	IN_ClearStates();
	IN_ClearStates();
	assert(std::vector<int>{-201} == events);
	Move();
	assert(events.empty());
}

static void TestAngles()
{
	// Zero sensitivity on both axes isolates normalization from physical mouse motion.
	static cvar_t zero{}, follow{};
	m_pitch = m_yaw = m_forward = lookstrafe = &zero;
	cam_followaim = &follow;
	gEngfuncs.GetClientTime = []() { return 1.0f; };
	static float yaw;
	gEngfuncs.GetViewAngles = [](float *angles) { angles[0] = angles[2] = 0; angles[1] = yaw; };
	gEngfuncs.SetViewAngles = [](float *angles) { yaw = angles[1]; };

	float small[] = {-0.001f, 0.002f, 0};
	IN_CameraMouseLook(small);
	assert(std::fabs(small[0] + 0.001f) < 0.000001f);
	assert(std::fabs(small[1] - 0.002f) < 0.000001f);

	struct Sample { float input, expected; };
	const Sample cases[] = {
		{-720, 0}, {-450, 270}, {-360, 0}, {-0.25f, 359.75f}, {-0.000001f, 0},
		{-0.000015f, 0}, {-0.000016f, std::nextafter(360.0f, 0.0f)},
		{0, 0}, {360, 0}, {720.25f, 0.25f}
	};
	for (const auto &sample : cases)
	{
		yaw = sample.input;
		usercmd_t cmd{};
		IN_MouseMove(0.01f, &cmd);
		assert(sample.expected == yaw);
		float camera[] = {0, sample.input, 0};
		IN_CameraMouseLook(camera);
		assert(sample.expected == camera[1]);
	}

	follow.value = 1;
	float right[] = {480, 450, 0};
	float left[] = {-480, -450, 0};
	IN_CameraMouseLook(right);
	IN_CameraMouseLook(left);
	assert(90 == right[0] && 60 == right[1]);
	assert(-90 == left[0] && 300 == left[1]);
}

extern "C" void TestClientInput()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.GetClientTime = []() { return 0.0f; };
	gEngfuncs.pfnHookUserMsg = [](char *, pfnUserMsgHook) { return 1; };
	gEngfuncs.pfnRegisterVariable = [](char *name, char *value, int flags) {
		assert(!variables.count(name));
		registrations.push_back(name);
		cvar_t &var = variables[name];
		var.name = name;
		var.flags = flags;
		var.string = value;
		var.value = std::atof(value);
		return &var;
	};
	gEngfuncs.pfnAddCommand = [](char *, void (*)()) { return 1; };
	gEngfuncs.CheckParm = [](char *, char **) { return 1; };
	gEngfuncs.GetViewAngles = [](float *angles) { angles[0] = angles[1] = angles[2] = 0; };
	gEngfuncs.SetViewAngles = [](float *) {};
	gEngfuncs.Key_Event = [](int key, int down) { events.push_back(down ? key : -key); };
	InitInput();
	gHUD.m_Ammo.Init();
	TestRegistration();
	cvar_t limit{};
	limit.value = 90;
	cl_pitchup = cl_pitchdown = &limit;
	TestAngles();
	TestJoystick();
	pdwRawValue[4] = 32767;
	Move();
	events.clear();
	ShutdownInput();
	assert(!KB_Find("in_mlook"));
	assert(std::vector<int>{-199} == events);
	gHUD.Shutdown();
}
