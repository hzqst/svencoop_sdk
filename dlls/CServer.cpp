#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "CServer.h"
#include "server_commands.h"
#include "CServerCrypto.h"
#include "ModelUtils.h"
#include "iengineserver.h"
#include "CPlayerDatabase.h"
#include "CPlayerExtrasList.h"
#include "server_support.h"
#include "user_messages.h"
#include "CVoteManager.h"
#include "game.h"
#include "CASServerManager.h"
#include "CASHook.h"
#include "CString.h"
#include <time.h>

#define EXTRAS_AUTH_RETRY_TIME	1.0f
#define EXTRAS_QUERY_COOLDOWN	10.0f
#define EXTRAS_QUERY_RETRY_MAX	30.0f
#define EXTRAS_REFRESH_MIN_TIME	180.0f
#define EXTRAS_REFRESH_MAX_TIME	900.0f
#define EXTRAS_BAN_TIME_SCALE	10.0f

enum
{
	SERVER_PLAYER_SLOTS = 32 + 1
};

struct ServerPlayerData
{
	CBasePlayer    *player;
	char           authId[EXTRAS_AUTHID_LENGTH + 1];
	unsigned char  key[SERVER_CRYPTO_DIGEST_SIZE];
	unsigned int   generation;
	int            serial;
	int            userId;
	float          lastAttempt;
	bool           keyReady;
	bool           joinPending;
};

struct ServerPlayerQuery
{
	ServerPlayerQuery( const char *authId, const char *ip, float now )
	    : database( authId, ip, (long long) time( NULL ), now ), next( NULL )
	{
	}

	CPlayerDatabase    database;
	unsigned int       slot;
	unsigned int       generation;
	int                serial;
	int                userId;
	ServerPlayerQuery  *next;
};

// Player storage
class CServerState
{
public:
	CServerState();
	~CServerState();
	CBasePlayer *Player( unsigned int slot ) const;
	bool BindPlayer( unsigned int slot, CBasePlayer *player, bool joining = false );
	void ResetPlayer( unsigned int slot );
	void SendIdentity( unsigned int slot );
	bool CacheExtras( unsigned int slot, CBasePlayer *player );
	void SendExtras( unsigned int source, unsigned int recipient );
	void ApplyExtras( unsigned int slot, const extrasinfo_s &info );
	void FinishQueries();
	bool HasQuery( unsigned int slot ) const;

	unsigned int       playerCount;
	unsigned int       reservedSlots;
	CVoteManager       votes;
	ServerPlayerData   players[SERVER_PLAYER_SLOTS];
	CPlayerExtrasList  local;
	CServerCrypto      crypto;
	ServerPlayerQuery  *queries;
	bool               curlReady;
	char               ipAddress[EXTRAS_IP_ADDRESS_LENGTH + 1];
};

static CServer *g_pServer;

CServerState::CServerState() : playerCount( 0 ), reservedSlots( 0 ), queries( NULL ), curlReady( false )
{
	memset( players, 0, sizeof( players ) );
	ipAddress[0] = 0;

	for ( unsigned int i = 0; i < SERVER_PLAYER_SLOTS; i++ )
		ResetPlayer( i );

	if ( !local.Load() )
		ALERT( at_error, "CServer: Unable to load the embedded player extras list.\n" );

	curlReady = CPlayerDatabase::Initialize();

	if ( !curlReady )
		ALERT( at_error, "CPlayerDatabase: cURL failed to initialize. Can't request extras.\n" );
}

CServerState::~CServerState()
{
	for ( ServerPlayerQuery *query = queries; query; query = query->next )
		query->database.Cancel();

	while ( queries )
	{
		ServerPlayerQuery *query = queries;

		queries = query->next;
		delete query;
	}

	if ( curlReady )
		CPlayerDatabase::Shutdown();
}

static unsigned int PlayerSlotIndex( const CBasePlayer *player )
{
	edict_t *entity = player && player->pev ? ENT( player->pev ) : NULL;
	return entity && !entity->free ? ENTINDEX( entity ) : 0;
}

