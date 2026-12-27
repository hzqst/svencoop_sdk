// Run from the repository root inside the Scout i386 build container.
// b=build/scout/debug
// flags=$(sed -n 's/^CXX_[A-Z]* = //p' "$b/CMakeFiles/svencoopdll.dir/flags.make")
// g++-9 $flags tests/server_gameplay.cpp "$b/server.so" -o "$b/server_gameplay"
// LD_LIBRARY_PATH="$b" "$b/server_gameplay"
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "decals.h"
#include "schedule.h"
#include "hwgrunt.h"
#include "robotgrunt.h"
#include "player.h"
#include "weapons.h"
#include "grapple.h"
#include "gamerules.h"
#include "squeakgrenade.h"
#include "squadtalkmonster.h"
#include "voltigore.h"
#include "CMap.h"
#include "WorldModels.h"
#include "item_inventory.h"
#include "effects.h"
#include "func_tank.h"
#include "CAdvFuncVehicle.h"
#include "saverestore.h"
#include "CBasePickupObject.h"
#include "server_sound.h"
#include "user_messages.h"
#include "studio.h"
#include "animation.h"
#include "scriptevent.h"
#include "scripted.h"
#include "server_support.h"
#include "CHashStringPool.h"
#include "CVoteManager.h"
#include <algorithm>
#include <cassert>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" void monster_bigmomma( entvars_t * );
extern "C" void env_beverage( entvars_t * );
extern "C" void game_counter( entvars_t * );
extern "C" void game_slot_counter( entvars_t * );
extern "C" void func_tank( entvars_t * );
extern "C" void func_tankrocket( entvars_t * );
extern "C" void func_tanklaser( entvars_t * );
extern "C" void env_laser( entvars_t * );
extern "C" void env_lightning( entvars_t * );
extern "C" void item_sodacan( entvars_t * );
extern "C" void monster_rat( entvars_t * );
extern "C" void monster_cockroach( entvars_t * );
extern "C" void monster_bloater( entvars_t * );
extern "C" void hornet( entvars_t * );
extern "C" void monster_headcrab( entvars_t * );
extern "C" void monster_babycrab( entvars_t * );
extern "C" void monster_apache( entvars_t * );
extern "C" void hvr_rocket( entvars_t * );
extern "C" void monster_babygarg( entvars_t * );
extern "C" void monster_osprey( entvars_t * );
extern "C" void monster_blkop_osprey( entvars_t * );
extern "C" void monster_barney( entvars_t * );
extern "C" void monster_tentacle( entvars_t * );
extern "C" void monster_tentaclemaw( entvars_t * );
extern "C" void monster_hwgrunt( entvars_t * );
extern "C" void monster_human_assassin( entvars_t * );
extern "C" void monster_human_grunt( entvars_t * );
extern "C" void monster_human_torch_ally( entvars_t * );
extern "C" void monster_bodyguard( entvars_t * );
extern "C" void monster_miniturret( entvars_t * );
extern "C" void monster_sentry( entvars_t * );
extern "C" void monster_gargantua( entvars_t * );
extern "C" void monster_nihilanth( entvars_t * );
extern "C" void nihilanth_energy_ball( entvars_t * );
extern "C" void scripted_sequence( entvars_t * );
extern "C" void aiscripted_sequence( entvars_t * );
extern "C" void monster_furniture( entvars_t * );
extern "C" void infodecal( entvars_t * );
extern "C" void monster_human_grunt_ally( entvars_t * );
extern "C" void monster_human_medic_ally( entvars_t * );
extern "C" void monster_male_assassin( entvars_t * );
extern "C" void monster_grunt_ally_repel( entvars_t * );
extern "C" void monster_medic_ally_repel( entvars_t * );
extern "C" void monster_torch_ally_repel( entvars_t * );
extern "C" void monster_hwgrunt_repel( entvars_t * );
extern "C" void monster_robogrunt_repel( entvars_t * );
extern "C" void monster_robogrunt( entvars_t * );
extern "C" void monster_shocktrooper( entvars_t * );
extern "C" void func_ladder( entvars_t * );
extern "C" void speaker( entvars_t * );
extern "C" void trigger_changelevel( entvars_t * );
extern "C" void monster_alien_controller( entvars_t * );
extern "C" void controller_head_ball( entvars_t * );
extern "C" void controller_energy_ball( entvars_t * );
extern "C" void monster_bullchicken( entvars_t * );
extern "C" void squidspit( entvars_t * );
extern "C" void monster_houndeye( entvars_t * );
extern "C" void monster_ichthyosaur( entvars_t * );
extern "C" void monster_kingpin( entvars_t * );
extern "C" void kingpin_teleport_check( entvars_t * );
extern "C" void voltigoreshock( entvars_t * );
extern "C" void grappletongue( entvars_t * );

static edict_t *nextEntity;
static int alerts;
static int messages;
static std::vector<std::string> models;

static void CountAlert( ALERT_TYPE, char *, ... )
{
	++alerts;
}

struct TestEdict : edict_t
{
	TestEdict() : edict_t{}
	{
		v.pContainingEntity = this;
	}

	void ExpectCreation( const char *name )
	{
		assert( !nextEntity );
		v.classname = MAKE_STRING( name );
		nextEntity = this;
	}

	~TestEdict()
	{
		if ( pvPrivateData )
		{
			static_cast<CBaseEntity *>( pvPrivateData )->~CBaseEntity();
			std::free( pvPrivateData );
		}
	}
};

static void InitEngine()
{
	g_engfuncs.pfnAlertMessage = CountAlert;
	g_engfuncs.pfnCVarGetFloat = []( const char * ) { return 0.0f; };
	g_engfuncs.pfnRemoveEntity = []( edict_t *ed ) { ed->free = true; };
	g_engfuncs.pfnPvAllocEntPrivateData = []( edict_t *ed, int32 size ) {
		ed->pvPrivateData = std::calloc( 1, size );
		assert( ed->pvPrivateData );
		return ed->pvPrivateData;
	};
	g_engfuncs.pfnEntOffsetOfPEntity = []( const edict_t *ed ) { return ed ? 1 : 0; };
	g_engfuncs.pfnPEntityOfEntOffset = []( int offset ) -> edict_t * {
		static edict_t world{};
		assert( !offset );
		return &world;
	};
	g_engfuncs.pfnCreateNamedEntity = []( int name ) {
		edict_t *ed = nextEntity;
		nextEntity = nullptr;
		assert( ed && !std::strcmp( STRING( ed->v.classname ), STRING( name ) ) );
		return ed;
	};
	g_engfuncs.pfnRandomLong = []( int32 low, int32 ) { return low; };
	g_engfuncs.pfnRandomFloat = []( float low, float ) { return low; };
	g_engfuncs.pfnSetSize = []( edict_t *, const float *, const float * ) {};
	g_engfuncs.pfnSetOrigin = []( edict_t *ed, const float *origin ) { ed->v.origin = Vector( origin ); };
	g_engfuncs.pfnPrecacheModel = []( char *name ) {
		models.emplace_back( name );
		return int( models.size() );
	};
	g_engfuncs.pfnSetModel = []( edict_t *ed, const char *name ) { ed->v.model = MAKE_STRING( name ); };
	g_engfuncs.pfnGetModelPtr = []( edict_t * ) -> void * { return nullptr; };
	g_engfuncs.pfnMakeVectors = []( const float * ) { gpGlobals->v_forward = Vector( 0, 1, 0 ); };
	g_engfuncs.pfnVecToAngles = []( const float *, float *angles ) { std::fill_n( angles, 3, 0.0f ); };
	g_engfuncs.pfnIndexOfEdict = []( const edict_t * ) { return 1; };
	g_engfuncs.pfnPointContents = []( const float * ) { return CONTENTS_EMPTY; };
	g_engfuncs.pfnFindEntityInSphere = []( edict_t *, const float *, float ) -> edict_t * { return nullptr; };
	g_engfuncs.pfnMessageBegin = []( int, int, const float *, edict_t * ) { ++messages; };
	g_engfuncs.pfnWriteByte = []( int ) {};
	g_engfuncs.pfnWriteShort = []( int ) {};
	g_engfuncs.pfnWriteCoord = []( float ) {};
	g_engfuncs.pfnWriteAngle = []( float ) {};
	g_engfuncs.pfnGetAttachment = []( const edict_t *, int, float *origin, float *angles ) {
		std::fill_n( origin, 3, 0.0f );
		std::fill_n( angles, 3, 0.0f );
	};
	g_engfuncs.pfnMessageEnd = []() {};
}

static void TestLightningSave( bool legacy )
{
	TestEdict sourceEd, targetEd, activatorEd, callerEd;
	env_lightning( &sourceEd.v );
	env_lightning( &targetEd.v );
	auto source = static_cast<CBeam *>( CBaseEntity::Instance( &sourceEd ) );
	auto target = static_cast<CBeam *>( CBaseEntity::Instance( &targetEd ) );
	auto activator = GetClassPtr( (CBaseEntity *)&activatorEd.v );
	auto caller = GetClassPtr( (CBaseEntity *)&callerEd.v );

	char buffer[16384] = {};
	char *tokens[512] = {};
	ENTITYTABLE entries[3] = {};
	entries[0].pent = &sourceEd;
	entries[1].pent = &activatorEd;
	entries[2].pent = &callerEd;
	SAVERESTOREDATA data = {};
	data.pCurrentData = data.pBaseData = buffer;
	data.bufferSize = sizeof( buffer );
	data.pTokens = tokens;
	data.tokenCount = ARRAYSIZE( tokens );
	data.pTable = entries;
	data.tableCount = ARRAYSIZE( entries );
	for ( int i = 0; i < data.tableCount; ++i )
		entries[i].id = i;

	CSave save( &data );
	if ( legacy )
	{
		struct StrikeTargets
		{
			EHANDLE m_hStrikeActivator;
			EHANDLE m_hStrikeCaller;
		} old;
		old.m_hStrikeActivator = activator;
		old.m_hStrikeCaller = caller;
		TYPEDESCRIPTION fields[] = {
			DEFINE_FIELD( StrikeTargets, m_hStrikeActivator, FIELD_EHANDLE ),
			DEFINE_FIELD( StrikeTargets, m_hStrikeCaller, FIELD_EHANDLE ),
		};
		assert( source->CBaseEntity::Save( save ) );
		assert( save.WriteFields( "CLightning", &old, fields, ARRAYSIZE( fields ) ) );
	}
	else
	{
		source->m_hActivator = activator;
		source->m_hCaller = caller;
		assert( source->Save( save ) );
	}

	entries[0].size = data.size;
	data.size = 0;
	data.pCurrentData = buffer;
	CRestore restore( &data );
	assert( target->Restore( restore ) );
	assert( entries[0].size == data.size );
	assert( activator == target->m_hActivator );
	assert( caller == target->m_hCaller );
}

static void TestBeamDamage()
{
	struct Target : CBaseEntity
	{
		entvars_t *attacker = nullptr;
		void TraceAttack( entvars_t *from, float, Vector, TraceResult *, int ) override { attacker = from; }
	};

	TestEdict beamEd, owner, hit;
	auto beam = GetClassPtr( (CBeam *)&beamEd.v );
	auto target = GetClassPtr( (Target *)&hit.v );
	TraceResult trace{};
	trace.pHit = &hit;
	trace.vecEndPos = Vector( 1, 0, 0 );
	beamEd.v.owner = &owner;
	beam->BeamDamage( &trace );
	assert( !target->attacker );
	beamEd.v.dmg = 5;
	beam->BeamDamage( &trace );
	assert( &owner.v == target->attacker );
	beamEd.v.owner = nullptr;
	beam->BeamDamage( &trace );
	assert( &beamEd.v == target->attacker );
}

// The standalone test executable has no engine filesystem for map and plugin startup.
// Supply only the constructor here and exercise the multiplayer methods in server.so.
CHalfLifeMultiplay::CHalfLifeMultiplay() = default;

