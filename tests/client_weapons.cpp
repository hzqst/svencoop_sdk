// Build a Linux i386 shared module with the client flags and client.so.
// Run the launcher from client_extras.cpp with the module path and TestClientWeapons.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"
#include "weaponinfo.h"
#include "hud_iface.h"
#include <cassert>
#include <cstring>
#include <new>

static void TestBaseEntityConstruction()
{
	// Static prediction entities start in zeroed storage, which can hide missing initializers.
	alignas( CBaseEntity ) unsigned char storage[sizeof( CBaseEntity )];
	memset( storage, 0xA5, sizeof( storage ) );
	CBaseEntity *entity = ::new ( storage ) CBaseEntity;

	// Compare the handle without following a potentially stale edict pointer.
	const CEntityHandle<CBaseEntity> empty{};
	assert( 0 == memcmp( &empty, &entity->m_hGoalEnt, sizeof( empty ) ) );
	assert( NULL == entity->m_pLink );
	assert( g_vecZero == entity->m_vecOriginalRenderColor );
	entity->~CBaseEntity();
}

static void TestTwoStageReload( CBasePlayerWeapon &weapon, int endAnim )
{
	weapon.Reload();
	assert( weapon.m_fInReload && endAnim == weapon.m_iSpecialState );

	weapon_data_t data{};
	weapon.GetWeaponData( &data );
	assert( endAnim == data.fuser1 );
	weapon.m_iSpecialState = 0;
	weapon.SetWeaponData( &data );
	assert( endAnim == weapon.m_iSpecialState );

	weapon.WeaponIdle();
	assert( endAnim == weapon.m_iSpecialState );
	weapon.m_flTimeWeaponIdle = 0;
	weapon.WeaponIdle();
	assert( endAnim == weapon.m_hPlayer->pev->weaponanim );
	assert( 0 == weapon.m_iSpecialState );
	weapon.GetWeaponData( &data );
	assert( 0 == data.fuser1 );
}

static void TestSilencer( CBasePlayerWeapon &weapon )
{
	weapon.m_fInZoom = true;
	weapon.SecondaryAttack();
	assert( GLOCK_SILENCER_ADD == weapon.m_iSpecialState );
	weapon.m_flTimeWeaponIdle = 0;
	weapon.WeaponIdle();
	assert( GLOCK_BODY_SILENCER == weapon.pev->body );
	assert( GLOCK_SILENCER_NONE == weapon.m_iSpecialState );
	weapon_data_t data{};
	weapon.GetWeaponData( &data );
	assert( GLOCK_BODY_SILENCER == data.m_iWeaponState );

	weapon.SecondaryAttack();
	assert( GLOCK_SILENCER_REMOVE == weapon.m_iSpecialState );
	weapon.m_flTimeWeaponIdle = 0;
	weapon.WeaponIdle();
	assert( GLOCK_BODY_PLAIN == weapon.pev->body );
	assert( GLOCK_SILENCER_NONE == weapon.m_iSpecialState );
	weapon.GetWeaponData( &data );
	assert( GLOCK_BODY_PLAIN == data.m_iWeaponState );
}

static void TestSporeReload( CSporeLauncher &launcher )
{
	CBasePlayerWeapon &weapon = launcher;
	weapon_data_t data{};
	data.iuser3 = SPORE_RELOAD_LOADED;
	data.fuser1 = 1;
	weapon.SetWeaponData( &data );
	assert( 1 == weapon.m_iSpecialState );
	assert( SPORE_RELOAD_LOADED == launcher.m_ReloadState );
	weapon.m_iSpecialState = 0;
	data.iuser3 = SPORE_RELOAD_NONE;
	weapon.GetWeaponData( &data );
	assert( SPORE_RELOAD_LOADED == data.iuser3 );
}

static void TestCrossbowHolster( CBasePlayer &player )
{
	CCrossbow bow{};
	bow.m_fInReload = true;
	bow.Holster();
	assert( !bow.m_fInReload );

	bow.m_hPlayer = &player;
	bow.m_fInZoom = true;
	player.pev->viewmodel = 1;
	bow.Holster();
	assert( !bow.m_fInZoom );
	assert( 0 == player.pev->viewmodel );
	assert( 0.5f == player.m_flNextAttack );

	// A recycled edict must not receive the old weapon's holster effects.
	++player.edict()->serialnumber;
	player.pev->viewmodel = 1;
	player.m_flNextAttack = 0;
	bow.m_fInReload = true;
	bow.m_fInZoom = true;
	bow.Holster();
	assert( !bow.m_fInReload );
	assert( 1 == player.pev->viewmodel );
	assert( 0 == player.m_flNextAttack );
}

extern "C" void TestClientWeapons()
{
	TestBaseEntityConstruction();
	gEngfuncs.pfnWeaponAnim = []( int, int ) {};
	edict_t owner{};
	CBasePlayer player{};
	player.pev = &owner.v;
	owner.v.pContainingEntity = &owner;
	owner.pvPrivateData = &player;
	player.m_rgAmmo[0] = 1;

	CM249 saw{};
	CSniperRifle sniper{};
	CGlock glock{};
	CSporeLauncher launcher{};
	CBasePlayerWeapon *weapons[] = { &saw, &sniper, &glock, &launcher };
	entvars_t vars[ARRAYSIZE( weapons )]{};
	for ( int i = 0; i < ARRAYSIZE( weapons ); ++i )
	{
		weapons[i]->pev = &vars[i];
		weapons[i]->m_hPlayer = &player;
	}

	saw.Reload();
	assert( M249_RELOAD_END == saw.m_iSpecialState );
	saw.Holster();
	assert( !saw.m_fInReload && 0 == saw.m_iSpecialState );
	TestTwoStageReload( saw, M249_RELOAD_END );

	sniper.m_iClip = 1;
	sniper.Reload();
	assert( sniper.m_fInReload && 0 == sniper.m_iSpecialState );
	sniper.Holster();
	sniper.m_iClip = 0;
	TestTwoStageReload( sniper, SNIPERRIFLE_RELOAD2 );
	TestSilencer( glock );
	TestSporeReload( launcher );
	TestCrossbowHolster( player );
	assert( g_vecZero == UTIL_VecToAngles( Vector( 1, 2, 3 ) ) );
}