CBasePlayer *CServerState::Player( unsigned int slot ) const
{
	if ( !slot || slot >= SERVER_PLAYER_SLOTS || slot > (unsigned int) gpGlobals->maxClients
	     || !players[slot].player )
		return NULL;

	edict_t *entity = INDEXENT( slot );

	if ( !entity || entity->free || entity->serialnumber != players[slot].serial
	     || GETPLAYERUSERID( entity ) != players[slot].userId )
		return NULL;

	CBasePlayer *player = (CBasePlayer *) CBaseEntity::Instance( entity );

	return player == players[slot].player && player->pev && player->edict() == entity
	       && player->IsPlayer() && player->m_fConnected ? player : NULL;
}

bool CServerState::BindPlayer( unsigned int slot, CBasePlayer *player, bool joining )
{
	if ( !slot || slot >= SERVER_PLAYER_SLOTS || slot > (unsigned int) gpGlobals->maxClients
	     || !player || !player->pev || !player->IsPlayer() || !player->m_fConnected )
		return false;

	edict_t *entity = INDEXENT( slot );

	if ( !entity || entity->free || player->edict() != entity || CBaseEntity::Instance( entity ) != player )
		return false;

	// A new connection must invalidate outstanding queries even if the player was already bound.
	if ( joining || Player( slot ) != player )
	{
		ResetPlayer( slot );
		player->ResetPlayerExtras();

		ServerPlayerData &state = players[slot];
		const char *authId = GETPLAYERAUTHID( entity );

		state.player = player;
		state.serial = entity->serialnumber;
		state.userId = GETPLAYERUSERID( entity );
		UTIL_CopyString( state.authId, authId ? authId : "", sizeof( state.authId ) );
	}

	return true;
}

void CServerState::ResetPlayer( unsigned int slot )
{
	ServerPlayerData &state = players[slot];
	unsigned int generation = state.generation + 1;

	memset( &state, 0, sizeof( state ) );
	state.generation = generation;
	state.lastAttempt = -1.0f;
}

void CServerState::SendIdentity( unsigned int slot )
{
	CBasePlayer *player = Player( slot );

	if ( !player || ( player->pev->flags & FL_FAKECLIENT ) )
		return;

	ServerPlayerData &state = players[slot];
	const char *id = CVAR_GET_FLOAT( "sv_lan" ) != 0.0f
	                 ? g_pEngineServer->GetAddressOfPlayer( player->edict(), 0 )
	                 : GETPLAYERAUTHID( player->edict() );

	// Derive the key from the same bounded strings the client reads from ClServerInfo and ServerName.
	char identity[EXTRAS_AUTHID_LENGTH];
	UTIL_CopyString( identity, id ? id : "", sizeof( identity ) );
	char hostname[MAX_SERVERNAME_LENGTH] = {};
	UTIL_CopyString( hostname, CVAR_GET_STRING( "hostname" ), sizeof( hostname ) );
	const char *map = STRING( gpGlobals->mapname );
	char plain[2048];

	if ( !identity[0] || !hostname[0] || !map || !*map || state.userId < 1 )
	{
		// Players joining while this key is unavailable miss the cached Extras in their initial snapshot.
		if ( player->m_EncryptedExtras.encryptedData )
			player->m_bPlayerExtrasDirty = true;
		state.keyReady = false;
		player->m_EncryptedExtras.Clear();
		return;
	}

	snprintf( plain, sizeof( plain ), "%u\n%s\n%u\n%.31s\n%s", slot, hostname,
	          state.userId, map, identity );
	unsigned char key[SERVER_CRYPTO_DIGEST_SIZE];
	crypto.Digest( key, (const unsigned char *) plain, (unsigned int) strlen( plain ) );
	if ( !state.keyReady || memcmp( key, state.key, sizeof( key ) ) )
	{
		player->m_EncryptedExtras.Clear();
		memcpy( state.key, key, sizeof( key ) );
	}
	state.keyReady = true;

	MESSAGE_BEGIN( MSG_ONE, gmsgServerName, NULL, player->edict() );
	WRITE_STRING( hostname );
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_ONE, gmsgClServerInfo, NULL, player->edict() );
	WRITE_BYTE( slot );
	WRITE_LONG( state.userId );
	WRITE_STRING( identity );
	MESSAGE_END();
}