static void TestMultiplayerRules()
{
	struct Rules : CHalfLifeMultiplay
	{
		using CHalfLifeMultiplay::ChangeLevel;
		using CHalfLifeMultiplay::m_flIntermissionEndTime;
		int PlayerRelationship( CBaseEntity *, CBaseEntity * ) override { return GR_TEAMMATE; }
	} rules;

	auto saved = g_engfuncs;
	auto oldRules = g_pGameRules;
	g_pGameRules = &rules;
	TestEdict client, other, item;
	auto player = GetClassPtr( (CBasePlayer *)&client.v );
	auto ally = GetClassPtr( (CBasePlayer *)&other.v );
	assert( !rules.FPlayerCanTakeDamage( player, ally ) );
	assert( rules.FPlayerCanTakeDamage( player, player ) );
	other.v.solid = SOLID_BSP;
	assert( rules.FPlayerCanTakeDamage( player, ally ) );
	client.v.flags |= FL_GODMODE;
	assert( !rules.FPlayerCanTakeDamage( player, ally ) );
	assert( rules.FPlayerCanTakeDamage( player, nullptr ) );

	static float drop, delay, stay, chatTime;
	g_engfuncs.pfnCVarGetFloat = []( const char *name ) {
		if ( !std::strcmp( name, "mp_weapon_droprules" ) ) return drop;
		if ( !std::strcmp( name, "mp_weapon_respawndelay" ) ) return delay;
		if ( !std::strcmp( name, "mp_weaponstay" ) ) return stay;
		if ( !std::strcmp( name, "mp_chattime" ) ) return chatTime;
		if ( !std::strcmp( name, "mp_nextmap_parted_mapcfg_limit" ) ) return 1.0f;
		return 0.0f;
	};
	for ( int policy : { 0, 1, 2, 3 } )
	{
		drop = policy;
		assert( ( policy == 1 ? GR_PLR_DROP_GUN_ACTIVE : policy == 2 ? GR_PLR_DROP_GUN_ALL : GR_PLR_DROP_GUN_NO )
		        == rules.DeadPlayerWeapons( player ) );
		assert( ( policy == 1 ? GR_PLR_DROP_AMMO_ACTIVE : policy == 2 ? GR_PLR_DROP_AMMO_ALL : GR_PLR_DROP_AMMO_NO )
		        == rules.DeadPlayerAmmo( player ) );
	}
	drop = 2;
	client.v.iuser1 = 1;
	assert( GR_PLR_DROP_GUN_NO == rules.DeadPlayerWeapons( player ) );
	assert( GR_PLR_DROP_AMMO_NO == rules.DeadPlayerAmmo( player ) );

	auto weapon = GetClassPtr( (CBasePlayerWeapon *)&item.v );
	weapon->OnCreate();
	weapon->m_iId = WEAPON_CROWBAR;
	auto &flags = CBasePlayerItem::ItemInfoArray[weapon->m_iId].iFlags;
	const int oldFlags = flags;
	stay = 1;
	delay = 7;
	flags = 0;
	assert( gpGlobals->time == rules.FlWeaponRespawnTime( weapon ) );
	for ( int flag : { ITEM_FLAG_LIMITINWORLD, ITEM_FLAG_IGNOREWEAPONSTAY } )
	{
		flags = flag;
		assert( gpGlobals->time + delay == rules.FlWeaponRespawnTime( weapon ) );
	}
	flags = oldFlags;
	for ( int flag : { SF_NORESPAWN, SF_DELAYREMOVE, SF_GIVENITEM } )
	{
		item.v.spawnflags = flag;
		assert( GR_WEAPON_RESPAWN_NO == rules.WeaponShouldRespawn( weapon ) );
	}
	item.v.spawnflags = 0;
	delay = -1;
	assert( GR_WEAPON_RESPAWN_NO == rules.WeaponShouldRespawn( weapon ) );
	delay = -2;
	stay = 0;
	assert( GR_WEAPON_RESPAWN_YES == rules.WeaponShouldRespawn( weapon ) );
	assert( gpGlobals->time + weapon->GetRespawnTime() == rules.FlWeaponRespawnTime( weapon ) );
	KeyValueData custom{};
	custom.szKeyName = (char *) "m_flCustomRespawnTime";
	custom.szValue = (char *) "3.5";
	weapon->KeyValue( &custom );
	assert( custom.fHandled );
	assert( gpGlobals->time + 3.5f == rules.FlWeaponRespawnTime( weapon ) );

	extern bool g_fGameOver;
	const bool oldGameOver = g_fGameOver;
	static std::string cycle, commands, overrideMap, changed, executed;
	g_engfuncs.pfnCVarGetString = []( const char *name ) {
		if ( !std::strcmp( name, "mp_nextmap_cycle" ) ) return cycle.c_str();
		if ( !std::strcmp( name, "mp_nextmap_cycle_cmds" ) ) return commands.c_str();
		if ( !std::strcmp( name, "mp_nextmap" ) ) return overrideMap.c_str();
		return "";
	};
	g_engfuncs.pfnCVarSetString = []( const char *name, const char *value ) {
		if ( !std::strcmp( name, "mp_nextmap_cycle" ) ) cycle = value;
		if ( !std::strcmp( name, "mp_nextmap_cycle_cmds" ) ) commands = value;
		if ( !std::strcmp( name, "mp_nextmap" ) ) overrideMap = value;
	};
	g_engfuncs.pfnCVarSetFloat = []( const char *, float ) {};
	g_engfuncs.pfnWriteString = []( const char * ) {};
	g_engfuncs.pfnIsMapValid = []( char *name ) { return int( std::strcmp( name, "missing" ) != 0 ); };
	g_engfuncs.pfnChangeLevel = []( char *name, char * ) { changed = name; };
	g_engfuncs.pfnServerCommand = []( char *cmd ) { executed = cmd; };

	g_fGameOver = false;
	chatTime = 12.75f;
	rules.EndMultiplayerGame();
#ifdef _WIN32
	assert( gpGlobals->time + chatTime == rules.m_flIntermissionEndTime );
#else
	assert( gpGlobals->time + 12 == rules.m_flIntermissionEndTime );
#endif

	cycle = "selected";
	commands = "echo selected\n";
	rules.ChangeLevel();
	assert( "selected" == changed && commands == executed );
	executed.clear();
	CVoteManager votes;
	votes.SetVotedMap( "selected" );
	assert( votes.PerformVoteAction( VOTE_MAP ) );
	assert( "echo selected\n" == executed );
	executed.clear();
	votes.SetVotedMap( "voted" );
	assert( votes.PerformVoteAction( VOTE_MAP ) );
	assert( "voted" == changed && executed.empty() );

	cycle = "missing";
	overrideMap = "fallback";
	commands = "echo missing\n";
	rules.ChangeLevel();
	assert( "fallback" == changed && executed.empty() );
	g_fGameOver = oldGameOver;
	g_pGameRules = oldRules;
	g_engfuncs = saved;
}

static void TestCombatAndWeapons()
{
	struct Target : CBaseMonster
	{
		bool CheckAttacker( CBaseEntity * ) override { return false; }
		void Killed( entvars_t *, int ) override {}
	};

	TestEdict source, victim, item;
	GetClassPtr( (CBaseEntity *)&source.v );
	auto monster = GetClassPtr( (Target *)&victim.v );
	source.v.health = -1;
	source.v.absmin = source.v.absmax = Vector( 100, 0, 24 );
	victim.v.size = Vector( 32, 32, 72 );
	victim.v.movetype = MOVETYPE_STEP;
	victim.v.takedamage = DAMAGE_YES;
	for ( float health : { 100.0f, 1.0f } )
	{
		victim.v.health = health;
		victim.v.velocity = g_vecZero;
		monster->TakeDamage( &source.v, &source.v, 10.125f, DMG_BUCKSHOT );
#ifdef _WIN32
		assert( -40.5f == victim.v.velocity.x );
#else
		assert( -40.0f == victim.v.velocity.x );
#endif
	}

	auto weapon = GetClassPtr( (CBasePlayerWeapon *)&item.v );
	weapon->m_iPrimaryAmmoType = 1;
	weapon->m_iSecondaryAmmoType = 2;
	assert( 2 == weapon->SecondaryAmmoIndex() );
	weapon->m_iSecondaryAmmoType = -1;
	assert( -1 == weapon->SecondaryAmmoIndex() );

	auto allocString = g_engfuncs.pfnAllocString;
	g_engfuncs.pfnAllocString = []( const char *value ) { return (int) MAKE_STRING( value ); };
	auto setKey = [weapon]( const char *name, const char *value ) {
		KeyValueData key{};
		key.szKeyName = (char *) name;
		key.szValue = (char *) value;
		weapon->KeyValue( &key );
		assert( key.fHandled );
	};
	setKey( "isnotammoitem", "1" );
	setKey( "ExclusiveHold", "1" );
	setKey( "CustomSpriteDIR", "custom" );
	g_engfuncs.pfnAllocString = allocString;
	assert( weapon->m_bIsNotAmmoItem && weapon->m_bExclusiveHold );
	assert( !std::strcmp( "custom", STRING( weapon->m_iszCustomSpriteDir ) ) );

	static std::vector<int> bytes;
	bytes.clear();
	auto writeByte = g_engfuncs.pfnWriteByte;
	g_engfuncs.pfnWriteByte = []( int value ) { bytes.push_back( value ); };
	EjectBrass( g_vecZero, g_vecZero, 0, 1, 2 );
	g_engfuncs.pfnWriteByte = writeByte;
	assert( ( std::vector<int>{ TE_MODEL, 2, 50 } == bytes ) );
}

static void TestMonsterSchedules()
{
	struct Monster : CBaseMonster
	{
		bool fail = true;
		int runs = 0;
		void StartTask( Task_t * ) override
		{
			if ( fail )
				TaskFail();
		}
		void RunTask( Task_t * ) override { ++runs; }
		MONSTERSTATE GetIdealState() override { return m_IdealMonsterState; }
	};

	TestEdict actor, other, gun;
	auto monster = GetClassPtr( (Monster *)&actor.v );
	auto ally = GetClassPtr( (CBaseMonster *)&other.v );
	auto tank = GetClassPtr( (CFuncTank *)&gun.v );
	auto idle = monster->GetScheduleOfType( SCHED_IDLE_STAND );
	auto flinch = monster->GetScheduleOfType( SCHED_SMALL_FLINCH_SPECIAL );
	auto loseEnemy = monster->GetScheduleOfType( SCHED_LOSE_ENEMY );
	assert( idle && flinch && loseEnemy );
	monster->ChangeSchedule( idle );
	monster->ChangeSchedule( flinch );
	assert( idle == monster->m_pScheduleSaved );
	monster->ClearSchedule();
	assert( !monster->m_pScheduleSaved );

	tank->MonsterStartup( ally );
	monster->m_hSelectedTank = tank;
	monster->ChangeSchedule( idle );
	assert( &other == gun.v.owner );
	tank->MonsterStopControl();
	tank->MonsterStartup( monster );
	monster->m_GaitActivity = ACT_RUN;
	monster->ChangeSchedule( loseEnemy );
	assert( ACT_RESET == monster->m_GaitActivity );
	assert( !gun.v.owner && !monster->m_hSelectedTank.Get() );

	// A failed StartTask must not run in the same frame.
	monster->MaintainSchedule();
	assert( 0 == monster->runs );
	monster->fail = false;
	monster->MaintainSchedule();
	assert( 1 == monster->runs && monster->m_fIgnoreCreatureDanger );
	assert( monster->GetScheduleOfType( SCHED_FAIL ) == monster->m_pSchedule );
	monster->TaskFail();
	monster->MaintainSchedule();
	assert( !monster->m_fIgnoreCreatureDanger );
}

static void TestVehicleSeats()
{
	TestEdict vehicleEd, client, firstUser, secondUser;
	auto vehicle = GetClassPtr( (CAdvFuncVehicle *)&vehicleEd.v );
	auto player = GetClassPtr( (CBasePlayer *)&client.v );
	PlayerSlot first, second, third;
	first.m_pNext = &second;
	second.m_pNext = &third;
	first.m_pUser = &firstUser;
	second.m_pUser = &secondUser;
	vehicle->m_pPlayerSlots = &first;

	// Bound the search even if a regression keeps visiting the second slot.
	auto offset = g_engfuncs.pfnEntOffsetOfPEntity;
	static int visits;
	visits = 0;
	g_engfuncs.pfnEntOffsetOfPEntity = []( const edict_t * ) {
		++visits;
		assert( visits <= 3 );
		return 1;
	};
	assert( &third == vehicle->FindFreeSlot( player ) );
	assert( &client == third.m_pUser );
	visits = 0;
	assert( !vehicle->FindFreeSlot( player ) );
	g_engfuncs.pfnEntOffsetOfPEntity = offset;
	vehicle->m_pPlayerSlots = nullptr;
}

static void TestVehicleTank()
{
	struct Tank : CFuncTank
	{
		int shots = 0;
		void Fire( const Vector &, const Vector &, entvars_t *attacker ) override
		{
			assert( GetController() && GetController()->pev == attacker );
			++shots;
		}
		void Arm() { m_fireRate = 2; }
	};

	TestEdict vehicleEd, client, gun, other;
	auto vehicle = GetClassPtr( (CAdvFuncVehicle *)&vehicleEd.v );
	auto player = GetClassPtr( (CBasePlayer *)&client.v );
	auto tank = GetClassPtr( (Tank *)&gun.v );
	tank->Arm();
	PlayerSlot slot;
	player->m_pVehicleSlot = &slot;
	player->m_hVehicle = vehicle;
	client.v.button = IN_ATTACK;
	auto vectors = g_engfuncs.pfnAngleVectors;
	g_engfuncs.pfnAngleVectors = []( const float *, float *forward, float *right, float *up ) {
		if ( forward ) std::fill_n( forward, 3, 0.0f );
		if ( right ) std::fill_n( right, 3, 0.0f );
		if ( up ) std::fill_n( up, 3, 0.0f );
	};

	slot.m_pTank = &other;
	vehicle->PlayerUse( player, USE_ON, IN_ATTACK );
	GetClassPtr( (CBaseEntity *)&other.v );
	vehicle->PlayerUse( player, USE_ON, IN_ATTACK );
	slot.m_pTank = &gun;
	vehicle->PlayerUse( player, USE_ON, IN_ATTACK );
	assert( 1 == tank->shots && !tank->GetController() );
	// A second attack in the same frame must respect the fire interval.
	vehicle->PlayerUse( player, USE_ON, IN_ATTACK );
	assert( 1 == tank->shots && !tank->GetController() );
	g_engfuncs.pfnAngleVectors = vectors;
	player->m_pVehicleSlot = nullptr;
}

static void TestTankSpawn()
{
	auto savedEngine = g_engfuncs;
	g_engfuncs.pfnCreateNamedEntity = []( int ) -> edict_t * { return nullptr; };
	g_engfuncs.pfnAngleVectors = []( const float *, float *forward, float *right, float *up ) {
		Vector( 1, 0, 0 ).CopyToArray( forward );
		if ( right ) Vector( 0, -1, 0 ).CopyToArray( right );
		if ( up ) Vector( 0, 0, 1 ).CopyToArray( up );
	};

	for ( auto create : { func_tank, func_tankrocket } )
	{
		TestEdict gun, attacker;
		create( &gun.v );
		auto tank = static_cast<CFuncTank *>( CBaseEntity::Instance( &gun ) );
		gun.v.spawnflags = SF_TANK_ACTIVE | SF_TANK_PLAYER;
		tank->Spawn();
		assert( DAMAGE_NO == gun.v.takedamage );
		assert( 1.0f == gun.v.scale );

		auto other = GetClassPtr( (CBaseEntity *)&attacker.v );
		tank->TakeDamage( &attacker.v, &attacker.v, 1, DMG_BULLET );
		tank->Use( other, other, USE_TOGGLE, 0 );
		assert( !tank->IsActive() && !( gun.v.flags & FL_KILLME ) );
	}
	g_engfuncs = savedEngine;
}

static void TestTankLaserSelection()
{
	TestEdict tank, impostor, laser;
	func_tanklaser( &tank.v );
	GetClassPtr( (CBaseEntity *)&impostor.v );
	env_laser( &laser.v );
	tank.v.message = MAKE_STRING( "laser_target" );
	impostor.v.classname = laser.v.classname = MAKE_STRING( "env_laser" );

	// A matching classname alone does not guarantee a CLaser instance.
	static edict_t *first, *second;
	first = &impostor;
	second = &laser;
	auto find = g_engfuncs.pfnFindEntityByString;
	g_engfuncs.pfnFindEntityByString = []( edict_t *start, const char *, const char *name ) -> edict_t * {
		assert( !std::strcmp( "laser_target", name ) );
		return !start ? first : start == first ? second : nullptr;
	};
	CBaseEntity::Instance( &tank )->Activate();
	g_engfuncs.pfnFindEntityByString = find;
	assert( !( impostor.v.effects & EF_NODRAW ) );
	assert( laser.v.effects & EF_NODRAW );
	assert( !( tank.v.flags & FL_KILLME ) );
}

