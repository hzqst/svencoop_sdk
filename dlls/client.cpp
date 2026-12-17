/***
*
*	Copyright (c) 1996-2001, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
// Robin, 4-22-98: Moved set_suicide_frame() here from player.cpp to allow us to 
//				   have one without a hardcoded player.mdl in tf_client.cpp

/*

===== client.cpp ========================================================

  client/server game specific stuff

*/

#include "extdll.h"
#include "SvenVersion.h"
#include "server_commands.h"
#include "server_sound.h"
#include "server_support.h"
#include "ServerDLL.h"
#include "CServer.h"
#include "CNetworkProfiler.h"
#include "CCommand.h"
#include "CConCommandSystem.h"
#include "client_commands.h"
#include "ConCommandDefs.h"
#include "CSurvivalMode.h"
#include "CASHook.h"
#include "CMultiplayGameMgrHelper.h"
#include "CASServerManager.h"
#include "CMap.h"
#include "CHashStringPool.h"
#include "util.h"
#include "cbase.h"
#include "saverestore.h"
#include "player.h"
#include "AdminLevel.h"
#include "observer.h"
#include "portal.h"
#include "env_render_individual.h"
#include "iengineserver.h"
#include "ModelUtils.h"
#include "item_inventory.h"
#include "spectator.h"
#include "client.h"
#include "soundent.h"
#include "osprey.h"
#include "gamerules.h"
#include "game.h"
#include "customentity.h"
#include "weapons.h"
#include "weaponinfo.h"
#include "usercmd.h"
#include "netadr.h"
#include "pm_shared.h"
#include "user_messages.h"
#include "CClassicMode.h"

#include <ctype.h>

extern DLL_GLOBAL ULONG		g_ulModelIndexPlayer;
extern DLL_GLOBAL bool		g_fGameOver;
extern DLL_GLOBAL int		g_iSkillLevel;
extern DLL_GLOBAL ULONG		g_ulFrameCount;

extern void CopyToBodyQue(entvars_t* pev);
extern int giPrecacheGrunt;
extern int gmsgSayText;

extern cvar_t allow_spectators;

extern int g_teamplay;

void LinkUserMessages( void );

/*
 * used by kill command and disconnect command
 * ROBIN: Moved here from player.cpp, to allow multiple player models
 */
void set_suicide_frame(entvars_t* pev)
{       
	if (!FStrEq(STRING(pev->model), "models/player.mdl"))
		return; // allready gibbed

//	pev->frame		= $deatha11;
	pev->solid		= SOLID_NOT;
	pev->movetype	= MOVETYPE_TOSS;
	pev->deadflag	= DEAD_DEAD;
	pev->nextthink	= -1;
}


static void UpdatePlayerCounters( edict_t *pEntity, USE_TYPE useType )
{
	CBaseEntity *counter = NULL;

	while ( ( counter = UTIL_FindEntityByClassname( counter, "game_player_counter" ) ) != NULL )
	{
		if ( counter->pev->message &&
		     ( !pEntity->v.targetname || strcmp( STRING( pEntity->v.targetname ), STRING( counter->pev->message ) ) ) )
			continue;

		counter->Use( NULL, NULL, useType, 0 );
	}
}

static void AnnouncePlayerConnection( edict_t *entity, bool joining )
{
	char message[128];
	const char *name = STRING( entity->v.netname );
	UTIL_FormatString( message, sizeof( message ), joining ? "- %s has joined the game.\n" : "- %s has left the game.\n",
	                   *name ? name : "unconnected" );

	MESSAGE_BEGIN( MSG_BROADCAST, gmsgSayText );
		WRITE_BYTE( ENTINDEX( entity ) );
		WRITE_STRING( message );
	MESSAGE_END();

	UTIL_LogPrintf( joining ? "\"%s\" has entered the game\n" : "\"%s\" disconnected\n", PlayerLog( entity ) );
}

/*
===========
ClientConnect

called when a player connects to a server
============
*/
BOOL ClientConnect( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[ 128 ]  )
{
	unsigned char allowed = (unsigned char) g_pGameRules->ClientConnected( pEntity, pszName, pszAddress, szRejectReason );

	if ( !allowed )
	{
		ALERT( at_console, "Player %s (%s) cannot join server, reason: \"%s\"\n",
		       pszName, pszAddress, szRejectReason );
		return FALSE;
	}

	UpdatePlayerCounters( pEntity, USE_ON );
	return allowed;
}

/*
===========
ClientDisconnect

called when a player disconnects from a server

GLOBALS ASSUMED SET:  g_fGameOver
============
*/
void ClientDisconnect( edict_t *pEntity )
{
	CBasePlayer *player = (CBasePlayer *) CBaseEntity::Instance( pEntity );

	if ( player )
		player->OnDisconnect();

	g_GameMgrHelper.ClearBansforListener( ENTINDEX( pEntity ) );
	g_GameMgrHelper.ClearBansforTalker( ENTINDEX( pEntity ) );

	if (g_fGameOver)
		return;

	CServer::GetInstance()->ClientDisconnected( pEntity );
	g_pGameRules->ClientDisconnected( pEntity );
	g_ClientDisconnectHook.Call( 0, player );
	CSurvivalMode::GetInstance()->ClientDisconnect();
	UpdatePlayerCounters( pEntity, USE_OFF );
	AnnouncePlayerConnection( pEntity, false );

	CSound *pSound;
	pSound = CSoundEnt::SoundPointerForIndex( CSoundEnt::ClientSoundIndex( pEntity ) );
	{
		// since this client isn't around to think anymore, reset their sound. 
		if ( pSound )
		{
			pSound->Reset();
		}
	}

// since the edict doesn't get deleted, fix it so it doesn't interfere.
	pEntity->v.flags = FL_NOTARGET;
	pEntity->v.takedamage = DAMAGE_NO;// don't attract autoaim
	pEntity->v.solid = SOLID_NOT;// nonsolid
	UTIL_SetOrigin ( &pEntity->v, pEntity->v.origin );

	if ( player )
		player->GetObserver()->RemoveDeadBody();
}


// called by ClientKill and DeadThink
void respawn(entvars_t* pev, BOOL fCopyCorpse)
{
	if (gpGlobals->coop || gpGlobals->deathmatch)
	{
		if ( fCopyCorpse )
		{
			// make a copy of the dead body for appearances sake
			CopyToBodyQue(pev);
		}

		// respawn player
		GetClassPtr( (CBasePlayer *)pev)->Spawn( );
	}
	else
	{       // restart the entire server
		SERVER_COMMAND("reload\n");
	}
}

/*
============
ClientKill

Player entered the suicide command

GLOBALS ASSUMED SET:  g_ulModelIndexPlayer
============
*/
void ClientKill( edict_t *pEntity )
{
	CBasePlayer *pl = dynamic_cast<CBasePlayer *>( CBaseEntity::Instance( pEntity ) );

	if ( !pl || pl->IsObserver() || !pl->IsAlive() || !pl->TryStartSuicideCooldown() )
		return;

	constexpr float SUICIDE_OVERKILL = 10.0f;
	entvars_t *pev = &pEntity->v;
	pev->health -= pev->health + SUICIDE_OVERKILL;
	pl->Killed( pev, GIB_NEVER );

//	pev->modelindex = g_ulModelIndexPlayer;
//	pev->frags -= 2;		// extra penalty
//	respawn( pev );
}

static void ResetJoiningPlayerInventory( CBasePlayer *player )
{
	// A joining player can still be non-solid, so normal holder cleanup may have skipped it.
	while ( player->m_pInventory )
	{
		CInventoryItemNode *node = player->m_pInventory;
		player->m_pInventory = node->m_pNext;
		edict_t *entry = node->m_hItem.Get();
		delete node;

		if ( entry && !entry->free )
		{
			CItemInventory *item = dynamic_cast<CItemInventory *>( CBaseEntity::Instance( entry ) );
			if ( item && item->m_hHolder.Get() == player->edict() )
				item->Return( true );
		}
	}

	MESSAGE_BEGIN( MSG_ONE, gmsgInvRemove, NULL, player->edict() );
		WRITE_LONG( 0 );
		WRITE_BYTE( 0 );
	MESSAGE_END();
}