static bool EncryptExtras( CServerCrypto &crypto, unsigned int slot, const extrasinfo_s &info,
                           const ServerPlayerData &state, servercryptdata_t &data )
{
	if ( !state.keyReady || info.iLevel < EXTRAS_BANNED || !info.szAuthId[0]
	     || !strcmp( info.szAuthId, "VALVE_ID_PENDING" ) )
		return false;

	char plain[220];
	snprintf( plain, sizeof( plain ), "%u\n%s\n\"%s\"\n\"%s\"\n%d", slot, info.szAuthId,
	          info.szName[0] ? info.szName : "Player",
	          info.szDescription[0] ? info.szDescription : "-", info.iLevel );

	return crypto.Encrypt( data, (const unsigned char *) plain, (unsigned int) strlen( plain ), state.key, sizeof( state.key ) );
}

bool CServerState::CacheExtras( unsigned int slot, CBasePlayer *player )
{
	return player->m_EncryptedExtras.encryptedData
	       || EncryptExtras( crypto, slot, player->m_Extras, players[slot], player->m_EncryptedExtras );
}

void CServerState::SendExtras( unsigned int source, unsigned int recipient )
{
	CBasePlayer *sender = Player( source );
	CBasePlayer *target = Player( recipient );
	if ( !sender || !target || ( target->pev->flags & FL_FAKECLIENT ) || !players[recipient].keyReady )
		return;

	const ServerPlayerData &receiver = players[recipient];
	servercryptdata_t data;
	// Bots never receive ClServerInfo and have no key of their own.
	if ( sender->pev->flags & FL_FAKECLIENT )
	{
		if ( EncryptExtras( crypto, source, sender->m_Extras, receiver, data ) )
			crypto.SendCryptData( data, gmsgClExtrasInfo, target->edict() );
		return;
	}

	if ( !CacheExtras( source, sender ) )
		return;

	const servercryptdata_t &cached = sender->m_EncryptedExtras;
	if ( source == recipient )
	{
		crypto.SendCryptData( cached, gmsgClExtrasInfo, target->edict() );
		return;
	}

	const ServerPlayerData &owner = players[source];
	if ( crypto.Recrypt( cached, owner.key, sizeof( owner.key ), data, receiver.key, sizeof( receiver.key ) ) )
		crypto.SendCryptData( data, gmsgClExtrasInfo, target->edict() );
}

void CServerState::ApplyExtras( unsigned int slot, const extrasinfo_s &info )
{
	CBasePlayer *player = Player( slot );

	if ( !player || !info.szAuthId[0] || info.iLevel < EXTRAS_BANNED )
		return;

	player->m_Extras = info;
	player->m_EncryptedExtras.Clear();
	CacheExtras( slot, player );
	player->m_flNextPlayerExtrasRefresh = gpGlobals->time + RANDOM_FLOAT( EXTRAS_REFRESH_MIN_TIME, EXTRAS_REFRESH_MAX_TIME );
	player->m_bPlayerExtrasDirty = true;

	if ( info.iLevel == EXTRAS_BANNED )
		CServer::GetInstance()->BanPlayer( player, players[slot].authId, RANDOM_FLOAT( EXTRAS_REFRESH_MIN_TIME, EXTRAS_REFRESH_MAX_TIME ) * EXTRAS_BAN_TIME_SCALE );
}

bool CServerState::HasQuery( unsigned int slot ) const
{
	for ( const ServerPlayerQuery *query = queries; query; query = query->next )
	{
		if ( query->slot == slot && query->generation == players[slot].generation )
			return true;
	}

	return false;
}