static void TestMapCounters()
{
	TestEdict slot, count;
	game_slot_counter( &slot.v );
	auto slots = CBaseEntity::Instance( &slot );
	slots->Spawn();
	assert( slots->m_pfnThink && gpGlobals->time == slot.v.nextthink );

	constexpr int resetOnFire = 2, fireAtOrAbove = 4;
	game_counter( &count.v );
	auto counter = CBaseEntity::Instance( &count );
	count.v.health = 3;
	count.v.frags = 1;
	count.v.spawnflags = resetOnFire;
	counter->Spawn();
	counter->Use( nullptr, nullptr, USE_SET, 4 );
	assert( 4 == count.v.frags );
	counter->Use( nullptr, nullptr, USE_SET, 3 );
	assert( 1 == count.v.frags );
	count.v.spawnflags |= fireAtOrAbove;
	counter->Use( nullptr, nullptr, USE_SET, 2 );
	assert( 2 == count.v.frags );
	counter->Use( nullptr, nullptr, USE_SET, 4 );
	assert( 1 == count.v.frags );
}

static void TestInventoryCallbacks( bool useOnly )
{
	TestEdict ed, owner;
	auto item = GetClassPtr( (CItemInventory *)&ed.v );
	ed.v.movetype = MOVETYPE_FLY;
	ed.v.spawnflags = useOnly ? SF_ITEM_USE_ONLY : 0;
	item->Spawn();
	assert( item->m_pfnUse && ( !useOnly == bool( item->m_pfnTouch ) ) );
	assert( !std::strcmp( "models/key.mdl", STRING( ed.v.model ) ) );
	item->SetUse( NULL );
	item->SetTouch( NULL );
	item->Materialize();
	assert( item->m_pfnUse && ( !useOnly == bool( item->m_pfnTouch ) ) );

	// A valid owner edict need not have private data when the item is removed.
	ed.v.owner = &owner;
	item->SetUse( NULL );
	item->SetTouch( NULL );
	item->UpdateOnRemove();
	assert( !ed.v.owner && item->m_pfnUse && item->m_pfnTouch );
}

static void TestKillVoteAfterDisconnect()
{
	g_engfuncs.pfnGetPlayerAuthId = []( edict_t * ) { return "STEAM_ID_LAN"; };
	g_engfuncs.pfnWriteString = []( const char * ) {};

	TestEdict client;
	client.v.netname = MAKE_STRING( "target" );
	CBasePlayer *player = GetClassPtr( (CBasePlayer *)&client.v );
	player->m_fConnected = true;
	CVoteManager votes;
	votes.SetVotedPlayer( player );
	alerts = messages = 0;

	client.free = true;
	assert( !votes.PerformVoteAction( VOTE_KILL ) );
	assert( !alerts && !messages );

	client.free = false;
	player->m_fConnected = false;
	assert( !votes.PerformVoteAction( VOTE_KILL ) );
	assert( !alerts && !messages );
}

static void TestSnarkThrow()
{
	struct Snark : CSqueakGrenade
	{
		void Spawn() override { spawnOrigin = pev->origin; }
		Vector spawnOrigin;
	};

	TestEdict owner, child;
	CBasePlayer *player = GetClassPtr( (CBasePlayer *)&owner.v );
	owner.v.health = 100;
	owner.v.origin = Vector( 100, 200, 300 );
	owner.v.v_angle = Vector( 0, 90, 0 );
	CSqueak weapon{};
	weapon.m_hPlayer = player;
	weapon.m_iPrimaryAmmoType = 1;
	player->m_rgAmmo[weapon.m_iPrimaryAmmoType] = 1;

	// A partial trace distinguishes the hit from the full throw distance.
	static const Vector hit( 100, 242, 300 );
	g_engfuncs.pfnTraceLine = []( const float *, const float *, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->flFraction = 0.5f;
		trace->vecEndPos = hit;
	};

	Snark *snark = GetClassPtr( (Snark *)&child.v );
	child.ExpectCreation( "monster_snark" );
	weapon.PrimaryAttack();
	assert( hit == snark->spawnOrigin );
	assert( owner.v.v_angle == child.v.angles && &owner == child.v.owner );
	assert( 0 == player->m_rgAmmo[weapon.m_iPrimaryAmmoType] );

	TestEdict missing;
	missing.free = true;
	missing.ExpectCreation( "monster_snark" );
	player->m_rgAmmo[weapon.m_iPrimaryAmmoType] = 1;
	weapon.PrimaryAttack();
	assert( !nextEntity && 1 == player->m_rgAmmo[weapon.m_iPrimaryAmmoType] );
}

static void TestSounds()
{
	auto engine = CServer_SoundEngine::GetSoundEngine();
	// A closed list reports any attempted additions without needing a game filesystem.
	engine->m_bSoundListGenerated = true;
	alerts = messages = 0;
	char empty[] = "";
	char prefix[] = "*";
	engine->PrecacheSound( empty );
	engine->PrecacheSound( prefix );
	assert( -1 == engine->LookupSoundIndex( empty ) );
	EMIT_SOUND( nullptr, CHAN_BODY, empty, 1.0f, ATTN_IDLE );
	engine->PlaySound( nullptr, CHAN_BODY, prefix, 1.0f, ATTN_IDLE, 0, PITCH_NORM, 0, false, g_vecZero, 0 );
	assert( !alerts && !messages && engine->m_Sounds.empty() );
	EMIT_SOUND( nullptr, CHAN_BODY, "test/missing.wav", 1.0f, ATTN_IDLE );
	assert( 1 == alerts && !messages );

	struct Model
	{
		studiohdr_t header;
		mstudioseqdesc_t sequence;
		mstudioevent_t events[2];
	} model{};
	model.header.id = IDSTUDIOHEADER;
	model.header.numseq = 1;
	model.header.seqindex = offsetof( Model, sequence );
	std::strcpy( model.sequence.label, "idle2" );
	model.sequence.numevents = 2;
	model.sequence.eventindex = offsetof( Model, events );
	model.events[0].event = SCRIPT_EVENT_SOUND_VOICE;
	model.events[1].event = SCRIPT_EVENT_SOUND;
	const char *sample = "test/body.wav";
	std::strcpy( model.events[1].options, sample );
	engine->m_Sounds.emplace_back( sample );
	g_StringPool.Clear();
	alerts = 0;
	SequencePrecache( &model, "idle2" );
	assert( 1 == alerts );
	assert( !std::strcmp( sample, g_StringPool.Find( sample ) ) );
	// The invalid event must have been skipped before allocating its string.
	bool inserted = false;
	g_StringPool.Allocate( "", &inserted );
	assert( inserted );
	engine->Initialize();
}

static void TestLayHeadcrab()
{
	struct BabyCrab : CBaseMonster
	{
		void Spawn() override
		{
			assert( m_fPlayerAlly && m_fOverrideClass && CLASS_HUMAN_PASSIVE == m_iClassSelection );
			++spawns;
		}
		int spawns = 0;
	};

	TestEdict parent, child;
	monster_bigmomma( &parent.v );
	CBaseMonster *mother = CBaseEntity::Instance( &parent )->MyMonsterPointer();
	mother->m_fPlayerAlly = true;
	mother->SetClassification( CLASS_HUMAN_PASSIVE );
	BabyCrab *baby = GetClassPtr( (BabyCrab *)&child.v );
	child.ExpectCreation( "monster_babycrab" );

	constexpr int BIG_AE_LAY_CRAB = 12;
	g_engfuncs.pfnTraceLine = []( const float *, const float *, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->flFraction = 1;
	};
	MonsterEvent_t event{};
	event.event = BIG_AE_LAY_CRAB;
	mother->HandleAnimEvent( &event );
	assert( 1 == baby->spawns && &parent == child.v.owner );
	assert( child.v.spawnflags & SF_MONSTER_FALL_TO_GROUND );
}

static void TestBeverage( const char *model, int health )
{
	struct Customer : CBaseEntity
	{
		BOOL IsPlayer() override { return TRUE; }
		bool TakeHealth( float amount, int, int ) override
		{
			received += amount;
			return true;
		}
		float received = 0;
	};

	models.clear();
	TestEdict machine, rejected, can;
	env_beverage( &machine.v );
	CBaseEntity *dispenser = CBaseEntity::Instance( &machine );
	machine.v.model = model ? MAKE_STRING( model ) : 0;
	machine.v.weapons = health;
	machine.v.health = 2;
	machine.v.skin = 4;
	dispenser->Spawn();
	const char *expectedModel = model ? model : "models/can.mdl";
	assert( 1 == models.size() && expectedModel == models.front() );

	item_sodacan( &rejected.v );
	rejected.v.flags |= FL_KILLME;
	rejected.ExpectCreation( "item_sodacan" );
	dispenser->Use( nullptr, nullptr, USE_TOGGLE, 0 );
	assert( rejected.free && 2 == machine.v.health && !machine.v.frags );

	item_sodacan( &can.v );
	can.ExpectCreation( "item_sodacan" );
	dispenser->Use( nullptr, nullptr, USE_TOGGLE, 0 );
	assert( !std::strcmp( expectedModel, STRING( can.v.model ) ) );
	assert( machine.v.skin == can.v.skin && &machine == can.v.owner );
	dispenser->Use( nullptr, nullptr, USE_TOGGLE, 0 );
	assert( 1 == machine.v.health && 1 == machine.v.frags );

	Customer customer{};
	CBaseEntity *soda = CBaseEntity::Instance( &can );
	soda->Think();
	soda->Touch( &customer );
	assert( ( health ? health : 1 ) == customer.received );
	assert( 0 == machine.v.frags );
}

static void TestMonsterDrop( const Vector &velocity )
{
	struct Pickup : CBasePickupObject
	{
		void WorldInit() override { FallInit(); }
		void Collect( CBaseEntity *, COLLECT_TYPE ) override {}
		using CBasePickupObject::m_dropType;
	};

	TestEdict parent, child;
	CBaseMonster *monster = GetClassPtr( (CBaseMonster *)&parent.v );
	parent.v.velocity = velocity;
	Pickup *pickup = GetClassPtr( (Pickup *)&child.v );
	child.ExpectCreation( "weapon_minigun" );

	const Vector position( 100, 200, 300 ), angles( 0, 90, 0 );
	CBaseEntity *item = monster->DropItem( "weapon_minigun", position, angles );
	assert( pickup == item && &parent == child.v.owner );
	assert( MOVETYPE_BOUNCE == child.v.movetype );
	assert( ( SF_DELAYREMOVE | SF_CREATEDWEAPON ) == child.v.spawnflags );
	static_assert( 0 == DROP_DEFAULT && 1 == DROP_PLAYER_CMD && 2 == DROP_PLAYER_DEATH && 3 == DROP_NPC_DEATH,
		"Drop types must match the original server" );
	assert( DROP_NPC_DEATH == pickup->m_dropType );
	assert( position == child.v.origin && angles == child.v.angles );
	if ( velocity == g_vecZero )
		assert( child.v.velocity.z > 0 );
	else
		assert( velocity == child.v.velocity );
}

static void TestRemovedDrop()
{
	struct RemovedItem : CBaseEntity
	{
		void Spawn() override { edict()->free = true; }
	};

	TestEdict parent, child;
	CBaseMonster *monster = GetClassPtr( (CBaseMonster *)&parent.v );
	GetClassPtr( (RemovedItem *)&child.v );
	child.ExpectCreation( "removed_item" );
	assert( !monster->DropItem( "removed_item", g_vecZero, g_vecZero ) );
}

static void TestModels( void (*create)( entvars_t * ), const char *fallback, const char *childClass = nullptr )
{
	auto engine = CServer_SoundEngine::GetSoundEngine();
	engine->m_bSoundListGenerated = true;
	const char *custom = "models/custom.mdl";
	const char *placeholder = "models/w_svencoop_pickup.mdl";
	const char *inputs[] = { nullptr, custom, placeholder };
	for ( const char *input : inputs )
	{
		models.clear();
		TestEdict ed, child;
		if ( childClass )
			child.ExpectCreation( childClass );
		create( &ed.v );
		ed.v.model = input ? MAKE_STRING( input ) : 0;
		CBaseEntity *entity = CBaseEntity::Instance( &ed );
		entity->Spawn();
		const char *expected = input == custom ? custom : fallback;
		assert( std::find( models.begin(), models.end(), expected ) != models.end() );
		if ( input == custom )
			assert( std::find( models.begin(), models.end(), fallback ) == models.end() );
		assert( !std::strcmp( expected, STRING( ed.v.model ) ) );
	}
	engine->Initialize();
}

static void TestApacheCrash()
{
	for ( int flags : { 0, FL_CLIENT, FL_MONSTER } )
	{
		TestEdict aircraft, obstacle;
		monster_apache( &aircraft.v );
		CBaseEntity *apache = CBaseEntity::Instance( &aircraft );
		CBaseEntity *other = GetClassPtr( (CBaseEntity *)&obstacle.v );
		apache->Killed( nullptr, GIB_NORMAL );
		aircraft.v.angles = Vector( 89, 45, 90 );
		apache->Touch( other );
		assert( aircraft.v.nextthink > gpGlobals->time );
		assert( Vector( 0, 45, 180 ) == aircraft.v.angles );

		obstacle.v.flags = flags;
		obstacle.v.solid = flags ? SOLID_SLIDEBOX : SOLID_BSP;
		apache->Touch( other );
		assert( gpGlobals->time == aircraft.v.nextthink );
	}
}

static void TestHVRRocket()
{
	auto engine = CServer_SoundEngine::GetSoundEngine();
	engine->m_bSoundListGenerated = true;
	TestEdict rocket;
	hvr_rocket( &rocket.v );
	CBaseEntity *entity = CBaseEntity::Instance( &rocket );
	rocket.v.origin = Vector( 8192, 0, 0 );
	entity->Spawn();
	entity->Think(); // Ignite
	entity->Think(); // Accelerate beyond the old Half-Life world boundary
	assert( !( rocket.v.flags & FL_KILLME ) );
	assert( Vector( 0, 200, 0 ) == rocket.v.velocity );
	engine->Initialize();
}

static void TestBabyGargHide()
{
	TestEdict ed;
	monster_babygarg( &ed.v );
	CBaseMonster *monster = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	constexpr int hideSchedule = 59; // Sven Co-op 5.26 schedule ID
	Schedule_t *hide = monster->GetScheduleOfType( hideSchedule );
	assert( hide && !std::strcmp( "GargHide", hide->pName ) );

	// No parent and no navigation graph. A failed cover search should still finish the task.
	g_engfuncs.pfnFindEntityByString = []( edict_t *, const char *, const char * ) -> edict_t * { return nullptr; };
	constexpr int findParent = LAST_COMMON_TASK + 3;
	Task_t task = { findParent, 0 };
	monster->TaskBegin();
	monster->StartTask( &task );
	assert( monster->TaskIsComplete() );
}

