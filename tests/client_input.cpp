// Load with the Linux client_extras launcher and the TestClientInput entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "usercmd.h"
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

void IN_Init();
void IN_Shutdown();
extern "C" void IN_ClearStates();
void IN_JoyMove(float frametime, usercmd_t *cmd);
void Joy_AdvancedUpdate_f();
extern int joy_avail, joy_advancedinit, pdwRawValue[];
extern cvar_t *cl_pitchup, *cl_pitchdown;

static std::map<std::string, cvar_t> variables;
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

static void TestJoystick()
{
	assert(variables.count("cl_portal_quality") && variables.count("cl_particles_max") && variables.count("cl_texture_lod"));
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

extern "C" void TestClientInput()
{
	gEngfuncs.pfnRandomLong = [](int32 low, int32) { return low; };
	gEngfuncs.pfnRegisterVariable = [](char *name, char *value, int) {
		cvar_t &var = variables[name];
		var.string = value;
		var.value = std::atof(value);
		return &var;
	};
	gEngfuncs.pfnAddCommand = [](char *, void (*)()) { return 1; };
	gEngfuncs.CheckParm = [](char *, char **) { return 1; };
	gEngfuncs.GetViewAngles = [](float *angles) { angles[0] = angles[1] = angles[2] = 0; };
	gEngfuncs.SetViewAngles = [](float *) {};
	gEngfuncs.Key_Event = [](int key, int down) { events.push_back(down ? key : -key); };
	cvar_t limit{};
	limit.value = 90;
	cl_pitchup = cl_pitchdown = &limit;
	IN_Init();
	TestJoystick();
	pdwRawValue[4] = 32767;
	Move();
	events.clear();
	IN_Shutdown();
	assert(std::vector<int>{-199} == events);
}