void CServerState::FinishQueries()
{
	ServerPlayerQuery **link = &queries;

	while ( *link )
	{
		ServerPlayerQuery *query = *link;

		if ( !query->database.IsFinished() )
		{
			link = &query->next;
			continue;
		}

		query->database.Join();
		*link = query->next;
		const extrasinfo_s &result = query->database.GetResult();
		const unsigned int slot = query->slot;
		CBasePlayer *player = Player( slot );

		// A reconnect can reuse both the slot and the Steam ID.
		if ( player && players[slot].generation == query->generation
		     && players[slot].serial == query->serial && players[slot].userId == query->userId )
		{
			const char *authId = GETPLAYERAUTHID( player->edict() );

			if ( authId && *authId && !strcmp( authId, players[slot].authId ) && !strcmp( authId, result.szAuthId ) )
			{
				if ( result.iLevel >= EXTRAS_BANNED )
				{
					if ( player->m_Extras != result )
						ApplyExtras( slot, result );
					else
						player->m_Extras.flLastQuery = result.flLastQuery;
				}
				else if ( query->database.GetError()[0] )
					ALERT( at_error, "CPlayerDatabase: %s\n", query->database.GetError() );
			}
		}

		delete query;
	}
}

CServer::CServer() : m_pState( new CServerState ), m_flRestartTime( 0 )
{
}

CServer::~CServer()
{
	delete m_pState;
}

CServer *CServer::GetInstance()
{
	if ( !g_pServer )
		g_pServer = new CServer;

	return g_pServer;
}

void CServer::DestroyInstance()
{
	delete g_pServer;
	g_pServer = NULL;
}

void CServer::MapInit()
{
	m_flRestartTime = 0;
	m_pState->playerCount = 0;
	m_pState->votes.MapInit();
}

void CServer::MapEnd()
{
	for ( ServerPlayerQuery *query = m_pState->queries; query; query = query->next )
		query->database.Cancel();

	for ( unsigned int i = 1; i < SERVER_PLAYER_SLOTS; i++ )
	{
		if ( CBasePlayer *player = m_pState->Player( i ) )
			player->ResetPlayerExtras();
		m_pState->ResetPlayer( i );
	}
}

bool CServer::ClientConnected( edict_s *client, const char *name, const char *address, char *rejectReason )
{
	if ( !CASServerManager::GetInstance()->IsScriptLifecycleEntered() )
		return true;

	CString playerName( name );
	CString playerAddress( address );
	int available = gpGlobals->maxClients - (int) m_pState->playerCount;

	if ( available <= (int) m_pState->reservedSlots )
	{
		bool allow = false;

		g_CanPlayerUseReservedSlotHook.Call( 0, client, &playerName, &playerAddress, &allow );

		if ( !allow )
		{
			UTIL_CopyString( rejectReason, "Kicked due to reserved slot", 128 );
			return false;
		}
	}

	return true;
}

void CServer::ClientPutInServer( CBasePlayer *player )
{
	const unsigned int slot = PlayerSlotIndex( player );

	if ( !m_pState->BindPlayer( slot, player, true ) )
		return;

	const char *authId = GETPLAYERAUTHID( player->edict() );

	if ( authId && !strncmp( authId, "STEAM_666:", 10 ) )
	{
		BanPlayer( player, authId, RANDOM_FLOAT( EXTRAS_REFRESH_MIN_TIME, EXTRAS_REFRESH_MAX_TIME ) * EXTRAS_BAN_TIME_SCALE );
		return;
	}

	m_pState->playerCount++;
	player->m_fGameHUDInitialized = FALSE;
	m_pState->players[slot].joinPending = true;
	m_pState->SendIdentity( slot );
}