static void TestOspreyRemovedGoal()
{
	auto engine = CServer_SoundEngine::GetSoundEngine();
	engine->m_bSoundListGenerated = true;
	TestEdict ed, medic, goal;
	monster_osprey( &ed.v );
	CBaseEntity *osprey = CBaseEntity::Instance( &ed );
	medic.ExpectCreation( "monster_human_medic_ally" );
	ed.v.target = MAKE_STRING( "landing" );
	osprey->Spawn();
	osprey->Think(); // FindAllThink

	static edict_t *waypoint;
	auto find = g_engfuncs.pfnFindEntityByString;
	g_engfuncs.pfnFindEntityByString = []( edict_t *, const char *, const char *name ) -> edict_t * {
		return !std::strcmp( "landing", name ) ? waypoint : nullptr;
	};
	osprey->Think(); // No initial goal or segment duration.
	assert( g_vecZero == ed.v.origin );

	GetClassPtr( (CBaseEntity *)&goal.v );
	goal.v.origin = Vector( 100, 0, 0 );
	goal.v.speed = 100; // Two seconds to travel 100 units from rest.
	waypoint = &goal;
	osprey->Think();
	waypoint = nullptr;
	++goal.serialnumber;
	const float start = gpGlobals->time;
	gpGlobals->time = start + 1;
	osprey->Think();
	assert( 50.0f == ed.v.origin.x );
	gpGlobals->time = start + 2;
	osprey->Think();
	assert( goal.v.origin == ed.v.origin );

	gpGlobals->time = start;
	g_engfuncs.pfnFindEntityByString = find;
	engine->Initialize();
}

static void TestOspreyExplosion( void (*create)( entvars_t * ) )
{
	auto engine = CServer_SoundEngine::GetSoundEngine();
	engine->m_bSoundListGenerated = true;
	engine->m_Sounds.emplace_back( "weapons/explode3.wav" );
	static bool sentToPAS;
	sentToPAS = false;
	auto begin = g_engfuncs.pfnMessageBegin;
	g_engfuncs.pfnMessageBegin = []( int destination, int type, const float *, edict_t * ) {
		if ( type == gmsgStartSound )
			sentToPAS = destination == MSG_PAS;
	};

	TestEdict ed;
	create( &ed.v );
	CBaseEntity *osprey = CBaseEntity::Instance( &ed );
	osprey->Killed( nullptr, GIB_NORMAL );
	osprey->Think();
	assert( sentToPAS );
	g_engfuncs.pfnMessageBegin = begin;
	engine->Initialize();
}

static void TestTentacleCycle()
{
	auto engine = CServer_SoundEngine::GetSoundEngine();
	engine->m_bSoundListGenerated = true;
	TestEdict ed;
	monster_tentacle( &ed.v );
	CBaseMonster *tentacle = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	ed.v.health = 220;
	KeyValueData height{};
	height.szKeyName = (char *) "level0height";
	height.szValue = (char *) "32";
	tentacle->KeyValue( &height );
	tentacle->Spawn();
	assert( 64 == ed.v.yaw_speed );
	assert( !std::strcmp( "Tentacle", STRING( tentacle->m_FormattedName ) ) );

	tentacle->Think(); // Start
	tentacle->TakeDamage( &ed.v, &ed.v, 300, DMG_BULLET );
	assert( tentacle->HasConditions( bits_COND_LIGHT_DAMAGE ) );
	tentacle->m_fSequenceFinished = true;
	const float start = gpGlobals->time;
	gpGlobals->time = start + 0.25f;
	tentacle->Think(); // Finish the pit idle sequence
	assert( 220 == ed.v.health );
	assert( 32 + 128 == ed.v.view_ofs.z );
	assert( gpGlobals->time == tentacle->m_flLastThinkTime );
	gpGlobals->time = start;
	engine->Initialize();
}

static void TestSquadEnemySharing()
{
	TestEdict leaderEd, memberEd, firstEd, secondEd;
	auto leader = GetClassPtr( (CSquadMonster *)&leaderEd.v );
	auto member = GetClassPtr( (CSquadMonster *)&memberEd.v );
	auto first = GetClassPtr( (CBaseEntity *)&firstEd.v );
	auto second = GetClassPtr( (CBaseEntity *)&secondEd.v );
	leader->m_hSquadLeader = leader;
	leader->m_hSquadMember[0] = member;
	member->m_hSquadLeader = leader;

	leader->m_afSquadSlots = bits_SLOTS_HGRUNT_ENGAGE;
	assert( member->OccupySlot( bits_SLOTS_HGRUNT_ENGAGE ) );
	assert( bits_NO_SLOT == member->m_iMySlot );

	firstEd.v.health = 0;
	leader->SquadMakeEnemy( first );
	assert( !member->m_hEnemy );
	firstEd.v.health = 100;
	firstEd.v.absmin = Vector( 10, 20, 30 );
	firstEd.v.absmax = Vector( 30, 40, 50 );
	leader->SquadMakeEnemy( first );
	assert( !leader->m_hEnemy );
	assert( member->m_hEnemy == first );
	assert( Vector( 20, 30, 40 ) == member->m_vecEnemyLKP );
	assert( member->HasConditions( bits_COND_NEW_ENEMY ) );

	secondEd.v.health = 100;
	secondEd.v.origin = Vector( 50, 60, 70 );
	member->SetConditions( bits_COND_SEE_ENEMY );
	leader->SquadMakeEnemy( second );
	assert( !member->m_hOldEnemy[0] );
	member->ClearConditions( bits_COND_SEE_ENEMY );
	leader->SquadMakeEnemy( second );
	assert( member->m_hEnemy == first );
	assert( member->m_hOldEnemy[0] == second );
	assert( secondEd.v.origin == member->m_vecOldEnemy[0] );
}

static void TestSquadTalkSave( bool legacy )
{
	TestEdict sourceEd, targetEd;
	auto source = GetClassPtr( (CSquadTalkMonster *)&sourceEd.v );
	auto target = GetClassPtr( (CSquadTalkMonster *)&targetEd.v );
	source->m_iHealTime = 42;
	source->m_nSpeak = 7;

	char buffer[16384] = {};
	char *tokens[512] = {};
	ENTITYTABLE entry = {};
	SAVERESTOREDATA data = {};
	data.pCurrentData = data.pBaseData = buffer;
	data.bufferSize = sizeof( buffer );
	data.pTokens = tokens;
	data.tokenCount = ARRAYSIZE( tokens );
	data.pTable = &entry;
	data.tableCount = 1;
	CSave save( &data );
	if ( legacy )
	{
		// Earlier SDK builds saved squad fields between the base monster and talk blocks.
		TYPEDESCRIPTION fields[] = { DEFINE_FIELD( CSquadTalkMonster, m_nSpeak, FIELD_INTEGER ) };
		assert( source->CSquadMonster::Save( save ) );
		assert( save.WriteFields( "CSquadTalkMonster", source, fields, ARRAYSIZE( fields ) ) );
	}
	else
	{
		assert( source->Save( save ) );
	}

	entry.size = data.size;
	data.size = 0;
	data.pCurrentData = buffer;
	CRestore restore( &data );
	assert( target->Restore( restore ) );
	assert( entry.size == data.size );
	assert( 7 == target->m_nSpeak );
	assert( ( legacy ? 42 : 0 ) == target->m_iHealTime );
}

static void TestHeavyGruntTargets()
{
	struct Gunner : CHWGrunt
	{
		int IRelationship( CBaseEntity *, bool ) override { return R_HT; }
	};

	TestEdict shooter, target;
	Gunner *gunner = GetClassPtr( (Gunner *)&shooter.v );
	CBaseEntity *enemy = GetClassPtr( (CBaseEntity *)&target.v );
	gunner->m_pLink = enemy;
	auto traceLine = g_engfuncs.pfnTraceLine;
	g_engfuncs.pfnTraceLine = []( const float *, const float *, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->flFraction = 1;
	};

	target.v.waterlevel = 3;
	assert( enemy == gunner->BestVisibleEnemySpecial() );
	target.v.waterlevel = 0;
	target.v.deadflag = DEAD_DEAD;
	assert( !gunner->BestVisibleEnemySpecial() );
	g_engfuncs.pfnTraceLine = traceLine;
}

static void TestMinigunDamage()
{
	struct Target : CBaseEntity
	{
		int Classify() override { return CLASS_PLAYER; }
		void TraceAttack( entvars_t *, float damage, Vector, TraceResult *, int ) override { received += damage; }
		float received = 0;
	};

	TestEdict shooter, target;
	CHWGrunt *gunner = GetClassPtr( (CHWGrunt *)&shooter.v );
	Target *enemy = GetClassPtr( (Target *)&target.v );
	gunner->m_hEnemy = enemy;
	auto savedEngine = g_engfuncs;
	g_engfuncs.pfnRandomFloat = []( float low, float high ) { return ( low + high ) * 0.5f; };
	g_engfuncs.pfnTraceLine = []( const float *, const float *, int, edict_t *ignore, TraceResult *trace ) {
		*trace = {};
		trace->flFraction = 0.5f;
		trace->vecEndPos = Vector( 2048, 0, 0 );
		trace->pHit = CBaseEntity::Instance( ignore )->MyMonsterPointer()->m_hEnemy->edict();
	};

	extern cvar_t sk_hwgrunt_minipellets, sk_556_bullet;
	const float pellets = sk_hwgrunt_minipellets.value;
	const float damage = sk_556_bullet.value;
	sk_hwgrunt_minipellets.value = 1;
	sk_556_bullet.value = 17;
	gunner->Shoot( Vector( 2048, 0, 0 ) );
	assert( sk_556_bullet.value == enemy->received );
	sk_hwgrunt_minipellets.value = pellets;
	sk_556_bullet.value = damage;
	g_engfuncs = savedEngine;
}

static void TestMinigunDrop()
{
	struct Minigun : CBasePlayerItem
	{
		void Spawn() override {}
	};

	TestEdict shooter, weapon;
	monster_hwgrunt( &shooter.v );
	GetClassPtr( (Minigun *)&weapon.v );
	weapon.ExpectCreation( "weapon_minigun" );
	auto savedEngine = g_engfuncs;
	static const Vector hit( 12, 0, 24 );
	g_engfuncs.pfnGetAttachment = []( const edict_t *, int, float *origin, float * ) {
		( hit * 2 ).CopyToArray( origin );
	};
	g_engfuncs.pfnTraceLine = []( const float *, const float *, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->flFraction = 0.5f;
		trace->vecEndPos = hit;
	};
	constexpr int HWGRUNT_AE_DROP_MINIGUN = 11;
	MonsterEvent_t event{};
	event.event = HWGRUNT_AE_DROP_MINIGUN;
	CBaseEntity::Instance( &shooter )->MyMonsterPointer()->HandleAnimEvent( &event );
	assert( hit == weapon.v.origin );
	g_engfuncs = savedEngine;
}

static void TestAssassinJump()
{
	TestEdict ed, target;
	monster_human_assassin( &ed.v );
	CBaseMonster *assassin = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	assassin->m_hEnemy = GetClassPtr( (CBaseEntity *)&target.v );
	ed.v.flags = FL_ONGROUND;
	assassin->SetConditions( bits_COND_CAN_MELEE_ATTACK1 );
	Schedule_t *jump = assassin->GetScheduleOfType( SCHED_MELEE_ATTACK1 );
	assert( jump == assassin->GetScheduleOfType( SCHED_LOSE_ENEMY ) );
	assassin->ClearConditions( bits_COND_CAN_MELEE_ATTACK1 );
	assert( jump != assassin->GetScheduleOfType( SCHED_LOSE_ENEMY ) );

	auto savedEngine = g_engfuncs;
	g_engfuncs.pfnCVarGetFloat = []( const char *name ) {
		assert( !std::strcmp( "sv_gravity", name ) );
		return 800.0f;
	};
	g_engfuncs.pfnTraceHull = []( const float *, const float *, int, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->flFraction = 1;
	};
	const float start = gpGlobals->time;
	gpGlobals->time = start + 1;
	assassin->m_fCheckCreatureDanger = true;
	assert( assassin->CheckMeleeAttack1( 1, 128 ) );
	assert( !assassin->m_fCheckCreatureDanger );
	ed.v.flags &= ~FL_ONGROUND;
	assert( !assassin->CheckMeleeAttack1( 1, 256 ) );
	assert( !assassin->m_fCheckCreatureDanger );
	ed.v.flags |= FL_ONGROUND;
	assert( !assassin->CheckMeleeAttack1( 1, 256 ) );
	assert( assassin->m_fCheckCreatureDanger );
	gpGlobals->time = start;
	g_engfuncs = savedEngine;
}

static void TestGruntMovementTask()
{
	TestEdict ed;
	monster_human_grunt( &ed.v );
	CBaseMonster *grunt = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	grunt->m_movementGoal = MOVEGOAL_NONE;
	grunt->m_iRouteIndex = 3;
	grunt->m_moveradius = 64;
	grunt->Remember( bits_MEMORY_MOVE_FAILED );
	Task_t task = { TASK_WAIT_FOR_MOVEMENT_AP, 0 };
	grunt->RunTask( &task );
	assert( grunt->TaskIsComplete() );
	assert( 0 == grunt->m_iRouteIndex && 0 == grunt->m_moveradius );
	assert( !grunt->HasMemory( bits_MEMORY_MOVE_FAILED ) );
}

static void TestTorchBeamAndDisarm()
{
	TestEdict soldier, beam;
	monster_human_torch_ally( &soldier.v );
	CBaseMonster *torch = CBaseEntity::Instance( &soldier )->MyMonsterPointer();
	auto savedEngine = g_engfuncs;
	static edict_t *owner, *created;
	owner = &soldier;
	created = &beam;
	g_engfuncs.pfnCreateEntity = []() { return created; };
	g_engfuncs.pfnPEntityOfEntIndex = []( int ) { return owner; };
	constexpr int TORCH_AE_ACTIVATE_TORCH = 20;
	MonsterEvent_t event{};
	event.event = TORCH_AE_ACTIVATE_TORCH;
	torch->HandleAnimEvent( &event );
	assert( 5 == beam.v.body && 8 == beam.v.scale );
	assert( 0 == beam.v.animtime );
	g_engfuncs = savedEngine;
	owner = created = nullptr;

	constexpr int TASK_TORCH_DISARM = 135; // Sven Co-op 5.26 task ID
	Task_t task = { TASK_TORCH_DISARM, 0 };
	torch->TaskBegin();
	torch->TaskFail();
	torch->m_fSequenceFinished = true;
	torch->RunTask( &task );
	assert( torch->TaskIsComplete() && torch->HasConditions( bits_COND_TASK_FAILED ) );
}