void ClientPutInServer( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBasePlayer *pPlayer = GetClassPtr( (CBasePlayer *) pev );

	pPlayer->SetCustomDecalFrames( -1 );
	pPlayer->m_fConnected = true;
	pPlayer->ResetOverriddenPlayerModel( true, true );

	CServer::GetInstance()->ClientPutInServer( pPlayer );

	if ( g_pGameRules )
		g_pGameRules->ClientPutIntoServer( pPlayer );

	const char *contact = CVAR_GET_STRING( "sv_contact" );
	if ( contact && *contact )
		ClientPrint( pev, HUD_PRINTCONSOLE, "Administrative contact for this server is: %s\n", contact );

	if ( !IS_DEDICATED_SERVER() )
	{
		CBasePlayer *host = (CBasePlayer *) UTIL_PlayerByIndex( 1 );
		if ( host )
		{
			const char *authId = GETPLAYERAUTHID( host->edict() );
			ClientPrint( pev, HUD_PRINTCONSOLE, "Host player for this game is: \"%s\" <%s>\n",
			             STRING( host->pev->netname ), authId ? authId : "" );
		}
	}

	pPlayer->m_iAdminLevel = ADMIN_INIT;
	pPlayer->m_iHideAdmin = 0;
	pPlayer->m_iHideXtra = 0;
	pPlayer->m_iWeaponAutoSwitch = 1;
	ResetJoiningPlayerInventory( pPlayer );

	MESSAGE_BEGIN( MSG_ALL, gmsgSpectator );
		WRITE_BYTE( pPlayer->entindex() );
		WRITE_BYTE( 0 );
	MESSAGE_END();

	pPlayer->ResetEffects();
	pPlayer->ApplyEffects();
	AnnouncePlayerConnection( pEntity, true );

	if ( pPlayer->CanSpawn() )
		pPlayer->Spawn();
	else
	{
		CObserver *observer = pPlayer->GetObserver();
		CBaseEntity *point = observer->FindObserverStartPoint();

		if ( observer->CanUseObserver() )
		{
			// Spawn hooks can remove the selected start point.
			CEntityHandle<CBaseEntity> startPoint;
			startPoint = point;
			pPlayer->Spawn();
			entvars_t *start = startPoint ? startPoint->pev : pev;
			observer->StartObserver( start->origin, start->angles, false );
		}
		else
			pPlayer->SpawnDead( point );
	}

	pev->effects |= EF_NOINTERP;
	g_ClientPutInServerHook.Call( 0, pPlayer );
	CSurvivalMode::GetInstance()->ClientPutInServer();
	pPlayer->m_flLastClientPutInServerTime = gpGlobals->time;
}

#include "voice_gamemgr.h"
extern CVoiceGameMgr g_VoiceGameMgr;



#if defined( _MSC_VER ) || defined( WIN32 )
typedef wchar_t	uchar16;
typedef unsigned int uchar32;
#else
typedef unsigned short uchar16;
typedef wchar_t uchar32;
#endif

//-----------------------------------------------------------------------------
// Purpose: determine if a uchar32 represents a valid Unicode code point
//-----------------------------------------------------------------------------
bool Q_IsValidUChar32( uchar32 uVal )
{
	// Values > 0x10FFFF are explicitly invalid; ditto for UTF-16 surrogate halves,
	// values ending in FFFE or FFFF, or values in the 0x00FDD0-0x00FDEF reserved range
	return ( uVal < 0x110000u ) && ( (uVal - 0x00D800u) > 0x7FFu ) && ( (uVal & 0xFFFFu) < 0xFFFEu ) && ( ( uVal - 0x00FDD0u ) > 0x1Fu );
}


// Decode one character from a UTF-8 encoded string. Treats 6-byte CESU-8 sequences
// as a single character, as if they were a correctly-encoded 4-byte UTF-8 sequence.
int Q_UTF8ToUChar32( const char *pUTF8_, uchar32 &uValueOut, bool &bErrorOut )
{
	const uint8 *pUTF8 = (const uint8 *)pUTF8_;
	
	int nBytes = 1;
	uint32 uValue = pUTF8[0];
	uint32 uMinValue = 0;
	
	// 0....... single byte
	if ( uValue < 0x80 )
		goto decodeFinishedNoCheck;
	
	// Expecting at least a two-byte sequence with 0xC0 <= first <= 0xF7 (110...... and 11110...)
	if ( (uValue - 0xC0u) > 0x37u || ( pUTF8[1] & 0xC0 ) != 0x80 )
		goto decodeError;
	
	uValue = (uValue << 6) - (0xC0 << 6) + pUTF8[1] - 0x80;
	nBytes = 2;
	uMinValue = 0x80;
	
	// 110..... two-byte lead byte
	if ( !( uValue & (0x20 << 6) ) )
		goto decodeFinished;
	
	// Expecting at least a three-byte sequence
	if ( ( pUTF8[2] & 0xC0 ) != 0x80 )
		goto decodeError;
	
	uValue = (uValue << 6) - (0x20 << 12) + pUTF8[2] - 0x80;
	nBytes = 3;
	uMinValue = 0x800;
	
	// 1110.... three-byte lead byte
	if ( !( uValue & (0x10 << 12) ) )
		goto decodeFinishedMaybeCESU8;
	
	// Expecting a four-byte sequence, longest permissible in UTF-8
	if ( ( pUTF8[3] & 0xC0 ) != 0x80 )
		goto decodeError;
	
	uValue = (uValue << 6) - (0x10 << 18) + pUTF8[3] - 0x80;
	nBytes = 4;
	uMinValue = 0x10000;
	
	// 11110... four-byte lead byte. fall through to finished.
	
decodeFinished:
	if ( uValue >= uMinValue && Q_IsValidUChar32( uValue ) )
	{
decodeFinishedNoCheck:
	uValueOut = uValue;
	bErrorOut = false;
	return nBytes;
	}
decodeError:
	uValueOut = '?';
	bErrorOut = true;
	return nBytes;
	
decodeFinishedMaybeCESU8:
	// Do we have a full UTF-16 surrogate pair that's been UTF-8 encoded afterwards?
	// That is, do we have 0xD800-0xDBFF followed by 0xDC00-0xDFFF? If so, decode it all.
	if ( ( uValue - 0xD800u ) < 0x400u && pUTF8[3] == 0xED && (uint8)( pUTF8[4] - 0xB0 ) < 0x10 && ( pUTF8[5] & 0xC0 ) == 0x80 )
	{
		uValue = 0x10000 + ( ( uValue - 0xD800u ) << 10 ) + ( (uint8)( pUTF8[4] - 0xB0 ) << 6 ) + pUTF8[5] - 0x80;
		nBytes = 6;
		uMinValue = 0x10000;
	}
	goto decodeFinished;
}



//-----------------------------------------------------------------------------
// Purpose: Returns true if UTF-8 string contains invalid sequences.
//-----------------------------------------------------------------------------
bool Q_UnicodeValidate( const char *pUTF8 )
{
	bool bError = false;
	while ( *pUTF8 )
	{
		uchar32 uVal;
		// Our UTF-8 decoder silently fixes up 6-byte CESU-8 (improperly re-encoded UTF-16) sequences.
		// However, these are technically not valid UTF-8. So if we eat 6 bytes at once, it's an error.
		int nCharSize = Q_UTF8ToUChar32( pUTF8, uVal, bError );
		if ( bError || nCharSize == 6 )
			return false;
		pUTF8 += nCharSize;
	}
	return true;
}