bool CServer::BeginPlayerHUD( CBasePlayer *player )
{
	const unsigned int slot = PlayerSlotIndex( player );
	if ( !player || m_pState->Player( slot ) != player )
		return false;

	// Restoring a save can bind a slot without a new ClientPutInServer.
	UpdatePlayerExtras( player );
	m_pState->SendIdentity( slot );
	ServerPlayerData &state = m_pState->players[slot];
	const bool pending = state.joinPending;
	state.joinPending = false;
	return pending;
}

void CServer::SendPlayerExtras( CBasePlayer *player, CBasePlayer *recipient )
{
	if ( !player || !recipient || ( player == recipient && !player->m_bPlayerExtrasDirty ) )
		return;

	m_pState->SendExtras( PlayerSlotIndex( player ), PlayerSlotIndex( recipient ) );
}

void CServer::ClientDisconnected( edict_t *client )
{
	unsigned int slot = client ? ENTINDEX( client ) : 0;

	if ( !slot || slot >= SERVER_PLAYER_SLOTS )
		return;

	m_pState->ResetPlayer( slot );

	if ( m_pState->playerCount )
		m_pState->playerCount--;
	else
		ALERT( at_error, "More players left than have joined!\n" );
}

int CServer::UpdatePlayerExtras( CBasePlayer *player, bool force )
{
	const unsigned int slot = PlayerSlotIndex( player );

	if ( !m_pState->BindPlayer( slot, player ) )
		return EXTRAS_INIT;

	ServerPlayerData &state = m_pState->players[slot];
	const char *authId = GETPLAYERAUTHID( player->edict() );
	if ( !authId )
		authId = "";

	if ( strcmp( state.authId, authId ) )
	{
		for ( ServerPlayerQuery *query = m_pState->queries; query; query = query->next )
		{
			if ( query->slot == slot )
				query->database.Cancel();
		}

		state.generation++;
		state.lastAttempt = -1.0f;
		state.keyReady = false;
		UTIL_CopyString( state.authId, authId, sizeof( state.authId ) );
		player->ResetPlayerExtras();
	}

	extrasinfo_s &info = player->m_Extras;
	if ( !*authId || !strcmp( authId, "STEAM_ID_PENDING" ) || !strcmp( authId, "VALVE_ID_PENDING" ) )
	{
		UTIL_CopyString( info.szAuthId, "VALVE_ID_PENDING", sizeof( info.szAuthId ) );
		UTIL_CopyString( info.szName, "Player", sizeof( info.szName ) );
		player->m_flNextPlayerExtrasRefresh = gpGlobals->time + EXTRAS_AUTH_RETRY_TIME;
		return EXTRAS_INIT;
	}

	const bool refresh = player->m_flNextPlayerExtrasRefresh >= 0.0f && gpGlobals->time >= player->m_flNextPlayerExtrasRefresh;
	if ( info.iLevel != EXTRAS_INIT && !force && !refresh )
		return info.iLevel;

	const bool lan = CVAR_GET_FLOAT( "sv_lan" ) != 0.0f || !strcmp( authId, "4294967295" )
	                 || !strcmp( authId, "VALVE_ID_LAN" ) || !strcmp( authId, "STEAM_ID_LAN" )
	                 || !strcmp( authId, "VALVE_ID_LOOPBACK" ) || !strcmp( authId, "STEAM_ID_LOOPBACK" );

	if ( lan )
	{
		extrasinfo_s local = { 0 };
		UTIL_CopyString( local.szAuthId, "VALVE_ID_LAN", sizeof( local.szAuthId ) );
		UTIL_CopyString( local.szName, "LAN player", sizeof( local.szName ) );
		local.iLevel = EXTRAS_GOLD_UZI;
		local.flLastQuery = -1.0f;
		m_pState->ApplyExtras( slot, local );
		return info.iLevel;
	}

	if ( info.iLevel == EXTRAS_INIT || force )
	{
		const float lastQuery = info.flLastQuery;
		player->ResetPlayerExtras();
		const extrasinfo_s *local = m_pState->local.Find( authId );

		if ( local )
			m_pState->ApplyExtras( slot, *local );

		if ( info.iLevel == EXTRAS_INIT )
		{
			UTIL_CopyString( info.szAuthId, "VALVE_ID_PENDING", sizeof( info.szAuthId ) );
			UTIL_CopyString( info.szName, "Player", sizeof( info.szName ) );
			info.iLevel = EXTRAS_NONE;
			info.flLastQuery = lastQuery;
			player->m_flNextPlayerExtrasRefresh = gpGlobals->time + RANDOM_FLOAT( EXTRAS_QUERY_COOLDOWN, EXTRAS_QUERY_RETRY_MAX );
		}
	}
	else
	{
		// Keep the current result available while the refresh is in flight.
		player->m_flNextPlayerExtrasRefresh = gpGlobals->time + RANDOM_FLOAT( EXTRAS_REFRESH_MIN_TIME, EXTRAS_REFRESH_MAX_TIME );
	}

	if ( m_pState->curlReady && !( player->pev->flags & FL_FAKECLIENT )
	     && CVAR_GET_FLOAT( "sv_disable_online_api" ) == 0.0f && !m_pState->HasQuery( slot )
	     && ( state.lastAttempt < 0.0f || state.lastAttempt + EXTRAS_QUERY_COOLDOWN <= gpGlobals->time ) )
	{
		if ( !m_pState->ipAddress[0] )
		{
			const char *ip = GetIpAddr();

			UTIL_CopyString( m_pState->ipAddress, ip ? ip : "NULL", sizeof( m_pState->ipAddress ) );
		}

		ServerPlayerQuery *query = new ServerPlayerQuery( authId, m_pState->ipAddress, gpGlobals->time );

		query->slot = slot;
		query->generation = state.generation;
		query->serial = state.serial;
		query->userId = state.userId;
		state.lastAttempt = gpGlobals->time;

		if ( query->database.Start() )
		{
			query->next = m_pState->queries;
			m_pState->queries = query;
		}
		else
		{
			ALERT( at_error, "CPlayerDatabase: Unable to start lookup thread.\n" );
			delete query;
		}
	}

	return info.iLevel;
}