static void TestBodyGuardShell()
{
	extern Vector BodyGuardShellVelocity();
	const Vector forward = gpGlobals->v_forward;
	const Vector right = gpGlobals->v_right;
	const Vector up = gpGlobals->v_up;
	gpGlobals->v_forward = Vector( 1, 0, 0 );
	gpGlobals->v_right = Vector( 0, 1, 0 );
	gpGlobals->v_up = Vector( 0, 0, 1 );
	// The engine stub returns the lower bound for each component.
	assert( Vector( -40, 40, 75 ) == BodyGuardShellVelocity() );
	gpGlobals->v_forward = forward;
	gpGlobals->v_right = right;
	gpGlobals->v_up = up;
}

static void TestTurretLifecycle()
{
	auto savedEngine = g_engfuncs;
	const globalvars_t savedGlobals = *gpGlobals;
	gpGlobals->time = 1;
	gpGlobals->v_up = Vector( 0, 0, 1 );
	g_engfuncs.pfnPEntityOfEntIndex = []( int ) -> edict_t * { return nullptr; };

	TestEdict mini, sentry;
	monster_miniturret( &mini.v );
	mini.v.classname = MAKE_STRING( "monster_miniturret" );
	mini.v.health = 10;
	CBaseMonster *turret = CBaseEntity::Instance( &mini )->MyMonsterPointer();
	turret->Spawn();
	assert( Vector( 0, 0, -0.1f ) == mini.v.origin );
	turret->Think();
	assert( fabs( mini.v.nextthink - 1.1f ) < 0.0001f );

	monster_sentry( &sentry.v );
	sentry.v.classname = MAKE_STRING( "monster_sentry" );
	sentry.v.health = 100;
	CBaseEntity *guard = CBaseEntity::Instance( &sentry );
	guard->Spawn();
	assert( g_vecZero == sentry.v.origin );
	guard->Use( guard, guard, USE_ON, 1 );
	guard->Think();
	assert( MOVETYPE_STEP == sentry.v.movetype );

	turret->TakeDamage( &sentry.v, &sentry.v, 200, DMG_BLAST );
	assert( !mini.v.health && !( mini.v.flags & FL_MONSTER ) );
	turret->Think();
	turret->m_fSequenceFinished = true;
	turret->m_flShockGlowTime = 10;
	gpGlobals->time = mini.v.dmgtime + 5;
	turret->Think();
	assert( DEAD_DEAD == mini.v.deadflag && !turret->m_pfnThink );
	assert( !turret->m_flShockGlowTime && !mini.v.framerate );

	*gpGlobals = savedGlobals;
	g_engfuncs = savedEngine;
}

static void TestGargantuaSlash()
{
	auto savedEngine = g_engfuncs;
	const globalvars_t savedGlobals = *gpGlobals;
	gpGlobals->time = 1;
	gpGlobals->v_right = Vector( 1, 0, 0 );
	gpGlobals->v_up = Vector( 0, 0, 1 );
	TestEdict ed, target;
	monster_gargantua( &ed.v );
	CBaseMonster *garg = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	ed.v.scale = 2;
	garg->SetObjectCollisionBox();
	assert( Vector( 160, 160, 428 ) == ed.v.absmax );
	assert( Vector( -160, -160, 0 ) == ed.v.absmin );

	CBaseMonster *enemy = GetClassPtr( (CBaseMonster *)&target.v );
	target.v.classname = MAKE_STRING( "monster_shocktrooper" );
	target.v.health = 100;
	target.v.flags = FL_MONSTER | FL_ONGROUND;
	assert( R_HT == garg->IRelationship( enemy ) );
	garg->m_hEnemy = enemy;
	assert( R_NM == garg->IRelationship( enemy ) );
	garg->m_hEnemy = nullptr;

	static edict_t *hit;
	hit = &target;
	g_engfuncs.pfnTraceHull = []( const float *start, const float *end, int, int, edict_t *, TraceResult *trace ) {
		assert( 288 == ( Vector( end ) - Vector( start ) ).Length() );
		*trace = {};
		trace->pHit = hit;
	};
	constexpr int GARG_AE_SLASH_LEFT = 1;
	MonsterEvent_t event{};
	event.event = GARG_AE_SLASH_LEFT;
	target.v.movetype = MOVETYPE_FLY;
	garg->HandleAnimEvent( &event );
	assert( g_vecZero == target.v.velocity );
	target.v.movetype = MOVETYPE_STEP;
	garg->HandleAnimEvent( &event );
	assert( Vector( -600, 0, 600 ) == target.v.velocity );
	assert( !( target.v.flags & FL_ONGROUND ) );

	hit = nullptr;
	garg->ClearSchedule();
	garg->HandleAnimEvent( &event );
	assert( !garg->TaskIsComplete() );
	Task_t melee = { TASK_MELEE_ATTACK1, 0 };
	Schedule_t schedule{};
	schedule.pTasklist = &melee;
	schedule.cTasks = 1;
	garg->m_pSchedule = &schedule;
	garg->TaskBegin();
	garg->HandleAnimEvent( &event );
	assert( garg->TaskIsComplete() );
	*gpGlobals = savedGlobals;
	g_engfuncs = savedEngine;
}

static void TestBigMommaAttacks()
{
	extern Vector VecCheckSplatToss( entvars_t *, const Vector &, Vector, float );
	auto savedEngine = g_engfuncs;
	const float start = gpGlobals->time;
	gpGlobals->time = 1;
	g_engfuncs.pfnPEntityOfEntIndex = []( int ) -> edict_t * { return nullptr; };
	TestEdict ed;
	monster_bigmomma( &ed.v );
	CBaseMonster *mother = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	assert( mother->CheckMeleeAttack2( 1, 0 ) );
	constexpr int SF_BIGMOMMA_NOBABIES = 0x0400;
	ed.v.spawnflags |= SF_BIGMOMMA_NOBABIES;
	assert( !mother->CheckMeleeAttack2( 1, 0 ) );

	g_engfuncs.pfnTraceLine = []( const float *, const float *end, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->vecEndPos = Vector( end );
		trace->flFraction = 1;
	};
	static float gravity;
	g_engfuncs.pfnCVarGetFloat = []( const char *name ) {
		assert( !std::strcmp( "sv_gravity", name ) );
		return gravity;
	};
	const Vector target( 100, 0, 0 );
	gravity = 800;
	assert( Vector( 100, 0, 400 ) == VecCheckSplatToss( &ed.v, g_vecZero, target, 115 ) );
	assert( Vector( 500, 0, 0 ) == VecCheckSplatToss( &ed.v, g_vecZero, target, 10 ) );
	gravity = 0;
	Vector velocity = VecCheckSplatToss( &ed.v, g_vecZero, target, 100 );
	assert( velocity.x > 1 && velocity.x < 2 && velocity.z > 4 && velocity.z < 5 );
	gpGlobals->time = start;
	g_engfuncs = savedEngine;
}

static void TestNihilanthProjectiles()
{
	auto savedEngine = g_engfuncs;
	TestEdict ed, enemy, trigger;
	monster_nihilanth( &ed.v );
	CBaseMonster *boss = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	boss->m_hEnemy = GetClassPtr( (CBaseMonster *)&enemy.v );
	enemy.v.health = 100;
	enemy.v.origin.x = 1000;
	GetClassPtr( (CBaseEntity *)&trigger.v );
	static edict_t *destination;
	destination = &trigger;
	g_engfuncs.pfnFindEntityByString = []( edict_t *, const char *, const char * ) { return destination; };

	constexpr int teleport = 3, zap = 6;
	for ( int attack : { teleport, zap } )
	{
		TestEdict ball;
		nihilanth_energy_ball( &ball.v );
		ball.ExpectCreation( "nihilanth_energy_ball" );
		MonsterEvent_t event{};
		event.event = attack;
		boss->HandleAnimEvent( &event );
		assert( !nextEntity );
		CBaseEntity *projectile = CBaseEntity::Instance( &ball );
		messages = 0;
		ball.v.origin = Vector( 5000, -65536, 65536 );
		projectile->Think();
		assert( !( ball.v.flags & FL_KILLME ) && 1 == ball.v.frame );
		assert( ( attack == zap ? 1 : 0 ) == messages );
		ball.v.origin.y = -65537;
		projectile->Think();
		assert( ball.v.flags & FL_KILLME );
	}
	destination = nullptr;
	g_engfuncs = savedEngine;
}

static void TestScriptExit()
{
	struct Owner : CBaseEntity
	{
		void DeathNotice( entvars_t * ) override { ++notices; }
		int notices = 0;
	};

	TestEdict script, actor, owner;
	auto parent = GetClassPtr( (Owner *)&owner.v );
	auto monster = GetClassPtr( (CBaseMonster *)&actor.v );
	actor.v.owner = &owner;
	actor.v.health = 10;
	scripted_sequence( &script.v );
	auto cine = static_cast<CCineMonster *>( CBaseEntity::Instance( &script ) );
	script.v.classname = MAKE_STRING( "scripted_sequence" );
	script.v.targetname = MAKE_STRING( "group" );
	script.v.spawnflags = SF_SCRIPT_NOINTERRUPT;
	cine->Spawn();
	assert( script.v.flags & FL_NOTARGET );
	cine->m_hTargetEnt = monster;
	cine->PossessEntity();
	assert( monster->m_fInAIScript );

	auto find = g_engfuncs.pfnFindEntityByString;
	static edict_t *group;
	group = &script;
	g_engfuncs.pfnFindEntityByString = []( edict_t *prev, const char *, const char * ) {
		return prev ? nullptr : group;
	};
	cine->DelayStart( 1 );
	cine->DelayStart( 1 );
	assert( 1 == cine->m_iDelay );
	cine->DelayStart( 0 );
	assert( !cine->m_iDelay && fabs( cine->m_startTime - gpGlobals->time - 0.05 ) < 0.0001 );

	monster->m_MonsterState = MONSTERSTATE_SCRIPT;
	actor.v.deadflag = DEAD_DYING;
	assert( !monster->ExitScriptedSequence() );
	assert( DEAD_DEAD == actor.v.deadflag && MONSTERSTATE_DEAD == monster->m_IdealMonsterState );
	assert( !monster->m_pCine && !monster->m_fInAIScript && !cine->m_hTargetEnt );
	assert( 1 == parent->notices );
	g_engfuncs.pfnFindEntityByString = find;
	group = nullptr;
}

static void TestScriptEntities()
{
	TestEdict ed, actor, furniture;
	aiscripted_sequence( &ed.v );
	auto cine = static_cast<CCineMonster *>( CBaseEntity::Instance( &ed ) );
	auto monster = GetClassPtr( (CBaseMonster *)&actor.v );
	actor.v.health = 100;
	cine->Spawn();
	cine->m_hTargetEnt = monster;
	cine->PossessEntity();
	assert( monster->m_pCine == cine );
	assert( !cine->StartSequence( monster, 0, TRUE ) );
	assert( !monster->m_pCine && !monster->m_fInAIScript );

	monster_furniture( &furniture.v );
	furniture.v.model = MAKE_STRING( "models/furniture.mdl" );
	CBaseEntity *prop = CBaseEntity::Instance( &furniture );
	prop->Spawn();
	assert( static_cast<float>( INT_MAX ) == furniture.v.health );
	assert( DONT_BLEED == prop->BloodColor() );
}

static void TestWorldModels()
{
	CWorld world{};
	entvars_t vars{};
	world.pev = &vars;
	CMap *map = CMap::CreateInstance();
	KeyValueData key{};
	key.szKeyName = (char *) "forcepmodels";
	key.szValue = (char *) "barney;gina";
	world.KeyValue( &key );
	assert( key.fHandled );
	map->Initialize();
	assert( 2 == map->m_uiForcedPlayerModels );
	assert( !std::strcmp( "barney", map->GetForcedPlayerModel( 0 ) ) );
	assert( !std::strcmp( "gina", map->GetForcedPlayerModel( 1 ) ) );
	CMap::DestroyInstance();

	StandardWeaponModels &weapon = g_pStandardWeaponModels[1];
	const auto original = weapon;
	weapon = StandardWeaponModels{ "models/v_test.mdl", "models/w_test.mdl", "models/p_test.mdl" };
	models.clear();
	world.PrecacheStandardWeaponModels();
	const auto view = std::find( models.begin(), models.end(), weapon.view );
	const auto player = std::find( models.begin(), models.end(), weapon.player );
	const auto dropped = std::find( models.begin(), models.end(), weapon.world );
	assert( view < player && player < dropped && dropped != models.end() );
	weapon = original;
}

static void TestTriggeredDecal()
{
	auto savedEngine = g_engfuncs;
	TestEdict ed, surface;
	infodecal( &ed.v );
	auto decal = CBaseEntity::Instance( &ed );
	ed.v.targetname = MAKE_STRING( "decal" );
	ed.v.skin = 3;
	decal->Spawn();
	surface.v.modelindex = 48000;
	static edict_t *hit;
	hit = &surface;
	g_engfuncs.pfnTraceLine = []( const float *, const float *, int, edict_t *, TraceResult *tr ) {
		*tr = {};
		tr->pHit = hit;
	};
	g_engfuncs.pfnIndexOfEdict = []( const edict_t * ) { return 40000; };
	static std::vector<int> fields;
	fields.clear();
	g_engfuncs.pfnWriteShort = []( int value ) { fields.push_back( value ); };
	decal->Use( nullptr, nullptr, USE_ON, 0 );
	assert( ( std::vector<int>{ 3, SHRT_MAX, SHRT_MAX } == fields ) );
	hit = nullptr;
	g_engfuncs = savedEngine;
}

static void TestVariantSave( void (*create)( entvars_t * ), int weapons, int clip )
{
	TestEdict sourceEd, targetEd;
	create( &sourceEd.v );
	create( &targetEd.v );
	auto source = CBaseEntity::Instance( &sourceEd )->MyMonsterPointer();
	auto target = CBaseEntity::Instance( &targetEd )->MyMonsterPointer();
	sourceEd.v.weapons = weapons;
	sourceEd.v.health = 100;
	source->Spawn();
	assert( clip == source->m_cAmmoLoaded );
	source->m_cAmmoLoaded = 1;
	// The test engine has no exported callback name table.
	source->m_pfnThink = nullptr;
	source->m_pfnUse = nullptr;
	source->m_pfnTouch = nullptr;

	char buffer[16384]{};
	char *tokens[512]{};
	ENTITYTABLE entry{};
	SAVERESTOREDATA data{};
	data.pCurrentData = data.pBaseData = buffer;
	data.bufferSize = sizeof( buffer );
	data.pTokens = tokens;
	data.tokenCount = ARRAYSIZE( tokens );
	data.pTable = &entry;
	data.tableCount = 1;
	CSave save( &data );
	assert( source->Save( save ) );
	entry.size = data.size;
	data.size = 0;
	data.pCurrentData = buffer;
	CRestore restore( &data );
	assert( target->Restore( restore ) );
	assert( entry.size == data.size );
	assert( 1 == target->m_cAmmoLoaded );

	// Reload uses the variant's saved clip size, independent of the base ammo field.
	constexpr int HGRUNT_AE_RELOAD = 2;
	MonsterEvent_t event{};
	event.event = HGRUNT_AE_RELOAD;
	target->HandleAnimEvent( &event );
	assert( clip == target->m_cAmmoLoaded );
}