/*
===========
ClientCommand
called each time a player uses a "cmd" command
============
*/
// Use CMD_ARGV,  CMD_ARGV, and CMD_ARGC to get pointers the character string command.
void ClientCommand( edict_t *pEntity )
{
	const char *pcmd = CMD_ARGV(0);
	const char *pstr;

	// Is the client spawned yet?
	if ( !pEntity->pvPrivateData )
		return;

	entvars_t *pev = &pEntity->v;
	bool logCommand = true;

	if ( !stricmp(pcmd, "say" ) )
	{
		Host_Say( pEntity, 0 );
	}
	else if ( !stricmp(pcmd, "say_team" ) )
	{
		Host_Say( pEntity, 1 );
	}
	else if ( FStrEq(pcmd, "fullupdate" ) )
	{
		GetClassPtr((CBasePlayer *)pev)->ForceClientDllUpdate(); 
	}
	else if ( PerformPlayerCommands( GetClassPtr((CBasePlayer *)pev), pcmd, logCommand ) )
	{
	}

	else if ( FStrEq(pcmd, "drop" ) )
	{
		CBasePlayer *pPlayer = GetClassPtr((CBasePlayer *)pev);

		if ( !pPlayer->IsAlive() )
			return;

		const char *itemName = CMD_ARGV( 1 );

		if ( !*itemName && pPlayer->m_pActiveItem )
			itemName = STRING( pPlayer->m_pActiveItem->pev->classname );

		if ( gpGlobals->time > pPlayer->m_flNextClientCommandTime )
		{
			if ( pPlayer->m_iEffectBlockWeapons > 0 && Inventory_Count( pPlayer ) > 0 )
				Inventory_RemoveAllFromHolder( pPlayer, true, true, false );
			else
				pPlayer->DropPlayerItem((char *) itemName );

			pPlayer->m_flNextClientCommandTime = (float) ( (double) gpGlobals->time + 0.5 );
		}
	}
	else if ( FStrEq(pcmd, "dropammo" ) || FStrEq( pcmd, "dropsecammo" ) )
	{
		CBasePlayer *pPlayer = GetClassPtr((CBasePlayer *)pev);

		if ( !pPlayer->IsAlive() )
			return;

		// the drop makes an entity, so keep clear of the limit
		if ( gpGlobals->time > pPlayer->m_flNextClientCommandTime && NUMBER_OF_ENTITIES() < gpGlobals->maxEntities - 100 )
		{
			pPlayer->DropPlayerAmmo( CMD_ARGV(1), true, FStrEq( pcmd, "dropsecammo" ) != 0 );
			pPlayer->m_flNextClientCommandTime = (float) ( (double) gpGlobals->time + 0.5 );
		}
	}
	else if ( FStrEq(pcmd, "use" ) )
	{
		GetClassPtr((CBasePlayer *)pev)->SelectItem((char *)CMD_ARGV(1));
	}
	else if (((pstr = strstr(pcmd, "weapon_")) != NULL)  && (pstr == pcmd))
	{
		GetClassPtr((CBasePlayer *)pev)->SelectItem(pcmd);
	}
	else if (FStrEq(pcmd, "spectate" ) )	// clients wants to become a spectator
	{
			// always allow proxies to become a spectator
		if ( (pev->flags & FL_PROXY) || allow_spectators.value  )
		{
			CBasePlayer * pPlayer = GetClassPtr((CBasePlayer *)pev);

			EntityHandle<CBaseEntity> spawnPoint = g_pGameRules->GetPlayerSpawnSpot( pPlayer );

			if ( spawnPoint )
				pPlayer->StartObserver( pev->origin, ( (CBaseEntity *) spawnPoint )->pev->angles);

			// notify other clients of player switching to spectator mode
			UTIL_ClientPrintAll( HUD_PRINTNOTIFY, "%s\n", UTIL_VarArgs( "%s switched to spectator mode",
			 	( pev->netname && STRING(pev->netname)[0] != 0 ) ? STRING(pev->netname) : "unconnected" ) );
		}
		else
			ClientPrint( pev, HUD_PRINTCONSOLE, "Spectator mode is disabled.\n" );
			
	}	
	else if ( FStrEq( pcmd, "specmode" )  )	// new spectator mode
	{
		CBasePlayer * pPlayer = GetClassPtr((CBasePlayer *)pev);

		if ( pPlayer->IsObserver() )
			pPlayer->Observer_SetMode( atoi( CMD_ARGV(1) ) );
	}
	else if ( FStrEq(pcmd, "closemenus" ) )
	{
		// just ignore it
	}
	else if ( FStrEq( pcmd, "follownext" )  )	// follow next player
	{
		CBasePlayer * pPlayer = GetClassPtr((CBasePlayer *)pev);

		if ( pPlayer->IsObserver() )
			pPlayer->Observer_FindNextPlayer( atoi( CMD_ARGV(1) )?true:false );
	}
	else if ( !stricmp( pcmd, "create" ) )
	{
		CBasePlayer *player = GetClassPtr( (CBasePlayer *) pev );

		if ( !CheatsAllowed( player, "Create", false, false ) )
			return;

		if ( CMD_ARGC() <= 1 || !strcmp( CMD_ARGV( 1 ), "?" ) )
		{
			ALERT( at_console, "Usage: create classname [hostile|ally (0|1)] [scale (0.0001 - 10000)]\n" );
			return;
		}

		CBaseEntity *entity = ClientCreateEntityByClassname( player, CMD_ARGV( 1 ),
		                                                     atoi( CMD_ARGV( 2 ) ) > 0, (float) atof( CMD_ARGV( 3 ) ) );

		if ( entity )
			DispatchSpawn( entity->edict() );
	}
	else if ( !stricmp( pcmd, "create_grunt" ) )
	{
		CBasePlayer *player = GetClassPtr( (CBasePlayer *) pev );

		if ( !CheatsAllowed( player, "Create Grunt", false, false ) )
			return;

		if ( !strcmp( CMD_ARGV( 1 ), "?" ) )
		{
			ALERT( at_console,
			       "Usage: create_grunt [hostile|ally (0|1)] [scale (0.0001 - 10000)] [weapons (64 - default)]\n" );
			return;
		}

		CBaseEntity *entity = ClientCreateEntityByClassname( player, "monster_human_grunt",
		                                                     atoi( CMD_ARGV( 1 ) ) > 0, (float) atof( CMD_ARGV( 2 ) ) );

		if ( entity )
		{
			if ( CMD_ARGC() > 3 )
				entity->pev->weapons = atoi( CMD_ARGV( 3 ) );
			else
				entity->pev->weapons = 64;

			DispatchSpawn( entity->edict() );
		}
	}
	else if ( PerformDebugCommands( GetClassPtr( (CBasePlayer *) pev ) ) )
	{
		logCommand = false;
	}
	else if ( CServer::GetInstance()->ClientCommand( GetClassPtr( (CBasePlayer *) pev ), pcmd ) )
	{
		logCommand = false;
	}
	else if ( g_pGameRules->ClientCommand( GetClassPtr((CBasePlayer *)pev), pcmd ) )
	{
		// MenuSelect returns true only if the command is properly handled,  so don't print a warning
		logCommand = false;
	}
	else
	{
		CCommand arguments;

		if ( CConCommandSystem::GetInstance()->Execute( arguments, GetClassPtr( (CBasePlayer *) pev ), false ) != 0 )
		{
			logCommand = false;

			// tell the user they entered an unknown command
			char command[128];

			// check the length of the command (prevents crash)
			// max total length is 192 ...and we're adding a string below ("Unknown command: %s\n")
			strncpy( command, pcmd, 127 );
			command[127] = '\0';

			// tell the user they entered an unknown command
			ClientPrint( &pEntity->v, HUD_PRINTCONSOLE, "%s\n", UTIL_VarArgs( "Unknown command: %s\n", command ) );
		}
	}

	if ( logCommand )
		LogClientCommand( GetClassPtr( (CBasePlayer *) pev ), pcmd );
}


/*
========================
ClientUserInfoChanged

called after the player changes
userinfo - gives dll a chance to modify it before
it gets sent into the rest of the engine.
========================
*/
void ClientUserInfoChanged( edict_t *pEntity, char *infobuffer )
{
	// Is the client spawned yet?
	if ( !pEntity->pvPrivateData )
		return;

	// msg everyone if someone changes their name,  and it isn't the first time (changing no name to current name)
	if ( pEntity->v.netname && STRING(pEntity->v.netname)[0] != 0 && !FStrEq( STRING(pEntity->v.netname), g_engfuncs.pfnInfoKeyValue( infobuffer, "name" )) )
	{
		char sName[256];
		char *pName = g_engfuncs.pfnInfoKeyValue( infobuffer, "name" );
		strncpy( sName, pName, sizeof(sName) - 1 );
		sName[ sizeof(sName) - 1 ] = '\0';

		// First parse the name and remove any %'s
		for ( char *pApersand = sName; pApersand != NULL && *pApersand != 0; pApersand++ )
		{
			// Replace it with a space
			if ( *pApersand == '%' )
				*pApersand = ' ';
		}

		// Set the name
		g_engfuncs.pfnSetClientKeyValue( ENTINDEX(pEntity), infobuffer, "name", sName );

		if (gpGlobals->maxClients > 1)
		{
			char text[256];
			sprintf( text, "* %s changed name to %s\n", STRING(pEntity->v.netname), g_engfuncs.pfnInfoKeyValue( infobuffer, "name" ) );
			( *g_engfuncs.pfnMessageBegin )( MSG_ALL, gmsgSayText, NULL, NULL );
				WRITE_BYTE( ENTINDEX(pEntity) );
				WRITE_STRING( text );
			MESSAGE_END();
		}

		// team match?
		if ( g_teamplay )
		{
			UTIL_LogPrintf( "\"%s<%i><%s><%s>\" changed name to \"%s\"\n", 
				STRING( pEntity->v.netname ), 
				GETPLAYERUSERID( pEntity ), 
				GETPLAYERAUTHID( pEntity ),
				g_engfuncs.pfnInfoKeyValue( infobuffer, "model" ), 
				g_engfuncs.pfnInfoKeyValue( infobuffer, "name" ) );
		}
		else
		{
			UTIL_LogPrintf( "\"%s<%i><%s><%i>\" changed name to \"%s\"\n", 
				STRING( pEntity->v.netname ), 
				GETPLAYERUSERID( pEntity ), 
				GETPLAYERAUTHID( pEntity ),
				GETPLAYERUSERID( pEntity ), 
				g_engfuncs.pfnInfoKeyValue( infobuffer, "name" ) );
		}
	}

	CBasePlayer *player = (CBasePlayer *) pEntity->pvPrivateData;

	g_pGameRules->ClientUserInfoChanged( player, infobuffer );
}

int DispatchShouldCollide( edict_t *touched, edict_t *other )
{
	if ( !g_pGameRules )
		return 1;

	return g_pGameRules->ShouldCollide( touched, other );
}

bool g_bServerActive = false;
static bool g_bMapStartCalled;