const extrasinfo_s *CServer::GetPlayerExtras( const CBasePlayer *player ) const
{
	const unsigned int slot = PlayerSlotIndex( player );

	return player && m_pState->Player( slot ) == player ? &player->m_Extras : NULL;
}

void CServer::UpdateClientData( CBasePlayer *player, HUDUpdate hud )
{
	const unsigned int slot = PlayerSlotIndex( player );

	if ( !player || m_pState->Player( slot ) != player )
		return;

	ServerPlayerData &state = m_pState->players[slot];

	if ( hud == HUDUpdate::Reset || ( player->m_flNextPlayerExtrasRefresh >= 0.0f && gpGlobals->time >= player->m_flNextPlayerExtrasRefresh ) )
		UpdatePlayerExtras( player, false );

	// Multiplayer InitHUD already interleaved Extras with the score and spectator messages.
	const bool bot = ( player->pev->flags & FL_FAKECLIENT ) != 0;
	const bool sendSnapshot = !bot && ( hud == HUDUpdate::Reset || ( !state.keyReady && hud == HUDUpdate::Regular ) );
	if ( sendSnapshot )
	{
		m_pState->SendIdentity( slot );
		if ( !state.keyReady )
			return;

		for ( unsigned int i = 1; i < SERVER_PLAYER_SLOTS; i++ )
			m_pState->SendExtras( i, slot );
	}

	if ( player->m_bPlayerExtrasDirty && ( bot || m_pState->CacheExtras( slot, player ) ) )
	{
		// HUD initialization and resets already sent the current Uzi state.
		if ( !bot && hud == HUDUpdate::Regular )
			player->SendGildedUzis();

		for ( unsigned int i = 1; i < SERVER_PLAYER_SLOTS; i++ )
		{
			if ( i != slot || ( !sendSnapshot && hud == HUDUpdate::Regular ) )
				m_pState->SendExtras( slot, i );
		}

		player->m_bPlayerExtrasDirty = false;
	}
}