static void TestGruntVariants()
{
	auto savedEngine = g_engfuncs;
	const float start = gpGlobals->time;
	gpGlobals->time = 10;
	g_engfuncs.pfnPEntityOfEntIndex = []( int ) -> edict_t * { return nullptr; };
	g_engfuncs.pfnTraceLine = []( const float *, const float *end, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->flFraction = 1;
		trace->vecEndPos = Vector( end );
	};
	TestEdict ed, enemy, medicEd;
	monster_human_grunt_ally( &ed.v );
	auto grunt = static_cast<CSquadTalkMonster *>( CBaseEntity::Instance( &ed ) );
	ed.v.health = 100;
	constexpr int rifle = 1, shotgun = 8;
	ed.v.weapons = rifle | shotgun;
	KeyValueData head{};
	head.szKeyName = (char *) "head";
	head.szValue = (char *) "2";
	grunt->KeyValue( &head );
	grunt->Spawn();
	assert( 30 == grunt->m_cAmmoLoaded );
	assert( 87 == grunt->GetVoicePitch() );
	grunt->m_hEnemy = GetClassPtr( (CBaseEntity *)&enemy.v );
	enemy.v.origin.x = 500;
	grunt->SetGaitActivity( ACT_RUN );
	assert( grunt->CheckRangeAttack1( 1, 500 ) );
	assert( 73 == ed.v.view_ofs.z && 60 == grunt->GetGunPosition().z );

	ed.v.weapons = shotgun;
	ed.v.movetype = MOVETYPE_STEP;
	g_engfuncs.pfnRandomFloat = []( float low, float high ) { return ( low + high ) * 0.5f; };
	constexpr int HGRUNT_AE_BURST1 = 4;
	MonsterEvent_t event{};
	event.event = HGRUNT_AE_BURST1;
	grunt->HandleAnimEvent( &event );
	assert( 29 == grunt->m_cAmmoLoaded );
	assert( 10.25f == grunt->m_flAutomaticAttackTime );

	monster_human_medic_ally( &medicEd.v );
	auto medic = static_cast<CSquadTalkMonster *>( CBaseEntity::Instance( &medicEd ) );
	medicEd.v.health = 100;
	medic->Spawn();
	assert( gpGlobals->time == medic->m_flHealGiveUpTime );
	assert( 17 == medic->m_cAmmoLoaded );

	TestEdict assassinEd, weapon;
	monster_male_assassin( &assassinEd.v );
	auto assassin = CBaseEntity::Instance( &assassinEd )->MyMonsterPointer();
	constexpr int sniper = 8, HGRUNT_AE_DROP_GUN = 11;
	assassinEd.v.weapons = sniper;
	assassinEd.v.health = 100;
	assassin->Spawn();
	assert( !assassin->CheckRangeAttack1( 1, 500 ) );
	// The throw depends on attachment motion since death, independent of map coordinates.
	static float gunX;
	gunX = 1000;
	g_engfuncs.pfnGetAttachment = []( const edict_t *, int, float *origin, float *angles ) {
		std::fill_n( angles, 3, 0.0f );
		Vector( gunX, 0, 55 ).CopyToArray( origin );
	};
	assassin->SetActivity( ACT_DIESIMPLE );
	gunX += 10;
	struct Pickup : CBasePlayerAmmo { void Spawn() override {} };
	GetClassPtr( (Pickup *)&weapon.v );
	weapon.ExpectCreation( "weapon_sniperrifle" );
	event.event = HGRUNT_AE_DROP_GUN;
	assassin->HandleAnimEvent( &event );
	assert( Vector( 100, 0, 0 ) == weapon.v.velocity );

	gpGlobals->time = start;
	g_engfuncs = savedEngine;
}

static void TestGruntRepel()
{
	struct Child : CBaseMonster
	{
		int head = -1;
		void Spawn() override {}
		void SetActivity( Activity ) override {}
		void KeyValue( KeyValueData *key ) override
		{
			if ( !std::strcmp( key->szKeyName, "head" ) )
				head = std::atoi( key->szValue );
		}
	};

	auto savedEngine = g_engfuncs;
	static edict_t *spawned, *rope;
	g_engfuncs.pfnCreateNamedEntity = []( int ) { return spawned; };
	g_engfuncs.pfnPEntityOfEntIndex = []( int ) { return spawned; };
	g_engfuncs.pfnCreateEntity = []() { return rope; };
	g_engfuncs.pfnTraceLine = []( const float *, const float *end, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->flFraction = 1;
		trace->vecEndPos = Vector( end );
	};

	for ( auto create : { monster_grunt_ally_repel, monster_medic_ally_repel, monster_torch_ally_repel,
	                      monster_hwgrunt_repel, monster_robogrunt_repel } )
	{
		TestEdict ed, child, beam;
		create( &ed.v );
		auto owner = CBaseEntity::Instance( &ed )->MyMonsterPointer();
		ed.v.targetname = MAKE_STRING( "drop" );
		ed.v.model = MAKE_STRING( "models/custom.mdl" );
		ed.v.health = 123;
		owner->m_fOverrideClass = true;
		owner->m_iClassSelection = CLASS_HUMAN_MILITARY;
		if ( create == monster_grunt_ally_repel || create == monster_medic_ally_repel )
		{
			KeyValueData head{};
			head.szKeyName = (char *) "head";
			head.szValue = (char *) "2";
			owner->KeyValue( &head );
			assert( head.fHandled );
		}
		spawned = nullptr;
		owner->Spawn();
		spawned = &child;
		rope = &beam;
		auto monster = GetClassPtr( (Child *)&child.v );
		owner->Use( owner, owner, USE_ON, 0 );
		assert( ed.v.flags & FL_KILLME );
		assert( beam.pvPrivateData && MOVETYPE_FLY == child.v.movetype );
		const bool robot = create == monster_robogrunt_repel;
		const bool copyClass = !robot && create != monster_hwgrunt_repel;
		assert( ( robot ? 0 : ed.v.model ) == child.v.model );
		assert( ( robot ? 0 : 123 ) == child.v.health );
		assert( ( copyClass ? CLASS_HUMAN_MILITARY : 0 ) == monster->m_iClassSelection );
		assert( copyClass == monster->m_fOverrideClass );
		assert( ( create == monster_medic_ally_repel ? 2 : -1 ) == monster->head );
		assert( ( create == monster_torch_ally_repel ? 1 : 0 ) == child.v.weapons );
	}

	for ( bool rejectSpawn : { false, true } )
	{
		TestEdict ed, child, beam;
		monster_grunt_ally_repel( &ed.v );
		ed.v.targetname = MAKE_STRING( "drop" );
		auto owner = CBaseEntity::Instance( &ed );
		spawned = nullptr;
		owner->Spawn();
		rope = &beam;
		if ( rejectSpawn )
		{
			spawned = &child;
			GetClassPtr( (Child *)&child.v );
			child.v.flags |= FL_KILLME;
		}
		owner->Use( owner, owner, USE_ON, 0 );
		assert( ed.v.flags & FL_KILLME );
		assert( !beam.pvPrivateData );
		assert( !rejectSpawn || child.free );
	}
	spawned = rope = nullptr;
	g_engfuncs = savedEngine;
}

static void TestRobotGrunt()
{
	TestEdict ed;
	monster_robogrunt( &ed.v );
	auto robot = static_cast<CRobotGrunt *>( CBaseEntity::Instance( &ed ) );
	auto allocString = g_engfuncs.pfnAllocString;
	g_engfuncs.pfnAllocString = []( const char *value ) { return (int) MAKE_STRING( value ); };
	KeyValueData key{};
	key.szKeyName = (char *) "m_iszTargetOnDeath";
	key.szValue = (char *) "death";
	robot->KeyValue( &key );
	assert( key.fHandled );
	key.szKeyName = (char *) "TriggerTarget";
	key.szValue = (char *) "trigger";
	key.fHandled = FALSE;
	robot->KeyValue( &key );
	assert( key.fHandled );
	g_engfuncs.pfnAllocString = allocString;
	ed.v.health = 100;
	robot->Spawn();
	assert( !std::strcmp( STRING( robot->m_iszTargetOnDeath ), "death" ) );
	assert( !std::strcmp( STRING( robot->m_iszTriggerTarget ), "trigger" ) );

	constexpr int TASK_RGRUNT_FACE_ROCKET = LAST_COMMON_TASK + 4;
	Task_t task = { TASK_RGRUNT_FACE_ROCKET, 0 };
	robot->StartTask( &task );
	assert( ACT_CROUCH == robot->m_IdealActivity );
}

static void TestShockTrooper()
{
	auto savedEngine = g_engfuncs;
	g_engfuncs.pfnCreateNamedEntity = []( int ) -> edict_t * { return nullptr; };

	TestEdict ed, enemy;
	monster_shocktrooper( &ed.v );
	auto trooper = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	auto target = GetClassPtr( (CBaseEntity *)&enemy.v );
	static edict_t *hit;
	hit = &enemy;
	g_engfuncs.pfnTraceHull = []( const float *, const float *, int, int, edict_t *, TraceResult *trace ) {
		*trace = {};
		trace->pHit = hit;
	};
	const Vector up = gpGlobals->v_up, right = gpGlobals->v_right;
	gpGlobals->v_up = Vector( 0, 0, 1 );
	gpGlobals->v_right = Vector( 1, 0, 0 );
	auto kick = [&]( int flags, int movement, float punch, const Vector &velocity ) {
		enemy.v.flags = flags;
		enemy.v.movetype = movement;
		enemy.v.velocity = enemy.v.punchangle = g_vecZero;
		constexpr int HGRUNT_AE_KICK = 3;
		MonsterEvent_t event{};
		event.event = HGRUNT_AE_KICK;
		trooper->HandleAnimEvent( &event );
		assert( punch == enemy.v.punchangle.x );
		assert( velocity == enemy.v.velocity );
	};

	enemy.v.classname = MAKE_STRING( "monster_alien_grunt" );
	assert( R_NM == trooper->IRelationship( target ) );
	kick( FL_MONSTER, MOVETYPE_STEP, 15, Vector( 0, 100, 50 ) );
	kick( FL_MONSTER, MOVETYPE_FLY, 0, g_vecZero );
	enemy.v.classname = MAKE_STRING( "player" );
	kick( FL_CLIENT, MOVETYPE_WALK, 15, g_vecZero );
	for ( const char *name : { "monster_gargantua", "monster_bigmomma", "monster_alien_voltigore" } )
	{
		enemy.v.classname = MAKE_STRING( name );
		kick( FL_MONSTER, MOVETYPE_STEP, 0, g_vecZero );
	}
	hit = nullptr;
	gpGlobals->v_up = up;
	gpGlobals->v_right = right;
	TestModels( monster_shocktrooper, "models/strooper.mdl" );
	g_engfuncs = savedEngine;
}

void EntvarsKeyvalue( entvars_t *pev, KeyValueData *pkvd );

static void TestSharedRandomAndMessages()
{
	const float low = 0.02f, high = 0.05f;
	const float first = UTIL_SharedRandomFloat( 0, low, high );
	assert( low < first && first < high );
	assert( first != UTIL_SharedRandomFloat( 1, low, high ) );
	assert( first == UTIL_SharedRandomFloat( 0, low, high ) );
	assert( low == UTIL_SharedRandomFloat( 1, low, low ) );

	TestEdict ed;
	KeyValueData key{};
	key.szKeyName = (char *) "origin";
	key.szValue = (char *) "1 2";
	EntvarsKeyvalue( &ed.v, &key );
	assert( !key.fHandled && Vector( 1, 2, 0 ) == ed.v.origin );
	key.szValue = (char *) "1 2 3";
	EntvarsKeyvalue( &ed.v, &key );
	assert( key.fHandled && Vector( 1, 2, 3 ) == ed.v.origin );

	auto savedEngine = g_engfuncs;
	static int sender;
	sender = -1;
	g_engfuncs.pfnWriteByte = []( int value ) { sender = value; };
	g_engfuncs.pfnWriteString = []( const char * ) {};
	const int before = messages;
	ClientPrint( nullptr, HUD_PRINTCENTER, "test" );
	UTIL_SayText( "test", nullptr );
	UTIL_SayTextAll( nullptr, nullptr );
	UTIL_SayTextAll( "test", GetClassPtr( (CBaseEntity *)&ed.v ) );
	assert( before == messages );
	UTIL_SayTextAll( "test", nullptr );
	assert( before + 1 == messages && 0 == sender );
	g_engfuncs = savedEngine;
}

static void TestLadder()
{
	constexpr int startOff = 1;
	for ( int flags : { 0, startOff } )
	{
		TestEdict ed;
		func_ladder( &ed.v );
		auto ladder = CBaseEntity::Instance( &ed );
		ed.v.model = MAKE_STRING( "*1" );
		ed.v.spawnflags = flags;
		ladder->Spawn();
		assert( ( flags ? CONTENTS_EMPTY : CONTENTS_LADDER ) == ed.v.skin );
		ladder->Use( nullptr, nullptr, USE_TOGGLE, 0 );
		assert( ( flags ? CONTENTS_LADDER : CONTENTS_EMPTY ) == ed.v.skin );
		ladder->Use( nullptr, nullptr, USE_OFF, 0 );
		assert( CONTENTS_EMPTY == ed.v.skin );
		ladder->Use( nullptr, nullptr, USE_ON, 0 );
		assert( CONTENTS_LADDER == ed.v.skin );
	}
}

static void TestMaterialAndSpeaker()
{
	auto &list = CServer_SoundEngine::GetSoundEngine()->m_Materials;
	char name[] = "metal_custom001";
	std::strcpy( list.m_Materials[0].name, name );
	list.m_Materials[0].type = 'M';
	list.m_iMaterialCount = 1;
	assert( 'M' == TEXTURETYPE_Find( name ) );
	list.Reset();

	TestEdict ed;
	speaker( &ed.v );
	auto entity = CBaseEntity::Instance( &ed );
	KeyValueData key{};
	key.szKeyName = (char *) "preset";
	key.szValue = (char *) "13";
	entity->KeyValue( &key );
	entity->Spawn();
	const float start = gpGlobals->time;
	gpGlobals->time = ed.v.nextthink;
	entity->Think();
	assert( 0 == ed.v.nextthink );
	gpGlobals->time = start;
}

