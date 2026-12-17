#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "player_hud.h"
#include "server_support.h"
#include "user_messages.h"
#include <float.h>

#define HUD_INVALID_CHANNEL		0xff
#define HUD_MAX_RECT_SIZE		512

void HudWriteFloat( float value )
{
	unsigned int bits;

	memcpy( &bits, &value, sizeof( bits ) );
	WRITE_BYTE( bits & 255 );
	WRITE_BYTE( ( bits >> 8 ) & 255 );
	WRITE_BYTE( ( bits >> 16 ) & 255 );
	WRITE_BYTE( bits >> 24 );
}

void HudWriteRectangle( unsigned char left, unsigned char top, short width, short height )
{
	WRITE_BYTE( left );
	WRITE_BYTE( top );
	WRITE_CLAMP_SHORT( width, 0, HUD_MAX_RECT_SIZE );
	WRITE_CLAMP_SHORT( height, 0, HUD_MAX_RECT_SIZE );
}

void HudWriteEffect( float fadein, float fadeout, float hold, float effectTime, unsigned char effect )
{
	WRITE_CLAMP_FLOAT( fadein, 0, FLT_MAX );
	WRITE_CLAMP_FLOAT( fadeout, 0, FLT_MAX );
	WRITE_CLAMP_FLOAT( hold, -1, FLT_MAX );
	WRITE_CLAMP_FLOAT( effectTime, 0, FLT_MAX );
	WRITE_BYTE( effect );
}

void UTIL_PrintKeyBindingString( CBasePlayer *player, const char *text )
{
	if ( !player )
		return;

	MESSAGE_BEGIN( MSG_ONE, gmsgKeyBindingString, NULL, player->edict() );
	WRITE_STRING( text );
	MESSAGE_END();
}

void UTIL_PrintKeyBindingStringAll( const char *text )
{
	for ( int index = 1; index <= gpGlobals->maxClients; index++ )
	{
		CBasePlayer *player = static_cast<CBasePlayer *>( UTIL_PlayerByIndex( index ) );

		if ( player )
			UTIL_PrintKeyBindingString( player, text );
	}
}

void UTIL_ConcussionEffect( CBaseEntity *entity, float amplitude, float frequency, float fadeTime )
{
	if ( !entity || !entity->IsNetClient() )
		return;

	float clampedAmplitude = amplitude >= 0 ? amplitude : 0;
	float clampedFrequency = frequency >= 0.001f ? frequency : 0.001f;
	float clampedFade = fadeTime >= 0 ? fadeTime : 0;

	if ( !( amplitude <= 180 ) )
		clampedAmplitude = 180;

	if ( !( frequency <= 1000 ) )
		clampedFrequency = 1000;

	if ( !( fadeTime <= 3600 ) )
		clampedFade = 3600;

	MESSAGE_BEGIN( MSG_ONE, gmsgConcuss, NULL, entity->edict() );
	HudWriteFloat( clampedAmplitude );
	HudWriteFloat( clampedFrequency );
	HudWriteFloat( clampedFade );
	MESSAGE_END();
}

void UTIL_HudToggleElement( CBaseEntity *entity, int group, unsigned char channel, bool visible )
{
	if ( entity && !entity->IsNetClient() )
		return;

	const byte wireChannel = UTIL_TranslateChannel( channel, group );

	if ( wireChannel == HUD_INVALID_CHANNEL )
		return;

	MESSAGE_BEGIN_AUTO( entity, gmsgToggleElem );
	WRITE_BYTE( wireChannel );
	WRITE_BYTE( visible );
	MESSAGE_END();
}

void UTIL_HudCustomSprite( CBaseEntity *entity, int group, const hudspriteparams_t &params )
{
	if ( entity && !entity->IsNetClient() )
		return;

	const byte channel = UTIL_TranslateChannel( params.channel, group );

	if ( channel == HUD_INVALID_CHANNEL )
		return;

	MESSAGE_BEGIN_AUTO( entity, gmsgCustomSprite );
	WRITE_BYTE( channel );
	WRITE_LONG( params.flags );
	WRITE_STRING( STRING( params.spritename ) );
	HudWriteRectangle( params.left, params.top, params.width, params.height );
	HudWriteFloat( params.x );
	HudWriteFloat( params.y );
	WRITE_RGBA( params.color1 );
	WRITE_RGBA( params.color2 );
	WRITE_BYTE( params.frame );
	WRITE_BYTE( params.numframes );
	WRITE_CLAMP_FLOAT( params.framerate, 0, FLT_MAX );
	HudWriteEffect( params.fadeinTime, params.fadeoutTime, params.holdTime, params.fxTime, params.effect );
	MESSAGE_END();
}

void HudNumberDisplay( CBaseEntity *entity, int group, const hudnumdisplayparams_t &params, bool timeDisplay )
{
	if ( entity && !entity->IsNetClient() )
		return;

	const byte channel = UTIL_TranslateChannel( params.channel, group );

	if ( channel == HUD_INVALID_CHANNEL )
		return;

	MESSAGE_BEGIN_AUTO( entity, timeDisplay ? gmsgTimeDisplay : gmsgNumDisplay );
	WRITE_BYTE( channel );
	WRITE_LONG( params.flags );

	if ( timeDisplay )
		HudWriteFloat( gpGlobals->time );

	HudWriteFloat( params.value );

	if ( !timeDisplay )
	{
		WRITE_BYTE( params.defdigits );
		WRITE_BYTE( params.maxdigits );
	}

	HudWriteFloat( params.x );
	HudWriteFloat( params.y );
	WRITE_RGBA( params.color1 );
	WRITE_RGBA( params.color2 );
	WRITE_STRING( STRING( params.spritename ) );
	HudWriteRectangle( params.left, params.top, params.width, params.height );
	HudWriteEffect( params.fadeinTime, params.fadeoutTime, params.holdTime, params.fxTime, params.effect );
	MESSAGE_END();
}

void UTIL_HudNumDisplay( CBaseEntity *entity, int group, const hudnumdisplayparams_t &params )
{
	HudNumberDisplay( entity, group, params, false );
}

void UTIL_HudTimeDisplay( CBaseEntity *entity, int group, const hudnumdisplayparams_t &params )
{
	HudNumberDisplay( entity, group, params, true );
}

void HudUpdateValue( CBaseEntity *entity, int group, unsigned char channel, float value, bool timeDisplay )
{
	if ( entity && !entity->IsNetClient() )
		return;

	const byte wireChannel = UTIL_TranslateChannel( channel, group );

	if ( wireChannel == HUD_INVALID_CHANNEL )
		return;

	MESSAGE_BEGIN_AUTO( entity, timeDisplay ? gmsgUpdateTime : gmsgUpdateNum );
	WRITE_BYTE( wireChannel );

	if ( timeDisplay )
		HudWriteFloat( gpGlobals->time );

	HudWriteFloat( value );
	MESSAGE_END();
}

void UTIL_HudUpdateNum( CBaseEntity *entity, int group, unsigned char channel, float value )
{
	HudUpdateValue( entity, group, channel, value, false );
}

void UTIL_HudUpdateTime( CBaseEntity *entity, int group, unsigned char channel, float value )
{
	HudUpdateValue( entity, group, channel, value, true );
}