void OnMapChange( void )
{
	CASServerManager::GetInstance()->OnMapEnd( g_szChangeLevelName );
	CServer::GetInstance()->MapEnd();
	CMap::DestroyInstance();
	g_StringPool.Clear();

	g_GameMgrHelper.ClearBans();
}

void ServerDeactivate( void )
{
	// It's possible that the engine will call this function more times than is necessary
	//  Therefore, only run it one time for each call to ServerActivate 
	if ( !g_bServerActive )
	{
		return;
	}

	g_GameMgrHelper.ClearBans();

	g_bServerActive = false;

	RemoveTemporaryVoteBans();
	delete g_pGameRules;
	g_pGameRules = NULL;
	g_fGameOver = TRUE;

	OnMapChange();

	UTIL_CopyString( g_szChangeLevelName, "", sizeof( g_szChangeLevelName ) );
}

void ServerActivate( edict_t *pEdictList, int edictCount, int clientMax )
{
	int				i;
	CBaseEntity		*pClass;

	// Every call to ServerActivate should be matched by a call to ServerDeactivate
	g_bMapStartCalled = false;
	CNetworkProfiler::GetInstance()->Reset();
	g_bServerActive = true;

	UTIL_CopyString( g_szChangeLevelName, "", sizeof( g_szChangeLevelName ) );

	// Clients have not been initialized yet
	for ( i = 0; i < edictCount; i++ )
	{
		if ( pEdictList[i].free )
			continue;
		
		// Clients aren't necessarily initialized until ClientPutInServer()
		if ( i < clientMax || !pEdictList[i].pvPrivateData )
			continue;

		pClass = CBaseEntity::Instance( &pEdictList[i] );
		// Activate this entity if it's got a class & isn't dormant
		if ( pClass && !(pClass->pev->flags & FL_DORMANT) )
		{
			pClass->Activate();
		}
		else
		{
			ALERT( at_console, "Can't instance %s\n", STRING(pEdictList[i].v.classname) );
		}
	}

	// Link user messages here to make sure first client can get them...
	LinkUserMessages();

	( *g_engfuncs.pfnMessageBegin )( MSG_INIT, gmsgClassicMode, NULL, NULL );
		WRITE_BYTE( CClassicMode::GetInstance()->IsEnabled() );
	MESSAGE_END();

	CServer_SoundEngine::GetSoundEngine()->WriteSoundList(false);

	GlobalOspreyInitialize();

	CASServerManager::GetInstance()->MapActivate();
}