static void TestChangeLevelInventory()
{
	auto savedEngine = g_engfuncs;
	const float start = gpGlobals->time;
	gpGlobals->time = 10;
	g_engfuncs.pfnCVarGetString = []( const char *name ) {
		assert( !std::strcmp( name, "sv_notransition" ) );
		return "";
	};
	TestEdict ed, playerEd;
	trigger_changelevel( &ed.v );
	auto trigger = CBaseEntity::Instance( &ed );
	ed.v.model = MAKE_STRING( "*1" );
	ed.v.targetname = MAKE_STRING( "exit" );
	KeyValueData key{};
	key.szKeyName = (char *) "map";
	key.szValue = (char *) "nextmap";
	trigger->KeyValue( &key );
	key.szKeyName = (char *) "item_name_required";
	key.szValue = (char *) "keycard";
	key.fHandled = FALSE;
	trigger->KeyValue( &key );
	assert( key.fHandled );
	trigger->Spawn();
	auto player = GetClassPtr( (CBasePlayer *)&playerEd.v );
	playerEd.v.solid = SOLID_SLIDEBOX;
	assert( trigger->m_pfnUse );
	trigger->Use( player, player, USE_ON, 0 );
	assert( 0 == ed.v.dmgtime );
	gpGlobals->time = start;
	g_engfuncs = savedEngine;
}

static void TestDecalFilter()
{
	TestEdict surface;
	GetClassPtr( (CBaseEntity *)&surface.v );
	surface.v.solid = SOLID_BSP;
	TraceResult trace{};
	trace.pHit = &surface;
	const int before = messages;
	const int index = gDecals[DECAL_GUNSHOT1].index;
	gDecals[DECAL_GUNSHOT1].index = 1;
	surface.v.effects = EF_NODECALS;
	UTIL_DecalTrace( &trace, DECAL_GUNSHOT1 );
	UTIL_PlayerDecalTrace( &trace, 1, DECAL_GUNSHOT1, FALSE );
	assert( before == messages );
	surface.v.effects = 0;
	UTIL_DecalTrace( &trace, DECAL_GUNSHOT1 );
	UTIL_PlayerDecalTrace( &trace, 1, DECAL_GUNSHOT1, FALSE );
	assert( before + 2 == messages );
	gDecals[DECAL_GUNSHOT1].index = index;
}

static void TestMonsterAttackChecks()
{
	struct Attacker : CBaseMonster
	{
		float distance = 0;
		bool tankAvailable = true;
		bool CheckTankUsage() override { return tankAvailable; }
		BOOL CheckRangeAttack1( float, float range ) override
		{
			distance = range;
			return TRUE;
		}
	};

	TestEdict ed, enemy;
	auto monster = GetClassPtr( (Attacker *)&ed.v );
	auto target = GetClassPtr( (CBaseEntity *)&enemy.v );
	enemy.v.classname = MAKE_STRING( "monster_alien_voltigore" );
	monster->m_afCapability = bits_CAP_USE_TANK | bits_CAP_RANGE_ATTACK1;
	monster->CheckAttacks( target, 200 );
	assert( monster->HasConditions( bits_COND_CAN_USE_TANK ) );
	assert( 125 == monster->distance );
	assert( !monster->NoFriendlyFire( g_vecZero, nullptr ) );

	monster->tankAvailable = false;
	enemy.v.classname = MAKE_STRING( "func_breakable" );
	enemy.v.solid = SOLID_BSP;
	monster->m_vecEnemyLKP = Vector( 200, 0, 0 );
	auto trace = g_engfuncs.pfnTraceLine;
	static edict_t *hit;
	hit = &enemy;
	g_engfuncs.pfnTraceLine = []( const float *, const float *, int, edict_t *, TraceResult *result ) {
		*result = {};
		result->pHit = hit;
		result->flFraction = 0.25f;
		result->vecEndPos = Vector( 50, 0, 0 );
	};
	monster->CheckAttacks( target, 200 );
	assert( !monster->HasConditions( bits_COND_CAN_USE_TANK ) );
	assert( 50 == monster->distance );
	hit = nullptr;
	g_engfuncs.pfnTraceLine = trace;
	monster->m_afCapability = bits_CAP_SQUAD;
	assert( monster->NoFriendlyFire( g_vecZero, nullptr ) );
}

static void TestMonsterLocalRoutes()
{
	struct Walker : CBaseMonster
	{
		float limit = 256;
		Schedule_t loseEnemy{};
		Schedule_t *GetScheduleOfType( int ) override { return &loseEnemy; }
		int CheckLocalMove( const Vector &, const Vector &end, CBaseEntity *, float *, Vector *reached, bool ) override
		{
			if ( reached )
				*reached = Vector( std::min( limit, end.x ), 0, 0 );
			return end.x > limit ? LOCALMOVE_INVALID : LOCALMOVE_VALID;
		}
	};

	TestEdict ed, guard;
	auto walker = GetClassPtr( (Walker *)&ed.v );
	assert( MOVEGOAL_COVER == walker->RouteClassify( bits_MF_TO_COVER ) );
	walker->m_Route[0].vecJumpVelocity = Vector( 0, 0, 100 );
	const Vector nearGoal( 128, 0, 0 ), farGoal( 512, 0, 0 );
	assert( walker->BuildNearestRoute( nearGoal, g_vecZero, 0, 600 ) );
	assert( nearGoal == walker->m_vecMoveGoal );
	assert( walker->MoveToCover( ACT_RUN, 0, nearGoal, 0 ) );
	assert( MOVEGOAL_COVER == walker->m_movementGoal );
	assert( walker->FRefreshRoute() && MOVEGOAL_COVER == walker->m_movementGoal );
	assert( g_vecZero == walker->m_Route[0].vecJumpVelocity );
	assert( walker->BuildNearestRoute( farGoal, g_vecZero, 0, 600 ) );
	assert( Vector( 256, 0, 0 ) == walker->m_vecMoveGoal );
	walker->limit = 128;
	assert( !walker->BuildNearestRoute( farGoal, g_vecZero, 0, 600 ) );

	walker->limit = 512;
	walker->m_hGuardEnt = GetClassPtr( (CBaseEntity *)&guard.v );
	assert( walker->BuildRoute( Vector( 256, 0, 0 ), bits_MF_TO_LOCATION, nullptr ) );
	assert( !walker->BuildRoute( farGoal, bits_MF_TO_LOCATION, nullptr ) );
	assert( walker->MovementIsComplete() && !walker->m_Route[0].iType );
	walker->m_pSchedule = &walker->loseEnemy;
	assert( walker->BuildRoute( farGoal, bits_MF_TO_LOCATION, nullptr ) );

	// Ground contact takes precedence over water level when descending.
	walker->m_flMoveWaitFinished = gpGlobals->time + 1;
	ed.v.velocity.z = -10;
	ed.v.groundentity = &guard;
	walker->Move( 0.1f );
	assert( MOVETYPE_STEP == ed.v.movetype );
	ed.v.groundentity = nullptr;
	ed.v.waterlevel = 1;
	walker->Move( 0.1f );
	assert( MOVETYPE_TOSS == ed.v.movetype );
}

static void TestController()
{
	auto savedEngine = g_engfuncs;
	g_engfuncs.pfnCreateNamedEntity = []( int ) -> edict_t * { return nullptr; };
	TestEdict ed, enemy;
	monster_alien_controller( &ed.v );
	auto controller = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	struct Target : CBaseEntity
	{
		float received = 0;
		void TraceAttack( entvars_t *, float damage, Vector, TraceResult *, int ) override { received = damage; }
	};
	auto target = GetClassPtr( (Target *)&enemy.v );
	static edict_t *hit;
	hit = nullptr;
	g_engfuncs.pfnTraceHull = []( const float *start, const float *end, int, int hull, edict_t *, TraceResult *tr ) {
		assert( human_hull == hull && 48 == start[2] );
		*tr = {};
		tr->flFraction = hit ? 0.5f : 1;
		tr->pHit = hit;
		tr->vecEndPos = Vector( end );
	};
	const Vector destination( 60, 0, 0 );
	Vector reached;
	float distance = 0;
	assert( LOCALMOVE_VALID == controller->CheckLocalMove( g_vecZero, destination, nullptr, &distance, &reached ) );
	// The retail controller adds 32 to the already raised hull endpoint for its distance check.
	assert( 100 == distance && Vector( 60, 0, 48 ) == reached );
	hit = &enemy;
	assert( LOCALMOVE_VALID == controller->CheckLocalMove( g_vecZero, destination, target, nullptr ) );
	assert( LOCALMOVE_INVALID == controller->CheckLocalMove( g_vecZero, destination, nullptr, nullptr ) );
	hit = nullptr;

	// A refused head ball must leave the controller alive.
	constexpr int CONTROLLER_AE_BALL_SHOOT = 2;
	MonsterEvent_t event{};
	event.event = CONTROLLER_AE_BALL_SHOOT;
	controller->HandleAnimEvent( &event );
	assert( !( ed.v.flags & FL_KILLME ) );

	for ( auto create : { controller_head_ball, controller_energy_ball } )
	{
		TestEdict ball;
		create( &ball.v );
		ball.v.owner = &ed;
		auto projectile = CBaseEntity::Instance( &ball );
		projectile->Spawn();
		constexpr int EFLAG_IGNOREGRAVITY = 4;
		assert( projectile->HasEntityFlag( EFLAG_IGNOREGRAVITY ) );
		if ( create == controller_head_ball )
		{
			projectile->MyMonsterPointer()->m_hEnemy = target;
			ball.v.origin.x = 65536;
			projectile->Think();
			assert( !( ball.v.flags & FL_KILLME ) );
			ball.v.origin.x += 1;
			projectile->Think();
			assert( ball.v.flags & FL_KILLME );
		}
		else
		{
			extern cvar_t sk_controller_dmgball;
			const float oldDamage = sk_controller_dmgball.value;
			sk_controller_dmgball.value = 7;
			enemy.v.takedamage = DAMAGE_YES;
			projectile->Touch( target );
			assert( 21 == target->received );
			sk_controller_dmgball.value = oldDamage;
		}
	}
	g_engfuncs = savedEngine;
}

static void TestSquidSpit()
{
	struct Victim : CBaseEntity
	{
		entvars_t *attacker = nullptr;
		int TakeDamage( entvars_t *, entvars_t *source, float, int ) override
		{
			attacker = source;
			return 1;
		}
	};

	auto frames = g_engfuncs.pfnModelFrames;
	g_engfuncs.pfnModelFrames = []( int ) { return 1; };
	TestEdict owner, victim;
	monster_bullchicken( &owner.v );
	auto target = GetClassPtr( (Victim *)&victim.v );
	victim.v.takedamage = DAMAGE_YES;
	auto squid = CBaseEntity::Instance( &owner );
	owner.v.health = 100;
	owner.v.takedamage = DAMAGE_YES;
	victim.v.health = -1;
	squid->TakeDamage( &victim.v, &victim.v, 20, DMG_GENERIC );
	assert( 90 == owner.v.health );
	for ( bool removed : { false, true } )
	{
		TestEdict spit;
		squidspit( &spit.v );
		auto projectile = CBaseEntity::Instance( &spit );
		projectile->Spawn();
		assert( MOVETYPE_BOUNCE == spit.v.movetype && fabs( 0.7f - spit.v.gravity ) < 0.0001f );
		spit.v.owner = &owner;
		owner.free = removed;
		projectile->Touch( target );
		assert( ( removed ? &spit.v : &owner.v ) == target->attacker );
	}
	g_engfuncs.pfnModelFrames = frames;
}

static void TestAlienMovement()
{
	auto savedEngine = g_engfuncs;
	g_engfuncs.pfnCVarGetFloat = []( const char *name ) {
		assert( !std::strcmp( name, "sv_gravity" ) );
		return 600.0f;
	};
	TestEdict hound, fish;
	monster_houndeye( &hound.v );
	auto houndeye = CBaseEntity::Instance( &hound )->MyMonsterPointer();
	constexpr int HOUND_AE_HOPBACK = 6;
	MonsterEvent_t event{};
	event.event = HOUND_AE_HOPBACK;
	hound.v.flags |= FL_ONGROUND;
	houndeye->HandleAnimEvent( &event );
	assert( !( hound.v.flags & FL_ONGROUND ) && 180 == hound.v.velocity.z );
	g_engfuncs = savedEngine;

	monster_ichthyosaur( &fish.v );
	auto icky = CBaseEntity::Instance( &fish )->MyMonsterPointer();
	const float start = gpGlobals->time;
	struct Prey : CBaseEntity
	{
		int hits = 0;
		Vector BodyTarget( const Vector & ) override { return pev->origin; }
		int TakeDamage( entvars_t *, entvars_t *, float, int ) override { return ++hits; }
	};
	TestEdict preyEd;
	auto prey = GetClassPtr( (Prey *)&preyEd.v );
	icky->m_hEnemy = prey;
	preyEd.v.flags = FL_MONSTER;
	preyEd.v.movetype = MOVETYPE_FLY;
	gpGlobals->time = 10;
	constexpr int ICHTHYOSAUR_AE_SHAKE_RIGHT = 1;
	event.event = ICHTHYOSAUR_AE_SHAKE_RIGHT;
	icky->m_vecEnemyLKP = preyEd.v.origin = Vector( 113, 0, 0 );
	icky->HandleAnimEvent( &event );
	assert( 0 == prey->hits );
	icky->m_vecEnemyLKP = preyEd.v.origin = Vector( 112, 0, 0 );
	icky->HandleAnimEvent( &event );
	assert( 1 == prey->hits && g_vecZero == preyEd.v.punchangle );
	preyEd.v.movetype = MOVETYPE_STEP;
	icky->HandleAnimEvent( &event );
	assert( 2 == prey->hits && -18 == preyEd.v.punchangle.z );
	gpGlobals->time = start;
	icky->m_fSequenceFinished = true;
	fish.v.solid = SOLID_BBOX;
	fish.v.waterlevel = 3;
	Task_t die = { TASK_DIE, 0 };
	icky->RunTask( &die );
	assert( DEAD_DEAD == fish.v.deadflag && start + 30 == icky->m_flMaximumFadeWait );
	constexpr int TASK_ICHTHYOSAUR_FLOAT = LAST_COMMON_TASK + 3;
	Task_t drift = { TASK_ICHTHYOSAUR_FLOAT, 0 };
	gpGlobals->time = start + 30;
	icky->RunTask( &drift );
	assert( SOLID_BBOX == fish.v.solid );
	gpGlobals->time += 1;
	icky->RunTask( &drift );
	assert( SOLID_NOT == fish.v.solid && kRenderTransTexture == fish.v.rendermode );
	gpGlobals->time = start;
}

