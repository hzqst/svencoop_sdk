// Load with the Linux client_extras launcher and the TestClientPrediction entry point.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"
#include "usercmd.h"
#include "entity_state.h"
#include "com_weapons.h"
#include "pm_shared.h"
#include "event_flags.h"
#include <cassert>

static const int PredictedModel = 85;

static void TestSelection( int model, int observer, int flags, int deadflag, bool expectSwitch )
{
	local_state_t from{};
	from.client.health = 100;
	from.client.m_iId = WEAPON_GLOCK;
	from.client.viewmodel = model;
	from.client.iuser1 = observer;
	from.client.flags = flags;
	from.client.deadflag = deadflag;
	from.client.m_flNextAttack = 1;
	from.weapondata[WEAPON_PYTHON].m_iId = WEAPON_PYTHON;
	from.weapondata[WEAPON_PYTHON].m_iClip = 2;

	usercmd_t cmd{};
	cmd.weaponselect = WEAPON_PYTHON;
	local_state_t to = from;
	HUD_PostRunCmd( &from, &to, &cmd, 0, 1.0, 1 );

	assert( ( expectSwitch ? WEAPON_PYTHON : WEAPON_GLOCK ) == to.client.m_iId );
	assert( ( expectSwitch ? 0 : WEAPON_PYTHON ) == cmd.weaponselect );
	const int originalModel = observer == OBS_ROAMING ? 0 : model;
	assert( ( expectSwitch ? PredictedModel : originalModel ) == to.client.viewmodel );
}

static void TestShot( int weaponId, int clip, bool zoom )
{
	CBasePlayerWeapon &weapon = *g_pWpns[weaponId];
	static int events;
	static const edict_t *invoker;
	static int iparam1, bparam1, bparam2;
	gEngfuncs.pfnPlaybackEvent = []( int flags, const edict_t *owner, unsigned short, float,
		float *, float *, float, float, int i1, int, int b1, int b2 ) {
		assert( FEV_NOTHOST == flags );
		++events;
		invoker = owner;
		iparam1 = i1;
		bparam1 = b1;
		bparam2 = b2;
	};

	local_state_t state{};
	g_finalstate = &state;
	g_runfuncs = true;
	events = 0;
	weapon.m_iClip = clip;
	weapon.m_fInZoom = zoom;
	weapon.PrimaryAttack();
	g_finalstate = NULL;
	g_runfuncs = false;
	assert( 1 == events );
	assert( weapon.m_hPlayer->edict() == invoker );
	assert( ( weaponId == WEAPON_SNIPERRIFLE && clip == 1 ) == iparam1 );
	assert( ( weaponId == WEAPON_MP5 && zoom ) == bparam1 );
	assert( ( weaponId == WEAPON_SNIPERRIFLE && zoom ) == bparam2 );
	assert( clip - 1 == weapon.m_iClip );
}

class AmmoReceiver : public CBasePlayer
{
public:
	bool called = false;

	int GiveAmmo( int, const char *, int, bool fromWeapon, int * ) override
	{
		called = true;
		assert( !fromWeapon );
		return -1;
	}
};

extern "C" void TestClientPrediction()
{
	gEngfuncs.GetClientTime = []() { return 1.0f; };
	gEngfuncs.GetMaxClients = []() { return 32; };
	gEngfuncs.GetViewModel = []() -> cl_entity_t * { return NULL; };
	gEngfuncs.pfnWeaponAnim = []( int, int ) {};
	gEngfuncs.pfnPrecacheEvent = []( int, const char * ) -> unsigned short { return 1; };
	gEngfuncs.CL_LoadModel = []( const char *, int *index ) -> model_s * {
		*index = PredictedModel;
		return NULL;
	};

	cvar_t prediction{};
	prediction.value = 1;
	cl_lw = &prediction;
	const int glockModel = 11;
	TestSelection( glockModel, OBS_NONE, 0, DEAD_NO, true );
	TestSelection( 0, OBS_NONE, 0, DEAD_NO, true );
	TestSelection( 0, OBS_NONE, FL_NOWEAPONS, DEAD_NO, false );
	TestSelection( glockModel, OBS_NONE, FL_NOWEAPONS, DEAD_NO, false );
	TestSelection( 0, OBS_NONE, 0, DEAD_DISCARDBODY + 1, false );
	TestSelection( glockModel, OBS_IN_EYE, 0, DEAD_NO, false );
	TestSelection( glockModel, OBS_ROAMING, 0, DEAD_NO, false );
	cl_lw = NULL;

	TestShot( WEAPON_MP5, 2, true );
	TestShot( WEAPON_MP5, 2, false );
	TestShot( WEAPON_SNIPERRIFLE, 2, true );
	TestShot( WEAPON_SNIPERRIFLE, 1, true );
	TestShot( WEAPON_SNIPERRIFLE, 1, false );

	CShockRifle unowned{};
	assert( !unowned.Deploy() );
	CBasePlayerWeapon &shock = *g_pWpns[WEAPON_SHOCKRIFLE];
	shock.m_hPlayer->m_rgAmmo[shock.m_iPrimaryAmmoType] = 1;
	shock.m_hPlayer->m_fGrappleFired = true;
	assert( shock.Deploy() );
	assert( !shock.m_hPlayer->m_fGrappleFired );

	AmmoReceiver receiver{};
	CPlayerAmmo ammo( 5, "9mm", 100 );
	assert( !ammo.AddAmmo( &receiver ) );
	assert( receiver.called );
}