void CServer::Think()
{
	if ( m_flRestartTime != 0 && gpGlobals->time > m_flRestartTime + 5 )
	{
		CHANGE_LEVEL( (char *) STRING( gpGlobals->mapname ), NULL );
		return;
	}

	m_pState->votes.Think();
	m_pState->FinishQueries();
}

CVoteManager &CServer::GetVoteManager()
{
	return m_pState->votes;
}

unsigned int CServer::GetPlayerCount() const
{
	return m_pState->playerCount;
}

unsigned int CServer::GetReservedSlots() const
{
	return m_pState->reservedSlots;
}

void CServer::SetReservedSlots( unsigned int slots )
{
	unsigned int maximum = (unsigned int) gpGlobals->maxClients;

	if ( slots > maximum )
		slots = maximum;

	m_pState->reservedSlots = slots;

	unsigned int remaining = maximum - slots;

	// This converts an unsigned -1 when every slot is reserved
	CVAR_SET_FLOAT( "sv_visiblemaxplayers", (float) ( remaining ? remaining : ~0u ) );
}

bool CServer::ClientCommand( CBasePlayer *player, const char *command )
{
	return m_pState->votes.ClientCommand( player, command );
}

void CServer::KillPlayer( CBasePlayer *player, float respawnDelay )
{
	if ( !player )
		return;

	player->m_flRespawnDelayTime = respawnDelay < 0.0f ? mp_votekill_respawndelay.value : respawnDelay;

	float damage = V_max( 65535.0f, player->pev->health + 1.0f );
	entvars_t *inflictor = VARS( INDEXENT( 0 ) );
	entvars_t *attacker = VARS( INDEXENT( 0 ) );

	player->TakeDamage( attacker, inflictor, damage, DMG_ALWAYSGIB );

	if ( !player->IsAlive() )
	{
		player->Killed( VARS( INDEXENT( 0 ) ), GIB_ALWAYS );
		player->m_afPhysicsFlags &= ~PFLAG_OBSERVER;
	}
}

bool CServer::KickPlayer( CBasePlayer *player, const char *authId, float minutes )
{
	return KickBanPlayer( player, authId, minutes == -1.0f ? mp_kickbantime.value : ( 0.0f > minutes ? 0.0f : minutes ) );
}

bool CServer::BanPlayer( CBasePlayer *player, const char *authId, float minutes )
{
	return KickBanPlayer( player, authId, minutes == -1.0f ? mp_bantime.value : ( 0.0f > minutes ? 0.0f : minutes ) );
}

bool CServer::ApplyVoteBan( CBasePlayer *player, const char *authId, float minutes )
{
	return KickBanPlayer( player, authId, minutes, true );
}

bool CServer::KickBanPlayer( CBasePlayer *player, const char *authId, float minutes, bool fromVote )
{
	if ( !authId || !*authId )
	{
		if ( !UTIL_IsPlayerConnected( player ) )
			return false;

		authId = GETPLAYERAUTHID( player->edict() );

		if ( !authId || !*authId )
			return false;
	}

	// Track the duration sent to banid. A value rounded to 0.0 means a permanent ban.
	char duration[64];
	UTIL_FormatString( duration, sizeof( duration ), "%0.1f", minutes );
	if ( !AddPlayerBan( authId, (float)atof( duration ) * 60.0f, fromVote ) )
		return false;

	if ( UTIL_IsPlayerConnected( player ) )
		SERVER_COMMAND( UTIL_VarArgs( "kick \"#%d\"\n", GETPLAYERUSERID( player->edict() ) ) );

	SERVER_COMMAND( UTIL_VarArgs( "banid %s %s\n", duration, authId ) );
	UTIL_ClientPrintAll( HUD_PRINTNOTIFY, UTIL_VarArgs( "banid %s %s\n", duration, authId ) );
	return true;
}