static void TestKingpin()
{
	auto savedEngine = g_engfuncs;
	auto engine = CServer_SoundEngine::GetSoundEngine();
	engine->m_bSoundListGenerated = true;
	const float start = gpGlobals->time;
	TestEdict ed, check, victim, eyes[4];
	monster_kingpin( &ed.v );
	auto kingpin = CBaseEntity::Instance( &ed )->MyMonsterPointer();
	kingpin->SetConditions( bits_COND_ENEMY_OCCLUDED );
	assert( kingpin->FCanCheckAttacks() );
	kingpin->SetConditions( bits_COND_ENEMY_TOOFAR );
	assert( !kingpin->FCanCheckAttacks() );
	kingpin->ClearConditions( bits_COND_ENEMY_OCCLUDED | bits_COND_ENEMY_TOOFAR );

	static TestEdict *sprites;
	static int count;
	sprites = eyes;
	count = 0;
	g_engfuncs.pfnCreateEntity = []() -> edict_t * {
		assert( count < 4 );
		return &sprites[count++];
	};
	g_engfuncs.pfnModelFrames = []( int ) { return 1; };
	g_engfuncs.pfnCreateNamedEntity = []( int ) -> edict_t * { return nullptr; };
	kingpin->m_fPlayerAlly = true;
	kingpin->Spawn();
	assert( 4 == count );
	assert( !std::strcmp( "Friendly Kingpin", STRING( kingpin->m_FormattedName ) ) );
	assert( kingpin->m_fCanPlayerFollow && kingpin->m_pfnUse == static_cast<USEPTR>( &CBaseMonster::FollowerPlayerUse ) );
	assert( kingpin->m_afCapability & bits_CAP_RANGE_ATTACK2 );
	assert( kingpin->m_afCapability & bits_CAP_MELEE_ATTACK1 );
	assert( !( kingpin->m_afCapability & bits_CAP_RANGE_ATTACK1 ) );

	static edict_t *hit;
	hit = &victim;
	GetClassPtr( (CBaseEntity *)&victim.v );
	g_engfuncs.pfnTraceHull = []( const float *, const float *, int, int, edict_t *, TraceResult *tr ) {
		*tr = {};
		tr->flFraction = 0.5f;
		tr->pHit = hit;
	};
	MonsterEvent_t swing{};
	swing.event = 1;
	victim.v.flags = FL_CLIENT | FL_ONGROUND;
	kingpin->HandleAnimEvent( &swing );
	assert( Vector( 10, 0, -15 ) == victim.v.punchangle );
	assert( !( victim.v.flags & FL_ONGROUND ) );

	g_engfuncs.pfnCreateNamedEntity = savedEngine.pfnCreateNamedEntity;
	kingpin_teleport_check( &check.v );
	check.ExpectCreation( "kingpin_teleport_check" );
	constexpr int TASK_KINGPIN_CHECK_TELEPORT = LAST_COMMON_TASK + 2;
	Task_t probe = { TASK_KINGPIN_CHECK_TELEPORT, 0 };
	kingpin->StartTask( &probe );
	kingpin->RunTask( &probe );
	assert( !check.free );
	gpGlobals->time = start + 0.2f;
	kingpin->RunTask( &probe );
	assert( check.free && TASKSTATUS_COMPLETE == kingpin->m_iTaskStatus );
	engine->Initialize();
	gpGlobals->time = start;
	g_engfuncs = savedEngine;
}

static void TestVoltigores()
{
	TestEdict adult, baby, enemy, shock;
	auto volt = GetClassPtr( (CVoltigore *)&adult.v );
	auto young = GetClassPtr( (CBabyVoltigore *)&baby.v );
	auto target = GetClassPtr( (CBaseEntity *)&enemy.v );
	for ( CBaseMonster *monster : { static_cast<CBaseMonster *>( volt ), static_cast<CBaseMonster *>( young ) } )
	{
		assert( R_NO == monster->IRelationship( nullptr ) );
		for ( auto name : { "monster_alien_grunt", "monster_babygarg", "monster_gargantua" } )
		{
			enemy.v.classname = MAKE_STRING( name );
			assert( R_NM == monster->IRelationship( target ) );
		}
		monster->m_fPlayerAlly = true;
		assert( R_NM != monster->IRelationship( target ) );
		monster->m_fPlayerAlly = false;
	}

	voltigoreshock( &shock.v );
	CBaseEntity::Instance( &shock )->Spawn();
	assert( kRenderTransAdd == shock.v.rendermode && 200 == shock.v.renderamt );

	auto savedEngine = g_engfuncs;
	auto savedGlobals = *gpGlobals;
	constexpr int beamCount = 10;
	constexpr int firstGib = beamCount + 1; // The explosion sprite follows the beams.
	constexpr int entityCount = firstGib + beamCount;
	TestEdict effects[entityCount];
	static TestEdict *entities;
	static int created, draws;
	entities = effects;
	created = draws = 0;
	g_engfuncs.pfnCreateEntity = []() -> edict_t * {
		assert( created < entityCount );
		return &entities[created++];
	};
	g_engfuncs.pfnIndexOfEdict = []( const edict_t *ed ) {
		for ( int i = 0; i < created; ++i )
			if ( &entities[i] == ed )
				return i + 1;
		return 0;
	};
	g_engfuncs.pfnPEntityOfEntIndex = []( int index ) -> edict_t * {
		return index > 0 && index <= created ? &entities[index - 1] : nullptr;
	};
	g_engfuncs.pfnModelFrames = []( int ) { return 1; };
	g_engfuncs.pfnMakeVectors = []( const float * ) {
		gpGlobals->v_forward = Vector( 1, 0, 0 );
		gpGlobals->v_up = Vector( 0, 1, 0 );
		gpGlobals->v_right = Vector( 0, 0, 1 );
	};
	g_engfuncs.pfnRandomFloat = []( float low, float high ) {
		int axis = draws++ % 3;
		assert( ( axis == 1 ? 0 : -1 ) == low && 1 == high );
		return axis == 0 ? -1.0f : axis == 1 ? 0.5f : 1.0f;
	};
	g_engfuncs.pfnTraceLine = []( const float *, const float *end, int, edict_t *, TraceResult *tr ) {
		*tr = {};
		tr->vecEndPos = Vector( end );
#ifdef _WIN32
		assert( Vector( 256, 128, -256 ) == tr->vecEndPos );
#else
		assert( Vector( -256, 128, 256 ) == tr->vecEndPos );
#endif
	};
	volt->CreateDeathBeams();
	assert( beamCount == created && beamCount * 3 == draws );
	g_engfuncs.pfnRandomFloat = savedEngine.pfnRandomFloat;
	g_engfuncs.pfnTraceLine = savedEngine.pfnTraceLine;
	volt->SpawnGibs();
	assert( entityCount == created );
	assert( kRenderTransAdd == effects[beamCount].v.rendermode );
	assert( Vector( 200, 200, 95 ) == effects[beamCount].v.rendercolor );
	for ( int i = 0; i < beamCount; ++i )
	{
		assert( SOLID_TRIGGER == effects[firstGib + i].v.solid );
		auto beam = static_cast<CBeam *>( CBaseEntity::Instance( &effects[i] ) );
		assert( firstGib + i + 1 == beam->GetStartEntity() );
		int adjacent = i == beamCount - 1 ? i - 1 : i + 1;
		assert( firstGib + adjacent + 1 == beam->GetEndEntity() );
	}
	g_engfuncs = savedEngine;
	*gpGlobals = savedGlobals;
}

static void TestGrappleTongue()
{
	TestEdict ed;
	grappletongue( &ed.v );
	auto tongue = static_cast<CBarnacleGrappleTongue *>( CBaseEntity::Instance( &ed ) );
	// Retail 5.26 allocation size and termination flag offset.
#ifdef _WIN32
	constexpr int entitySize = 0x178, terminateOffset = 0x174;
#else
	constexpr int entitySize = 0x188, terminateOffset = 0x184;
#endif
	assert( entitySize == sizeof( *tongue ) );
	auto bytes = reinterpret_cast<const unsigned char *>( tongue );
	assert( bytes + terminateOffset == reinterpret_cast<const unsigned char *>( &tongue->m_fTerminate ) );
	tongue->Spawn();
	assert( !tongue->m_fTerminate );
	const float delay = tongue->m_flPullDelay;
	tongue->Touch( nullptr ); // The owning player is gone.
	assert( tongue->m_fTerminate && delay == tongue->m_flPullDelay );
	tongue->FlyThink();
	assert( ed.free );
}

static void TestAlienModels()
{
	auto savedEngine = g_engfuncs;
	g_engfuncs.pfnCreateNamedEntity = []( int ) -> edict_t * { return nullptr; };
	g_engfuncs.pfnAngleVectors = []( const float *, float *forward, float *, float * ) {
		if ( forward )
			Vector( 1, 0, 0 ).CopyToArray( forward );
	};
	TestModels( monster_alien_controller, "models/controller.mdl" );
	TestModels( monster_bullchicken, "models/bullsquid.mdl" );
	TestModels( monster_houndeye, "models/houndeye.mdl" );
	TestModels( monster_ichthyosaur, "models/icky.mdl" );
	g_engfuncs = savedEngine;
}

int main()
{
	globalvars_t globals{};
	globals.pStringBase = "";
	gpGlobals = &globals;
	InitEngine();
	auto engine = CServer_SoundEngine::GetSoundEngine();
	engine->Initialize();
	TestSnarkThrow();
	TestKillVoteAfterDisconnect();
	TestSounds();
	TestLayHeadcrab();
	engine->m_Sounds.emplace_back( "weapons/g_bounce3.wav" );
	engine->m_Sounds.emplace_back( "tfc/items/itembk2.wav" );
	TestBeverage( nullptr, 0 );
	TestBeverage( "models/custom_can.mdl", 15 );
	TestMonsterDrop( g_vecZero );
	TestMonsterDrop( Vector( 50, 20, 0 ) );
	TestRemovedDrop();
	CHalfLifeRules rules;
	g_pGameRules = &rules;
	TestTankSpawn();
	TestTankLaserSelection();
	TestMultiplayerRules();
	TestCombatAndWeapons();
	TestMonsterSchedules();
	TestVehicleSeats();
	TestVehicleTank();
	TestLightningSave( true );
	TestLightningSave( false );
	TestBeamDamage();
	TestMapCounters();
	TestInventoryCallbacks( false );
	TestInventoryCallbacks( true );
	TestSquadEnemySharing();
	TestSquadTalkSave( false );
	TestSquadTalkSave( true );
	TestModels( monster_rat, "models/bigrat.mdl" );
	TestModels( monster_cockroach, "models/roach.mdl" );
	TestModels( monster_bloater, "models/floater.mdl" );
	TestModels( hornet, "models/hornet.mdl" );
	TestModels( monster_headcrab, "models/headcrab.mdl" );
	TestModels( monster_babycrab, "models/baby_headcrab.mdl" );
	TestApacheCrash();
	TestHVRRocket();
	TestModels( monster_apache, "models/apache.mdl", "hvr_rocket" );
	TestBabyGargHide();
	TestModels( monster_babygarg, "models/babygarg.mdl" );
	TestModels( monster_osprey, "models/osprey.mdl", "monster_human_medic_ally" );
	TestModels( monster_blkop_osprey, "models/blkop_osprey.mdl", "monster_male_assassin" );
	TestOspreyRemovedGoal();
	TestOspreyExplosion( monster_osprey );
	TestOspreyExplosion( monster_blkop_osprey );
	TestModels( monster_barney, "models/barney.mdl" );
	TestTentacleCycle();
	TestModels( monster_tentacle, "models/tentacle2.mdl" );
	TestModels( monster_tentaclemaw, "models/maw.mdl" );
	TestMinigunDamage();
	TestHeavyGruntTargets();
	TestModels( monster_hwgrunt, "models/hwgrunt.mdl" );
	TestMinigunDrop();
	TestAssassinJump();
	TestModels( monster_human_assassin, "models/hassassin.mdl" );
	TestGruntMovementTask();
	TestModels( monster_human_grunt, "models/hgrunt.mdl" );
	TestTorchBeamAndDisarm();
	TestBodyGuardShell();
	TestModels( monster_human_torch_ally, "models/hgrunt_torchf.mdl" );
	TestModels( monster_bodyguard, "models/bgman.mdl" );
	engine->m_bSoundListGenerated = true;
	TestTurretLifecycle();
	TestModels( monster_miniturret, "models/miniturret.mdl" );
	TestModels( monster_sentry, "models/sentry.mdl" );
	TestGargantuaSlash();
	TestModels( monster_gargantua, "models/garg.mdl" );
	TestBigMommaAttacks();
	TestModels( monster_bigmomma, "models/big_mom.mdl", "monster_babycrab" );
	engine->m_bSoundListGenerated = true;
	TestNihilanthProjectiles();
	engine->Initialize();
	TestScriptExit();
	TestScriptEntities();
	TestWorldModels();
	TestTriggeredDecal();
	engine->m_bSoundListGenerated = true;
	TestVariantSave( monster_human_grunt_ally, 8, 8 );
	TestVariantSave( monster_human_medic_ally, 1, 7 );
	TestVariantSave( monster_male_assassin, 8, 5 );
	TestGruntVariants();
	engine->Initialize();
	TestModels( monster_human_grunt_ally, "models/hgrunt_opforf.mdl" );
	TestModels( monster_human_medic_ally, "models/hgrunt_medicf.mdl" );
	TestModels( monster_male_assassin, "models/massn.mdl" );
	TestGruntRepel();
	engine->m_bSoundListGenerated = true;
	TestRobotGrunt();
	engine->Initialize();
	TestModels( monster_robogrunt, "models/rgrunt.mdl" );
	TestShockTrooper();
	TestSharedRandomAndMessages();
	TestLadder();
	TestMaterialAndSpeaker();
	TestChangeLevelInventory();
	TestDecalFilter();
	TestMonsterAttackChecks();
	TestMonsterLocalRoutes();
	engine->m_bSoundListGenerated = true;
	TestController();
	TestSquidSpit();
	TestAlienMovement();
	engine->Initialize();
	TestKingpin();
	TestVoltigores();
	TestGrappleTongue();
	TestAlienModels();
	g_pGameRules = nullptr;
}