/*
================
PlayerPreThink

Called every frame before physics are run
================
*/
void PlayerPreThink( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBasePlayer *pPlayer = (CBasePlayer *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->PreThink( );
}

/*
================
PlayerPostThink

Called every frame after physics are run
================
*/
void PlayerPostThink( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBasePlayer *pPlayer = (CBasePlayer *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->PostThink( );
}



void ParmsNewLevel( void )
{
}


void ParmsChangeLevel( void )
{
	// retrieve the pointer to the save data
	SAVERESTOREDATA *pSaveData = (SAVERESTOREDATA *)gpGlobals->pSaveData;

	if ( pSaveData )
		pSaveData->connectionCount = BuildChangeList( pSaveData->levelList, MAX_LEVEL_CONNECTIONS );
}


//
// GLOBALS ASSUMED SET:  g_ulFrameCount
//
void StartFrame( void )
{
	CServer::GetInstance()->Think();

	if ( g_pGameRules )
		g_pGameRules->Think();

	if ( g_fGameOver )
		return;

	CASServerManager *scripts = CASServerManager::GetInstance();

	if ( !g_bMapStartCalled && gpGlobals->time >= 1.1f )
	{
		g_bMapStartCalled = true;
		scripts->MapStart();
	}

	if ( scripts->IsScriptLifecycleEntered() )
		scripts->Think();

	gpGlobals->teamplay = teamplay.value;
	g_ulFrameCount++;
}


void ClientPrecache( void )
{
	CServer_SoundEngine *sound = CServer_SoundEngine::GetSoundEngine();

	sound->PrecacheSound("player/sprayer.wav");

	sound->PrecacheSound("player/pl_fallpain3.wav");

	sound->PrecacheSound("player/pain3.wav");

	sound->PrecacheSound("misc/talk.wav");

	sound->PrecacheSound("common/npc_step1.wav");
	sound->PrecacheSound("common/npc_step2.wav");
	sound->PrecacheSound("common/npc_step3.wav");
	sound->PrecacheSound("common/npc_step4.wav");

	sound->PrecacheSound("items/ammopickup2.wav");

	sound->PrecacheSound("player/pl_step1.wav");
	sound->PrecacheSound("player/pl_step2.wav");
	sound->PrecacheSound("player/pl_step3.wav");
	sound->PrecacheSound("player/pl_step4.wav");
	sound->PrecacheSound("player/pl_step5.wav");
	sound->PrecacheSound("player/pl_step6.wav");
	sound->PrecacheSound("player/pl_step7.wav");
	sound->PrecacheSound("player/pl_step8.wav");

	sound->PrecacheSound("player/pl_metal1.wav");
	sound->PrecacheSound("player/pl_metal2.wav");
	sound->PrecacheSound("player/pl_metal3.wav");
	sound->PrecacheSound("player/pl_metal4.wav");

	sound->PrecacheSound("player/pl_dirt1.wav");
	sound->PrecacheSound("player/pl_dirt2.wav");
	sound->PrecacheSound("player/pl_dirt3.wav");
	sound->PrecacheSound("player/pl_dirt4.wav");
	sound->PrecacheSound("player/pl_dirt5.wav");
	sound->PrecacheSound("player/pl_dirt6.wav");
	sound->PrecacheSound("player/pl_dirt7.wav");
	sound->PrecacheSound("player/pl_dirt8.wav");

	sound->PrecacheSound("player/pl_duct1.wav");
	sound->PrecacheSound("player/pl_duct2.wav");
	sound->PrecacheSound("player/pl_duct3.wav");
	sound->PrecacheSound("player/pl_duct4.wav");

	sound->PrecacheSound("player/pl_grate1.wav");
	sound->PrecacheSound("player/pl_grate2.wav");
	sound->PrecacheSound("player/pl_grate3.wav");
	sound->PrecacheSound("player/pl_grate4.wav");

	sound->PrecacheSound("player/pl_slosh1.wav");
	sound->PrecacheSound("player/pl_slosh2.wav");
	sound->PrecacheSound("player/pl_slosh3.wav");
	sound->PrecacheSound("player/pl_slosh4.wav");

	sound->PrecacheSound("player/pl_tile1.wav");
	sound->PrecacheSound("player/pl_tile2.wav");
	sound->PrecacheSound("player/pl_tile3.wav");
	sound->PrecacheSound("player/pl_tile4.wav");
	sound->PrecacheSound("player/pl_tile5.wav");

	sound->PrecacheSound("player/pl_swim1.wav");
	sound->PrecacheSound("player/pl_swim2.wav");
	sound->PrecacheSound("player/pl_swim3.wav");
	sound->PrecacheSound("player/pl_swim4.wav");

	sound->PrecacheSound("player/pl_ladder1.wav");
	sound->PrecacheSound("player/pl_ladder2.wav");
	sound->PrecacheSound("player/pl_ladder3.wav");
	sound->PrecacheSound("player/pl_ladder4.wav");

	sound->PrecacheSound("player/pl_wood1.wav");
	sound->PrecacheSound("player/pl_wood2.wav");
	sound->PrecacheSound("player/pl_wood3.wav");
	sound->PrecacheSound("player/pl_wood4.wav");

	sound->PrecacheSound("player/pl_organic1.wav");
	sound->PrecacheSound("player/pl_organic2.wav");
	sound->PrecacheSound("player/pl_organic3.wav");
	sound->PrecacheSound("player/pl_organic4.wav");

	sound->PrecacheSound("player/pl_snow1.wav");
	sound->PrecacheSound("player/pl_snow2.wav");
	sound->PrecacheSound("player/pl_snow3.wav");
	sound->PrecacheSound("player/pl_snow4.wav");
	sound->PrecacheSound("player/pl_snow5.wav");
	sound->PrecacheSound("player/pl_snow6.wav");
	sound->PrecacheSound("player/pl_snow7.wav");
	sound->PrecacheSound("player/pl_snow8.wav");

	g_engfuncs.pfnPrecacheSound("player/pl_wade1.wav");
	g_engfuncs.pfnPrecacheSound("player/pl_wade2.wav");
	g_engfuncs.pfnPrecacheSound("player/pl_wade3.wav");
	g_engfuncs.pfnPrecacheSound("player/pl_wade4.wav");
	sound->PrecacheSound("player/pl_wade1.wav");
	sound->PrecacheSound("player/pl_wade2.wav");
	sound->PrecacheSound("player/pl_wade3.wav");
	sound->PrecacheSound("player/pl_wade4.wav");

	sound->PrecacheSound("debris/wood1.wav");
	sound->PrecacheSound("debris/wood2.wav");
	sound->PrecacheSound("debris/wood3.wav");

	sound->PrecacheSound("weapons/ric_grass1.wav");
	sound->PrecacheSound("weapons/ric_grass2.wav");
	sound->PrecacheSound("weapons/ric_grass3.wav");

	sound->PrecacheSound("debris/glass1.wav");
	sound->PrecacheSound("debris/glass2.wav");
	sound->PrecacheSound("debris/glass3.wav");

	sound->PrecacheSound("buttons/spark5.wav");
	sound->PrecacheSound("buttons/spark6.wav");

	sound->PrecacheSound("plats/train_use1.wav");

	sound->PrecacheSound("plats/vehicle_ignition.wav");

	sound->PrecacheSound("items/flashlight1.wav");
	sound->PrecacheSound("items/flashlight1.wav");

	sound->PrecacheSound("common/bodysplat.wav");

	PRECACHE_MODEL("models/player.mdl");

	sound->PrecacheSound("common/launch_glow1.wav");

	sound->PrecacheSound("common/wpn_hudoff.wav");

	sound->PrecacheSound("common/wpn_hudon.wav");

	sound->PrecacheSound("common/wpn_moveselect.wav");

	sound->PrecacheSound("common/wpn_select.wav");

	sound->PrecacheSound("common/wpn_denyselect.wav");

	sound->PrecacheSound("player/geiger6.wav");
	sound->PrecacheSound("player/geiger5.wav");
	sound->PrecacheSound("player/geiger4.wav");
	sound->PrecacheSound("player/geiger3.wav");
	sound->PrecacheSound("player/geiger2.wav");
	sound->PrecacheSound("player/geiger1.wav");

	PRECACHE_MODEL("sprites/saveme.spr");

	PRECACHE_MODEL("sprites/grenade.spr");

	sound->PrecacheSound("scientist/sci_dragoff.wav");

	sound->PrecacheSound("speech/saveme1.wav");

	sound->PrecacheSound("speech/grenade1.wav");

	sound->PrecacheSound("weapons/xbow_hitbod1.wav");
	sound->PrecacheSound("weapons/xbow_hitbod2.wav");

	sound->PrecacheSound("items/9mmclip1.wav");

	sound->PrecacheSound("weapons/357_cock1.wav");

	sound->PrecacheSound("weapons/scock1.wav");

	if (giPrecacheGrunt)
		UTIL_PrecacheOther("monster_human_grunt");

	PRECACHE_GENERIC("gfx/icons/1donor.tga");
	PRECACHE_GENERIC("gfx/icons/2donor.tga");
	PRECACHE_GENERIC("gfx/icons/3donor.tga");
	PRECACHE_GENERIC("gfx/icons/4contributor.tga");
	PRECACHE_GENERIC("gfx/icons/5artist.tga");
	PRECACHE_GENERIC("gfx/icons/6developer.tga");
	PRECACHE_GENERIC("gfx/icons/server_admin.tga");
	PRECACHE_GENERIC("gfx/icons/server_owner.tga");

	const char *adminIcon = CVAR_GET_STRING("sv_adminicon");

	if (strlen(adminIcon))
	{
		char path[128];

		snprintf(path, sizeof(path), "gfx/icons/%s.tga", adminIcon);
		PRECACHE_GENERIC((char *)STRING(AllocStringLocal(path)));
	}
}

/*
===============
GetGameDescription

Returns the descriptive name of this .dll.  E.g., Half-Life, or Team Fortress 2
===============
*/
const char *GetGameDescription()
{
	if ( g_pGameRules ) // this function may be called before the world has spawned, and the game rules initialized
		return g_pGameRules->GetGameDescription();
	else
		return "Sven Co-op " SVEN_GAME_VERSION_STRING;
}

/*
================
Sys_Error

Engine is going to shut down, allows setting a breakpoint in game .dll to catch that occasion
================
*/
void Sys_Error( const char *error_string )
{
	// Default case, do nothing.  MOD AUTHORS:  Add code ( e.g., _asm { int 3 }; here to cause a breakpoint for debugging your game .dlls
}

/*
================
PlayerCustomization

A new player customization has been registered on the server
UNDONE:  This only sets the # of frames of the spray can logo
animation right now.
================
*/
void PlayerCustomization( edict_t *pEntity, customization_t *pCust )
{
	entvars_t *pev = &pEntity->v;
	CBasePlayer *pPlayer = (CBasePlayer *)GET_PRIVATE(pEntity);

	if (!pPlayer)
	{
		ALERT(at_console, "PlayerCustomization:  Couldn't get player!\n");
		return;
	}

	if (!pCust)
	{
		ALERT(at_console, "PlayerCustomization:  NULL customization!\n");
		return;
	}

	switch (pCust->resource.type)
	{
	case t_decal:
		pPlayer->SetCustomDecalFrames(pCust->nUserData2); // Second int is max # of frames.
		break;
	case t_sound:
	case t_skin:
	case t_model:
		// Ignore for now.
		break;
	default:
		ALERT(at_console, "PlayerCustomization:  Unknown customization type!\n");
		break;
	}
}

/*
================
SpectatorConnect

A spectator has joined the game
================
*/
void SpectatorConnect( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBaseSpectator *pPlayer = (CBaseSpectator *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->SpectatorConnect( );
}

/*
================
SpectatorConnect

A spectator has left the game
================
*/
void SpectatorDisconnect( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBaseSpectator *pPlayer = (CBaseSpectator *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->SpectatorDisconnect( );
}

/*
================
SpectatorConnect

A spectator has sent a usercmd
================
*/
void SpectatorThink( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBaseSpectator *pPlayer = (CBaseSpectator *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->SpectatorThink( );
}

////////////////////////////////////////////////////////
// PAS and PVS routines for client messaging
//

/*
================
SetupVisibility

A client can have a separate "view entity" indicating that his/her view should depend on the origin of that
view entity.  If that's the case, then pViewEntity will be non-NULL and will be used.  Otherwise, the current
entity's origin is used.  Either is offset by the view_ofs to get the eye position.

From the eye position, we set up the PAS and PVS to use for filtering network messages to the client.  At this point, we could
 override the actual PAS or PVS values, or use a different origin.

NOTE:  Do not cache the values of pas and pvs, as they depend on reusable memory in the engine, they are only good for this one frame
================
*/
void SetupVisibility( edict_t *pViewEntity, edict_t *pClient, unsigned char **pvs, unsigned char **pas )
{
	Vector org;
	edict_t *pView = pClient;
	CBasePlayer *client = dynamic_cast<CBasePlayer *>( CBaseEntity::Instance( pClient ) );

	// Find the client's PVS
	if ( pViewEntity )
	{
		pView = pViewEntity;
	}

	if ( client && client->pev->iuser2 )
	{
		CBasePlayer *target = client->GetObserver()->GetObserverTarget();

		if ( target )
			pView = target->edict();
	}

	if ( pClient->v.flags & FL_PROXY )
	{
		*pvs = NULL;	// the spectator proxy sees
		*pas = NULL;	// and hears everything
		return;
	}

	org = pView->v.origin + pView->v.view_ofs;
	if ( pView->v.flags & FL_DUCKING )
	{
		org = org + ( VEC_HULL_MIN - VEC_DUCK_HULL_MIN );
	}

	*pvs = ENGINE_SET_PVS ( (float *)&org );
	*pas = ENGINE_SET_PAS ( (float *)&org );

	if ( !client )
		return;

	if ( client->NextPortalVisibilityGeneration() & 1 )
		client->ClearVisiblePortalSources();
	else
	{
		typedef std::unordered_set<EntityHandle<CBaseEntity>, EntityHandle<CBaseEntity>::Hash, EntityHandle<CBaseEntity>::Equal> PortalEntitySet;
		const PortalEntitySet &sources = client->GetVisiblePortalSources();

		for ( PortalEntitySet::const_iterator current = sources.begin(); current != sources.end(); ++current )
		{
			EntityHandle<CBaseEntity> handle = *current;
			CBaseEntity *source = handle;

			if ( source )
				*pvs = g_pEngineServer->AddPositionToFatPVS( source->pev->origin );
		}
	}

	client->SetPortalVisibilitySet( *pvs );
}

#include "entity_state.h"

/*
AddToFullPack

Return 1 if the entity state has been filled in for the ent and the entity will be propagated to the client, 0 otherwise

state is the server maintained copy of the state info that is transmitted to the client
a MOD could alter values copied into state to send the "host" a different look for a particular entity update, etc.
e and ent are the entity that is being added to the update, if 1 is returned
host is the player's edict of the player whom we are sending the update to
player is 1 if the ent/e is a player and 0 otherwise
pSet is either the PAS or PVS that we previous set up.  We can use it to ask the engine to filter the entity against the PAS or PVS.
we could also use the pas/ pvs that we set in SetupVisibility, if we wanted to.  Caching the value is valid in that case, but still only for the current frame
*/
int AddToFullPack( struct entity_state_s *state, int e, edict_t *ent, edict_t *host, int hostflags, int player, unsigned char *pSet )
{
	int					i;

	// don't send if flagged for NODRAW and it's not the host getting the message
	if ( ( ent->v.effects & EF_NODRAW ) &&
		 ( ent != host ) )
		return 0;

	// Ignore ents without valid / visible models
	if ( !ent->v.modelindex || !STRING( ent->v.model ) )
		return 0;

	// Don't send spectators to other players
	if ( ( ent->v.flags & FL_SPECTATOR ) && ( ent != host ) )
	{
		return 0;
	}


	// Don't send entity to local client if the client says it's predicting the entity itself.
	if ( ent->v.flags & FL_SKIPLOCALHOST )
	{
		if ( ( hostflags & 1 ) && ( ent->v.owner == host ) )
			return 0;
	}
	
	if ( host->v.groupinfo )
	{
		UTIL_SetGroupTrace( host->v.groupinfo, GROUP_OP_AND );

		// Should always be set, of course
		if ( ent->v.groupinfo )
		{
			if ( g_groupop == GROUP_OP_AND )
			{
				if ( !(ent->v.groupinfo & host->v.groupinfo ) )
					return 0;
			}
			else if ( g_groupop == GROUP_OP_NAND )
			{
				if ( ent->v.groupinfo & host->v.groupinfo )
					return 0;
			}
		}

		UTIL_UnsetGroupTrace();
	}

	CBasePlayer *recipient = dynamic_cast<CBasePlayer *>( CBaseEntity::Instance( host ) );

	if ( ent != host && pSet && recipient )
	{
		bool visible = ENGINE_CHECK_VISIBILITY( ent, pSet ) != 0;
		unsigned int generation = recipient->GetPortalVisibilityGeneration();

		if ( recipient->MatchesPortalVisibilitySet( pSet ) )
		{
			const int clientIndex = ENTINDEX( host );
			if ( clientIndex < 1 || clientIndex > CBaseEntity::MAX_PORTAL_CLIENTS )
				return 0;

			const int clientSlot = clientIndex - 1;
			CBaseEntity *entity = CBaseEntity::Instance( ent );

			if ( !( generation & 1 ) )
			{
				if ( !visible )
					return 0;

				if ( entity && recipient->HasVisiblePortals( true ) )
					entity->m_uiPortalVisibilityGeneration[clientSlot] = generation + 1;
			}
			else
			{
				bool visibilityOnly = false;

				if ( !visible )
				{
					if ( !entity || entity->m_uiPortalVisibilityGeneration[clientSlot] != generation )
						return 0;

					visible = true;
					visibilityOnly = true;
				}

				if ( FClassnameIs( ent, "func_portal" ) || FClassnameIs( ent, "func_mirror" ) ||
					FClassnameIs( ent, "func_monitor" ) )
				{
					CPortal *portal = dynamic_cast<CPortal *>( entity );

					if ( portal && portal->IsActive() )
						recipient->AddVisiblePortalSource( EntityHandle<CPortal>( portal ), portal->GetSource(), visibilityOnly );
				}
			}
		}

		if ( !visible )
			return 0;
	}

	memset( state, 0, sizeof( *state ) );

	// Assign index so we can track this entity from frame to frame and
	//  delta from it.
	state->number	  = e;
	state->entityType = ENTITY_NORMAL;
	
	// Flag custom entities.
	if ( ent->v.flags & FL_CUSTOMENTITY )
	{
		state->entityType = ENTITY_BEAM;
	}

	// 
	// Copy state data
	//

	// Round animtime to nearest millisecond
	state->animtime   = (int)(1000.0 * ent->v.animtime ) / 1000.0;

	memcpy( state->origin, ent->v.origin, 3 * sizeof( float ) );
	memcpy( state->angles, ent->v.angles, 3 * sizeof( float ) );
	memcpy( state->mins, ent->v.mins, 3 * sizeof( float ) );
	memcpy( state->maxs, ent->v.maxs, 3 * sizeof( float ) );

	memcpy( state->startpos, ent->v.startpos, 3 * sizeof( float ) );
	memcpy( state->endpos, ent->v.endpos, 3 * sizeof( float ) );

	state->impacttime = ent->v.impacttime;
	state->starttime = ent->v.starttime;

	state->modelindex = ent->v.modelindex;
		
	state->frame      = ent->v.frame;

	state->skin       = ent->v.skin;
	state->effects    = ent->v.effects;

	// This non-player entity is being moved by the game .dll and not the physics simulation system
	//  make sure that we interpolate it's position on the client if it moves
	if ( !player &&
		 ent->v.animtime &&
		 ent->v.velocity[ 0 ] == 0 && 
		 ent->v.velocity[ 1 ] == 0 && 
		 ent->v.velocity[ 2 ] == 0 )
	{
		state->eflags |= EFLAG_SLERP;
	}

	state->scale	  = ent->v.scale;
	state->solid	  = ent->v.solid;
	state->colormap   = ent->v.colormap;

	state->movetype   = ent->v.movetype;
	state->sequence   = ent->v.sequence;
	state->framerate  = ent->v.framerate;
	state->body       = ent->v.body;

	for (i = 0; i < 4; i++)
	{
		state->controller[i] = ent->v.controller[i];
	}

	for (i = 0; i < 2; i++)
	{
		state->blending[i]   = ent->v.blending[i];
	}

	state->rendermode    = ent->v.rendermode;
	state->renderamt     = ent->v.renderamt; 
	state->renderfx      = ent->v.renderfx;
	state->rendercolor.r = ent->v.rendercolor.x;
	state->rendercolor.g = ent->v.rendercolor.y;
	state->rendercolor.b = ent->v.rendercolor.z;

	if ( recipient )
	{
		CEnvRenderIndividual *renderer = recipient->GetEntityRenderOverride( ent );

		if ( renderer )
		{
			state->rendermode = renderer->GetRenderMode( ent->v.rendermode );
			state->renderamt = renderer->GetRenderAmt( (int) ent->v.renderamt );
			state->renderfx = renderer->GetRenderFx( ent->v.renderfx );

			const Vector &color = renderer->GetRenderColor( ent->v.rendercolor );

			state->rendercolor.r = (unsigned char) (int) color.x;
			state->rendercolor.g = (unsigned char) (int) color.y;
			state->rendercolor.b = (unsigned char) (int) color.z;
		}
	}

	state->aiment = 0;
	if ( ent->v.aiment )
	{
		state->aiment = ENTINDEX( ent->v.aiment );
	}

	state->owner = 0;
	if ( ent->v.owner )
	{
		int owner = ENTINDEX( ent->v.owner );
		
		// Only care if owned by a player
		if ( owner >= 1 && owner <= gpGlobals->maxClients )
		{
			state->owner = owner;	
		}
	}

	// HACK:  Somewhat...
	// Class is overridden for non-players to signify a breakable glass object ( sort of a class? )
	if ( !player )
	{
		state->playerclass  = ent->v.playerclass;
	}

	// Special stuff for players only
	if ( player )
	{
		memcpy( state->basevelocity, ent->v.basevelocity, 3 * sizeof( float ) );

		state->weaponmodel  = ModelIndex_Intercept( STRING( ent->v.weaponmodel ) );
		state->gaitsequence = ent->v.gaitsequence;
		state->spectator = ent->v.flags & FL_SPECTATOR;
		state->friction     = ent->v.friction;

		state->gravity      = ent->v.gravity;
//		state->team			= ent->v.team;
//		
		state->usehull      = ( ent->v.flags & FL_DUCKING ) ? 1 : 0;
		state->health		= ent->v.health;
	}

	return 1;
}

// defaults for clientinfo messages
#define	DEFAULT_VIEWHEIGHT	28

/*
===================
CreateBaseline

Creates baselines used for network encoding, especially for player data since players are not spawned until connect time.
===================
*/
void CreateBaseline( int player, int eindex, struct entity_state_s *baseline, struct edict_s *entity, int playermodelindex, vec3_t player_mins, vec3_t player_maxs )
{
	baseline->origin		= entity->v.origin;
	baseline->angles		= entity->v.angles;
	baseline->frame			= entity->v.frame;
	baseline->skin			= (short)entity->v.skin;

	// render information
	baseline->rendermode	= (byte)entity->v.rendermode;
	baseline->renderamt		= (byte)entity->v.renderamt;
	baseline->rendercolor.r	= (byte)entity->v.rendercolor.x;
	baseline->rendercolor.g	= (byte)entity->v.rendercolor.y;
	baseline->rendercolor.b	= (byte)entity->v.rendercolor.z;
	baseline->renderfx		= (byte)entity->v.renderfx;

	if ( player )
	{
		baseline->mins			= player_mins;
		baseline->maxs			= player_maxs;

		baseline->colormap		= eindex;
		baseline->modelindex	= playermodelindex;
		baseline->friction		= 1.0;
		baseline->movetype		= MOVETYPE_WALK;

		baseline->scale			= entity->v.scale;
		baseline->solid			= SOLID_SLIDEBOX;
		baseline->framerate		= 1.0;
		baseline->gravity		= 1.0;

	}
	else
	{
		baseline->mins			= entity->v.mins;
		baseline->maxs			= entity->v.maxs;

		baseline->colormap		= 0;
		baseline->modelindex	= entity->v.modelindex;//SV_ModelIndex(pr_strings + entity->v.model);
		baseline->movetype		= entity->v.movetype;

		baseline->scale			= entity->v.scale;
		baseline->solid			= entity->v.solid;
		baseline->framerate		= entity->v.framerate;
		baseline->gravity		= entity->v.gravity;
	}
}

typedef struct
{
	char name[32];
	int	 field;
} entity_field_alias_t;

#define FIELD_ORIGIN0			0
#define FIELD_ORIGIN1			1
#define FIELD_ORIGIN2			2
#define FIELD_ANGLES0			3
#define FIELD_ANGLES1			4
#define FIELD_ANGLES2			5

static entity_field_alias_t entity_field_alias[]=
{
	{ "origin[0]",			0 },
	{ "origin[1]",			0 },
	{ "origin[2]",			0 },
	{ "angles[0]",			0 },
	{ "angles[1]",			0 },
	{ "angles[2]",			0 },
};

void Entity_FieldInit( struct delta_s *pFields )
{
	entity_field_alias[ FIELD_ORIGIN0 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ORIGIN0 ].name );
	entity_field_alias[ FIELD_ORIGIN1 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ORIGIN1 ].name );
	entity_field_alias[ FIELD_ORIGIN2 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ORIGIN2 ].name );
	entity_field_alias[ FIELD_ANGLES0 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ANGLES0 ].name );
	entity_field_alias[ FIELD_ANGLES1 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ANGLES1 ].name );
	entity_field_alias[ FIELD_ANGLES2 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ANGLES2 ].name );
}

