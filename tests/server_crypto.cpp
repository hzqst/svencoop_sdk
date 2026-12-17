// Standalone test. Link with the server's CServerCrypto and Crypto++ objects, with assertions enabled.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "../dlls/extdll.h"
#include "../dlls/CServerCrypto.h"
#include <cassert>
#include <cstring>
#include <type_traits>

static_assert( !std::is_copy_constructible<servercryptdata_t>::value, "Cache buffers must have one owner" );
static_assert( !std::is_copy_assignable<servercryptdata_t>::value, "Cache buffers must have one owner" );
#ifdef _M_IX86
static_assert( sizeof( servercryptdata_t ) == 24, "Win32 player cache layout" );
#endif

enginefuncs_t g_engfuncs = {};
static int messages;
static unsigned int bytesWritten;

static void UnexpectedAlert( ALERT_TYPE, char *, ... )
{
	assert( false );
}

void Message_Begin_Intercept( int, int, const float *, edict_t * )
{
	++messages;
}

static bool IsEmpty( const servercryptdata_t &data )
{
	return !data.plainLength && !data.iv && !data.ivLength && !data.encryptedData
	       && !data.encryptedDataLength && !data.encryptedDigest;
}

int main()
{
	g_engfuncs.pfnMessageBegin = []( int, int, const float *, edict_t * ) {};
	g_engfuncs.pfnMessageEnd = []() {};
	g_engfuncs.pfnWriteLong = []( int ) { bytesWritten += sizeof( int ); };
	g_engfuncs.pfnWriteByte = []( int ) { ++bytesWritten; };
	g_engfuncs.pfnAlertMessage = UnexpectedAlert;

	CServerCrypto crypto;
	servercryptdata_t source = {}, output = {};
	CryptoPP::SecByteBlock plain;
	const unsigned char sender[SERVER_CRYPTO_DIGEST_SIZE] = { 1 };
	const unsigned char receiver[SERVER_CRYPTO_DIGEST_SIZE] = { 2 };
	const unsigned char payload[] = { 1, 0, 2 };
	edict_t recipient = {};
	const int message = 1;

	assert( crypto.Encrypt( source, payload, sizeof( payload ), sender, sizeof( sender ) ) );
	// Releasing a temporary recipient message must leave the player's ciphertext intact.
	{
		servercryptdata_t temporary;
		assert( IsEmpty( temporary ) );
		assert( crypto.Recrypt( source, sender, sizeof( sender ), temporary, receiver, sizeof( receiver ) ) );
		assert( source.iv != temporary.iv && source.encryptedData != temporary.encryptedData
		        && source.encryptedDigest != temporary.encryptedDigest );
	}
	assert( crypto.Decrypt( source, plain, sender, sizeof( sender ) ) );
	assert( plain.size() == sizeof( payload ) && !memcmp( plain.data(), payload, sizeof( payload ) ) );

	assert( crypto.Recrypt( source, sender, sizeof( sender ), output, receiver, sizeof( receiver ) ) );
	assert( crypto.Decrypt( output, plain, receiver, sizeof( receiver ) ) );
	assert( plain.size() == sizeof( payload ) && !memcmp( plain.data(), payload, sizeof( payload ) ) );
	assert( !crypto.Decrypt( output, plain, sender, sizeof( sender ) ) && plain.size() == 0 );

	// Failure must not leave the previous recipient's data available for sending.
	assert( !crypto.Recrypt( source, receiver, sizeof( receiver ), output, sender, sizeof( sender ) ) );
	assert( IsEmpty( output ) );
	assert( crypto.Recrypt( source, sender, sizeof( sender ), output, receiver, sizeof( receiver ) ) );
	assert( !crypto.Encrypt( output, NULL, 0, sender, sizeof( sender ) ) );
	assert( IsEmpty( output ) );

	// Reject incomplete data before even starting an engine message.
	servercryptdata_t partial = {};
	partial.plainLength = sizeof( payload );
	assert( !crypto.SendCryptData( partial, message, &recipient ) );
	source.encryptedDigest[0] ^= 1;
	assert( !crypto.SendCryptData( source, message, &recipient ) );
	assert( messages == 0 && bytesWritten == 0 );
	source.encryptedDigest[0] ^= 1;
	assert( crypto.SendCryptData( source, message, &recipient ) );
	assert( messages == 1 && bytesWritten == 4 * sizeof( int ) + source.ivLength
	        + source.encryptedDataLength + SERVER_CRYPTO_DIGEST_SIZE );

	// A matching SHA-256 digest cannot substitute for GCM authentication.
	source.encryptedData[source.encryptedDataLength - 1] ^= 1;
	crypto.Digest( source.encryptedDigest, source.encryptedData, source.encryptedDataLength );
	assert( !crypto.Decrypt( source, plain, sender, sizeof( sender ) ) && plain.size() == 0 );
	crypto.ClearCryptData( source );
	source.Clear();
	assert( IsEmpty( source ) );
}
