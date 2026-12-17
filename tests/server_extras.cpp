// Standalone Linux test. Use the server's compile flags and link against server.so.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "CServer.h"
#include "CServerCrypto.h"
#include "user_messages.h"
#include <cassert>
#include <cstring>
#include <string>

static const int OWNER = 1;
static const int PEER = 2;
static edict_t clients[PEER + 1];
static int received[PEER + 1];
static std::string hostname;
static std::string sentName;
static int message;

static void IgnoreAlert( ALERT_TYPE, char *, ... )
{
}

static void InitEngine()
{
	g_engfuncs.pfnAlertMessage = IgnoreAlert;
	g_engfuncs.pfnIndexOfEdict = []( const edict_t *ed ) { return int( ed - clients ); };
	g_engfuncs.pfnEntOffsetOfPEntity = g_engfuncs.pfnIndexOfEdict;
	g_engfuncs.pfnPEntityOfEntIndex = []( int slot ) { return &clients[slot]; };
	g_engfuncs.pfnGetPlayerUserId = []( edict_t *ed ) { return int( ed - clients ); };
	g_engfuncs.pfnGetPlayerAuthId = []( edict_t * ) { return "VALVE_ID_LAN"; };
	g_engfuncs.pfnRandomFloat = []( float low, float ) { return low; };
	g_engfuncs.pfnCVarGetFloat = []( const char *name ) {
		return !strcmp( name, "sv_disable_online_api" ) ? 1.0f : 0.0f;
	};
	g_engfuncs.pfnCVarGetString = []( const char *name ) {
		return !strcmp( name, "hostname" ) ? hostname.c_str() : "";
	};
	gmsgServerName = 1;
	gmsgClExtrasInfo = 2;
	g_engfuncs.pfnMessageBegin = []( int, int type, const float *, edict_t *ed ) {
		message = type;
		if ( type == gmsgClExtrasInfo )
			++received[ed - clients];
	};
	g_engfuncs.pfnWriteByte = []( int ) {};
	g_engfuncs.pfnWriteLong = []( int ) {};
	g_engfuncs.pfnWriteString = []( const char *text ) {
		if ( message == gmsgServerName )
			sentName = text;
	};
	g_engfuncs.pfnMessageEnd = []() {};
}

static void Join( CServer &server, CBasePlayer &player, int slot )
{
	edict_t &ed = clients[slot];
	ed.pvPrivateData = &player;
	ed.v.pContainingEntity = &ed;
	player.pev = &ed.v;
	player.m_fConnected = true;
	server.ClientPutInServer( &player );
	server.BeginPlayerHUD( &player );
}

static void CheckHostname( const CBasePlayer &player )
{
	// Derive the client's key from the name that arrived in ServerName.
	const std::string expected = hostname.substr( 0, MAX_SERVERNAME_LENGTH - 1 );
	assert( expected == sentName );
	const std::string input = "1\n" + sentName + "\n1\ntestmap\nVALVE_ID_LAN";
	CServerCrypto crypto;
	unsigned char key[SERVER_CRYPTO_DIGEST_SIZE];
	crypto.Digest( key, (const unsigned char *) input.data(), input.size() );
	CryptoPP::SecByteBlock plain;
	assert( crypto.Decrypt( player.m_EncryptedExtras, plain, key, sizeof( key ) ) );
}

int main()
{
	globalvars_t globals = {};
	globals.maxClients = PEER;
	globals.pStringBase = "\0testmap";
	globals.mapname = 1;
	gpGlobals = &globals;
	InitEngine();
	CServer &server = *CServer::GetInstance();
	CBasePlayer owner{}, peer{};

	hostname.assign( MAX_SERVERNAME_LENGTH - 1, 'a' );
	Join( server, owner, OWNER );
	server.SendPlayerExtras( &owner, &owner );
	server.UpdateClientData( &owner, CServer::HUDUpdate::MultiplayerInit );
	CheckHostname( owner );
	hostname.assign( MAX_SERVERNAME_LENGTH, 'b' );
	server.UpdateClientData( &owner, CServer::HUDUpdate::Reset );
	CheckHostname( owner );

	// A peer joins between losing the owner's identity and recovering it.
	hostname.clear();
	server.UpdateClientData( &owner, CServer::HUDUpdate::Reset );
	assert( !owner.m_EncryptedExtras.encryptedData );
	received[OWNER] = 0;
	hostname = "restored";
	Join( server, peer, PEER );
	server.SendPlayerExtras( &owner, &peer );
	server.SendPlayerExtras( &peer, &peer );
	server.UpdateClientData( &peer, CServer::HUDUpdate::MultiplayerInit );
	assert( 0 == received[OWNER] && 1 == received[PEER] );

	server.UpdateClientData( &owner, CServer::HUDUpdate::Regular );
	CheckHostname( owner );
	assert( 2 == received[OWNER] && 2 == received[PEER] );
	server.UpdateClientData( &owner, CServer::HUDUpdate::Regular );
	server.UpdateClientData( &peer, CServer::HUDUpdate::Regular );
	assert( 2 == received[OWNER] && 2 == received[PEER] );
	server.MapEnd();
	CServer::DestroyInstance();
}