/*
==================
Entity_Encode

Callback for sending entity_state_t info over network. 
FIXME:  Move to script
==================
*/
void Entity_Encode( struct delta_s *pFields, const unsigned char *from, const unsigned char *to )
{
	entity_state_t *f, *t;
	int localplayer = 0;
	static int initialized = 0;

	if ( !initialized )
	{
		Entity_FieldInit( pFields );
		initialized = 1;
	}

	f = (entity_state_t *)from;
	t = (entity_state_t *)to;

	// Never send origin to local player, it's sent with more resolution in clientdata_t structure
	localplayer =  ( t->number - 1 ) == ENGINE_CURRENT_PLAYER();
	if ( localplayer )
	{
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}

	if ( ( t->impacttime != 0 ) && ( t->starttime != 0 ) )
	{
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );

		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ANGLES0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ANGLES1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ANGLES2 ].field );
	}

	if ( ( t->movetype == MOVETYPE_FOLLOW ) &&
		 ( t->aiment != 0 ) )
	{
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}
	else if ( t->aiment != f->aiment )
	{
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}
}

static entity_field_alias_t player_field_alias[]=
{
	{ "origin[0]",			0 },
	{ "origin[1]",			0 },
	{ "origin[2]",			0 },
};

void Player_FieldInit( struct delta_s *pFields )
{
	player_field_alias[ FIELD_ORIGIN0 ].field		= DELTA_FINDFIELD( pFields, player_field_alias[ FIELD_ORIGIN0 ].name );
	player_field_alias[ FIELD_ORIGIN1 ].field		= DELTA_FINDFIELD( pFields, player_field_alias[ FIELD_ORIGIN1 ].name );
	player_field_alias[ FIELD_ORIGIN2 ].field		= DELTA_FINDFIELD( pFields, player_field_alias[ FIELD_ORIGIN2 ].name );
}

