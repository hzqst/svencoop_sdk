// Load with the Linux client_extras launcher and the TestClientViewDemo entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "hud.h"
#include "cl_util.h"
#include "demo_api.h"
#include "demo.h"
#include "Exports.h"
#include "ref_params.h"
#include "cl_entity.h"
#include <cassert>
#include <cstring>
#include <vector>

void V_CalcIntermissionRefdef(ref_params_t *params);
extern vec3_t v_cl_angles, v_origin, v_angles;

static void TestIntermission()
{
	static cl_entity_t player{}, weapon{};
	gEngfuncs.GetLocalPlayer = []() { return &player; };
	gEngfuncs.GetViewModel = []() { return &weapon; };

	ref_params_t params{};
	params.simorg[0] = 10;
	params.cl_viewangles[0] = 34;
	v_cl_angles[0] = 99;
	V_CalcIntermissionRefdef(&params);
	assert(99 == v_cl_angles[0]);
	assert(10 == params.vieworg[0] && 10 == v_origin[0]);
	assert(params.viewangles[0] == v_angles[0]);
}

static void TestDemoRecords()
{
	static demo_api_t demo{};
	static std::vector<unsigned char> record;
	gEngfuncs.pDemoAPI = &demo;
	demo.WriteBuffer = [](int size, unsigned char *data) {
		record.assign(data, data + size);
	};

	float zoom = 40;
	Demo_WriteBuffer(TYPE_ZOOM, sizeof(zoom), reinterpret_cast<unsigned char *>(&zoom));
	assert(sizeof(int) + sizeof(zoom) == record.size());
	Demo_ReadBuffer(record.size(), record.data());
	assert(zoom == g_demozoom);

	const int capacity = 32 * 1024;
	std::vector<unsigned char> payload(capacity - sizeof(int), 7);
	Demo_WriteBuffer(TYPE_ZOOM, payload.size(), payload.data());
	assert(capacity == record.size());
	assert(0 == std::memcmp(record.data() + sizeof(int), payload.data(), payload.size()));

	Demo_WriteBuffer(TYPE_ZOOM, 0, nullptr);
	assert(sizeof(int) == record.size());
	int type;
	std::memcpy(&type, record.data(), sizeof(type));
	assert(TYPE_ZOOM == type);

	record.clear();
	payload.push_back(0);
	Demo_WriteBuffer(TYPE_ZOOM, payload.size(), payload.data());
	Demo_WriteBuffer(TYPE_ZOOM, -1, payload.data());
	Demo_WriteBuffer(TYPE_ZOOM, 1, nullptr);
	assert(record.empty());
}

extern "C" void TestClientViewDemo()
{
	TestIntermission();
	TestDemoRecords();
}