/*
==================
Player_Encode

Callback for sending entity_state_t for players info over network. 
==================
*/
void Player_Encode( struct delta_s *pFields, const unsigned char *from, const unsigned char *to )
{
	entity_state_t *f, *t;
	int localplayer = 0;
	static int initialized = 0;

	if ( !initialized )
	{
		Player_FieldInit( pFields );
		initialized = 1;
	}

	f = (entity_state_t *)from;
	t = (entity_state_t *)to;

	// Never send origin to local player, it's sent with more resolution in clientdata_t structure
	localplayer =  ( t->number - 1 ) == ENGINE_CURRENT_PLAYER();
	if ( localplayer )
	{
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}

	if ( ( t->movetype == MOVETYPE_FOLLOW ) &&
		 ( t->aiment != 0 ) )
	{
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}
	else if ( t->aiment != f->aiment )
	{
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}
}

#define CUSTOMFIELD_ORIGIN0			0
#define CUSTOMFIELD_ORIGIN1			1
#define CUSTOMFIELD_ORIGIN2			2
#define CUSTOMFIELD_ANGLES0			3
#define CUSTOMFIELD_ANGLES1			4
#define CUSTOMFIELD_ANGLES2			5
#define CUSTOMFIELD_SKIN			6
#define CUSTOMFIELD_SEQUENCE		7
#define CUSTOMFIELD_ANIMTIME		8

entity_field_alias_t custom_entity_field_alias[]=
{
	{ "origin[0]",			0 },
	{ "origin[1]",			0 },
	{ "origin[2]",			0 },
	{ "angles[0]",			0 },
	{ "angles[1]",			0 },
	{ "angles[2]",			0 },
	{ "skin",				0 },
	{ "sequence",			0 },
	{ "animtime",			0 },
};

void Custom_Entity_FieldInit( struct delta_s *pFields )
{
	custom_entity_field_alias[ CUSTOMFIELD_ORIGIN0 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN0 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ORIGIN1 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN1 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ORIGIN2 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN2 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ANGLES0 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES0 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ANGLES1 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES1 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ANGLES2 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES2 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_SKIN ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_SKIN ].name );
	custom_entity_field_alias[ CUSTOMFIELD_SEQUENCE ].field= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_SEQUENCE ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ANIMTIME ].field= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANIMTIME ].name );
}

/*
==================
Custom_Encode

Callback for sending entity_state_t info ( for custom entities ) over network. 
FIXME:  Move to script
==================
*/
void Custom_Encode( struct delta_s *pFields, const unsigned char *from, const unsigned char *to )
{
	entity_state_t *f, *t;
	int beamType;
	static int initialized = 0;

	if ( !initialized )
	{
		Custom_Entity_FieldInit( pFields );
		initialized = 1;
	}

	f = (entity_state_t *)from;
	t = (entity_state_t *)to;

	beamType = t->rendermode & BEAM_TYPE_MASK;
		
	if ( beamType != BEAM_POINTS && beamType != BEAM_ENTPOINT )
	{
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN2 ].field );
	}

	if ( beamType != BEAM_POINTS )
	{
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES0 ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES1 ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES2 ].field );
	}

	if ( beamType != BEAM_ENTS && beamType != BEAM_ENTPOINT )
	{
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_SKIN ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_SEQUENCE ].field );
	}

	// animtime is compared by rounding first
	// see if we really shouldn't actually send it
	if ( (int)f->animtime == (int)t->animtime )
	{
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANIMTIME ].field );
	}
}

/*
=================
RegisterEncoders

Allows game .dll to override network encoding of certain types of entities and tweak values, etc.
=================
*/
void RegisterEncoders( void )
{
	DELTA_ADDENCODER( "Entity_Encode", Entity_Encode );
	DELTA_ADDENCODER( "Custom_Encode", Custom_Encode );
	DELTA_ADDENCODER( "Player_Encode", Player_Encode );
}

int GetWeaponData( struct edict_s *player, struct weapon_data_s *info )
{
	entvars_t *pev = &player->v;
	CBasePlayer *pl = dynamic_cast< CBasePlayer *>( CBasePlayer::Instance( pev ) );

	memset( info, 0, MAX_WEAPONS * sizeof( weapon_data_t ) );

	if ( !pl )
		return 1;

	// go through all of the weapons and make a list of the ones to pack
	for ( int i = 0 ; i < MAX_ITEM_TYPES ; ++i )
		{
			// there's a weapon here. Should I pack it?
			CBasePlayerItem *pPlayerItem = pl->m_rgpPlayerItems[ i ];

			while ( pPlayerItem )
			{
			CBasePlayerWeapon *gun = dynamic_cast<CBasePlayerWeapon *>( pPlayerItem->GetWeaponPtr() );
				// The weapons read the player's ammo through m_hPlayer; one whose handle no longer resolves is not packed.
				if ( gun && gun->m_hPlayer )
			{
				ItemInfo II;

				memset( &II, 0, sizeof( II ) );
					gun->GetItemInfo( &II );

					if ( (unsigned int) II.iId < MAX_WEAPONS )
				{
					weapon_data_t *item = &info[ II.iId ];

						item->m_iId						= II.iId;
						item->m_iClip					= gun->m_iClip;

						item->m_flTimeWeaponIdle		= V_max( gun->m_flTimeWeaponIdle, -0.001 );
						item->m_flNextPrimaryAttack		= V_max( gun->m_flNextPrimaryAttack, -0.001 );
						item->m_flNextSecondaryAttack	= V_max( gun->m_flNextSecondaryAttack, -0.001 );
						item->m_fInReload				= gun->m_fInReload;
						item->m_fInZoom = gun->m_fInZoom;

					gun->GetWeaponData( item );


//						item->m_flPumpTime				= V_max( gun->m_flPumpTime, -0.001 );
					}
				}
				pPlayerItem = pPlayerItem->m_pNext;
			}
		}

	return 1;
}

/*
=================
UpdateClientData

Data sent to current client only
engine sets cd to 0 before calling.
=================
*/
void UpdateClientData( const edict_t *ent, int sendweapons, struct clientdata_s *cd )
{
	if ( !ent || !ent->pvPrivateData )
		return;
	entvars_t *		pev	= (entvars_t *)&ent->v;
	CBasePlayer *	pl	= dynamic_cast< CBasePlayer *>(CBasePlayer::Instance( pev ));
	entvars_t *		pevOrg = NULL;

	// if user is spectating different player in First person, override some vars
	if ( pl && pl->pev->iuser1 == OBS_IN_EYE )
	{
		if ( pl->GetObserver()->GetObserverTarget() )
		{
			pevOrg = pev;
			pev = pl->GetObserver()->GetObserverTarget()->pev;
			pl = dynamic_cast< CBasePlayer *>(CBasePlayer::Instance( pev ) );
		}
	}

	cd->flags			= pev->flags;
	cd->health			= pev->health;

	cd->viewmodel		= ModelIndex_Intercept( STRING( pev->viewmodel ) );

	cd->waterlevel		= pev->waterlevel;
	cd->watertype		= pev->watertype;
	cd->weapons			= pev->weapons;

	// Vectors
	cd->origin			= pev->origin;
	cd->velocity		= pev->velocity;
	cd->view_ofs		= pev->view_ofs;
	cd->punchangle		= pev->punchangle;

	cd->bInDuck			= pev->bInDuck;
	cd->flTimeStepSound = pev->flTimeStepSound;
	cd->flDuckTime		= pev->flDuckTime;
	cd->flSwimTime		= pev->flSwimTime;
	cd->waterjumptime	= pev->teleport_time;

	UTIL_CopyString( cd->physinfo, ENGINE_GETPHYSINFO( ent ), sizeof( cd->physinfo ) );

	cd->maxspeed		= pev->maxspeed;
	cd->fov				= pev->fov;
	cd->weaponanim		= pev->weaponanim;

	cd->pushmsec		= pev->pushmsec;

	//Spectator mode
	if ( pevOrg != NULL )
	{
		// don't use spec vars from chased player
		cd->iuser1			= pevOrg->iuser1;
		cd->iuser2			= pevOrg->iuser2;

		// Scripted items can have a view model without being weapons.
		if ( pl )
		{
			const CBasePlayerItem *item = pl->m_pActiveItem;

			if ( item )
				cd->iuser3 = item->m_iBody;
		}
	}
	else
	{
		cd->iuser1			= pev->iuser1;
		cd->iuser2			= pev->iuser2;
	}

	cd->fuser4			= pev->fuser4;

#if defined( CLIENT_WEAPONS )
	if ( sendweapons )
	{
		if ( pl )
		{
			cd->m_flNextAttack	= pl->m_flNextAttack;

			if ( pl->m_pActiveItem )
			{
				CBasePlayerWeapon *gun;
				gun = (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr();
				if ( gun && gun->UseDecrement() )
				{
					ItemInfo II;
					memset( &II, 0, sizeof( II ) );
					gun->GetItemInfo( &II );

					cd->m_iId = II.iId;
				}
			}
		}
	} 
#endif
}

/*
=================
CmdStart

We're about to run this usercmd for the specified player.  We can set up groupinfo and masking here, etc.
This is the time to examine the usercmd for anything extra.  This call happens even if think does not.
=================
*/
void CmdStart( const edict_t *player, const struct usercmd_s *cmd, unsigned int random_seed )
{
	entvars_t *pev = (entvars_t *)&player->v;
	CBasePlayer *pl = dynamic_cast< CBasePlayer *>( CBasePlayer::Instance( pev ) );

	if( !pl )
		return;

	if ( pl->pev->groupinfo != 0 )
	{
		UTIL_SetGroupTrace( pl->pev->groupinfo, GROUP_OP_AND );
	}

	pl->random_seed = random_seed;
}

/*
=================
CmdEnd

Each cmdstart is exactly matched with a cmd end, clean up any group trace flags, etc. here
=================
*/
void CmdEnd ( const edict_t *player )
{
	entvars_t *pev = (entvars_t *)&player->v;
	CBasePlayer *pl = dynamic_cast< CBasePlayer *>( CBasePlayer::Instance( pev ) );

	if( !pl )
		return;
	if ( pl->pev->groupinfo != 0 )
	{
		UTIL_UnsetGroupTrace();
	}
}

/*
================================
ConnectionlessPacket

 Return 1 if the packet is valid.  Set response_buffer_size if you want to send a response packet.  Incoming, it holds the max
  size of the response_buffer, so you must zero it out if you choose not to respond.
================================
*/
int	ConnectionlessPacket( const struct netadr_s *net_from, const char *args, char *response_buffer, int *response_buffer_size )
{
	// Parse stuff from args
	int max_buffer_size = *response_buffer_size;

	// Zero it out since we aren't going to respond.
	// If we wanted to response, we'd write data into response_buffer
	*response_buffer_size = 0;

	// Since we don't listen for anything here, just respond that it's a bogus message
	// If we didn't reject the message, we'd return 1 for success instead.
	return 0;
}

/*
================================
GetHullBounds

  Engine calls this to enumerate player collision hulls, for prediction.  Return 0 if the hullnumber doesn't exist.
================================
*/
int GetHullBounds( int hullnumber, float *mins, float *maxs )
{
	int iret = 0;

	switch ( hullnumber )
	{
	case 0:				// Normal player
		mins = VEC_HULL_MIN;
		maxs = VEC_HULL_MAX;
		iret = 1;
		break;
	case 1:				// Crouched player
		mins = VEC_DUCK_HULL_MIN;
		maxs = VEC_DUCK_HULL_MAX;
		iret = 1;
		break;
	case 2:				// Point based hull
		mins = Vector( 0, 0, 0 );
		maxs = Vector( 0, 0, 0 );
		iret = 1;
		break;
	}

	return iret;
}

/*
================================
CreateInstancedBaselines

Create pseudo-baselines for items that aren't placed in the map at spawn time, but which are likely
to be created during play ( e.g., grenades, ammo packs, projectiles, corpses, etc. )
================================
*/
void CreateInstancedBaselines ( void )
{
	int iret = 0;
	entity_state_t state;

	memset( &state, 0, sizeof( state ) );

	// Create any additional baselines here for things like grendates, etc.
	// iret = ENGINE_INSTANCE_BASELINE( pc->pev->classname, &state );

	// Destroy objects.
	//UTIL_Remove( pc );
}

/*
================================
InconsistentFile

One of the ENGINE_FORCE_UNMODIFIED files failed the consistency check for the specified player
 Return 0 to allow the client to continue, 1 to force immediate disconnection ( with an optional disconnect message of up to 256 characters )
================================
*/
int	InconsistentFile( const edict_t *player, const char *filename, char *disconnect_message )
{
	// Size of the engine's pfnInconsistentFile disconnect message buffer.
	constexpr unsigned int DISCONNECT_MESSAGE_SIZE = 256;

	// The client DLL itself is always enforced
	if ( !stricmp( filename, "cl_dlls/client.dll" ) )
	{
		if ( player )
			UTIL_LogPrintf( "Dropped %s: Incorrect game version.\n", GETPLAYERAUTHID( const_cast<edict_t *>( player ) ) );

		UTIL_FormatString( disconnect_message, DISCONNECT_MESSAGE_SIZE, "Server is running a different game version (%s) than you.\n", SVEN_GAME_VERSION_STRING );
		return 1;
	}

	// Server doesn't care?
	if ( CVAR_GET_FLOAT( "mp_consistency" ) < 1.0f )
		return 0;

	// Default behavior is to kick the player
	UTIL_FormatString( disconnect_message, DISCONNECT_MESSAGE_SIZE, "Server is enforcing file consistency for \"%s\".\n", filename );

	// Kick now with specified disconnect message.
	return 1;
}

/*
================================
AllowLagCompensation

 The game .dll should return 1 if lag compensation should be allowed ( could also just set
  the sv_unlag cvar.
 Most games right now should return 0, until client-side weapon prediction code is written
  and tested for them ( note you can predict weapons, but not do lag compensation, too, 
  if you want.
================================
*/
int AllowLagCompensation( void )
{
	return 1;
}
