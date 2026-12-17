#include "extdll.h"
#include "enginecallback.h"
#include "CServerCrypto.h"
#include "../external/cryptopp/filters.h"
#include <string>

// ClExtrasInfo carries four WRITE_LONG lengths, the IV, ciphertext with tag and SHA-256 digest.
static const unsigned int MAX_CRYPT_MESSAGE_LENGTH = 512;
static const unsigned int MAX_CRYPT_PAYLOAD = MAX_CRYPT_MESSAGE_LENGTH - 4 * sizeof( unsigned int )
                                              - SERVER_CRYPTO_DIGEST_SIZE - SERVER_CRYPTO_TAG_SIZE;

bool CServerCrypto::IsValidCryptData( const servercryptdata_t &data )
{
	return data.iv && data.ivLength == m_Encrypter.DefaultIVLength()
	       && data.plainLength && data.plainLength <= MAX_CRYPT_PAYLOAD - data.ivLength
	       && data.encryptedData && data.encryptedDataLength == data.plainLength + SERVER_CRYPTO_TAG_SIZE
	       && data.encryptedDigest && m_Digester.VerifyDigest( data.encryptedDigest, data.encryptedData, data.encryptedDataLength );
}

void CServerCrypto::Digest( unsigned char output[SERVER_CRYPTO_DIGEST_SIZE], const unsigned char *data, unsigned int length )
{
	m_Digester.CalculateDigest( output, data, length );
}

void servercryptdata_t::Clear()
{
	delete[] iv;
	delete[] encryptedData;
	delete[] encryptedDigest;
	iv = encryptedData = encryptedDigest = NULL;
	plainLength = ivLength = encryptedDataLength = 0;
}

bool CServerCrypto::Encrypt( servercryptdata_t &data, const unsigned char *plain, unsigned int length,
                             const unsigned char *key, unsigned int keyLength )
{
	ClearCryptData( data );

	if ( !plain || !length || length > MAX_CRYPT_PAYLOAD - m_Encrypter.DefaultIVLength()
	     || !key || !m_Encrypter.IsValidKeyLength( keyLength ) )
		return false;

	try
	{
		data.plainLength = length;
		data.ivLength = m_Encrypter.DefaultIVLength();
		data.iv = new unsigned char[data.ivLength];
		m_Random.GenerateBlock( data.iv, data.ivLength );
		m_Encrypter.SetKeyWithIV( key, keyLength, data.iv, data.ivLength );

		std::string encrypted;
		CryptoPP::AuthenticatedEncryptionFilter filter( m_Encrypter, new CryptoPP::StringSink( encrypted ), false, SERVER_CRYPTO_TAG_SIZE );

		filter.Put( plain, length );
		filter.MessageEnd();
		data.encryptedDataLength = (unsigned int) encrypted.size();
		data.encryptedData = new unsigned char[data.encryptedDataLength];
		memcpy( data.encryptedData, encrypted.data(), data.encryptedDataLength );
		data.encryptedDigest = new unsigned char[SERVER_CRYPTO_DIGEST_SIZE];
		Digest( data.encryptedDigest, data.encryptedData, data.encryptedDataLength );
		return true;
	}
	catch ( const std::exception &error )
	{
		ALERT( at_error, "Encrypt processing error: %s\n", error.what() );
		ClearCryptData( data );
		return false;
	}
}

bool CServerCrypto::Decrypt( const servercryptdata_t &data, CryptoPP::SecByteBlock &plain,
                             const unsigned char *key, unsigned int keyLength )
{
	plain.New( 0 );

	if ( !key || !m_Decrypter.IsValidKeyLength( keyLength ) || !IsValidCryptData( data ) )
		return false;

	try
	{
		m_Decrypter.SetKeyWithIV( key, keyLength, data.iv, data.ivLength );
		CryptoPP::AuthenticatedDecryptionFilter filter( m_Decrypter, NULL,
		    CryptoPP::AuthenticatedDecryptionFilter::MAC_AT_END, SERVER_CRYPTO_TAG_SIZE );

		filter.Put( data.encryptedData, data.encryptedDataLength );
		filter.MessageEnd();
		if ( !filter.GetLastResult() || filter.MaxRetrievable() != data.plainLength )
			return false;

		CryptoPP::SecByteBlock recovered( data.plainLength );
		if ( filter.Get( recovered.data(), recovered.size() ) != recovered.size() )
			return false;

		plain.swap( recovered );
		return true;
	}
	catch ( const std::exception &error )
	{
		ALERT( at_error, "Decrypt processing error: %s\n", error.what() );
		return false;
	}
}

bool CServerCrypto::Recrypt( const servercryptdata_t &input, const unsigned char *keyIn, unsigned int keyInLength,
                             servercryptdata_t &output, const unsigned char *keyOut, unsigned int keyOutLength )
{
	CryptoPP::SecByteBlock plain;
	if ( !keyOut || !m_Encrypter.IsValidKeyLength( keyOutLength ) || !Decrypt( input, plain, keyIn, keyInLength ) )
	{
		ClearCryptData( output );
		return false;
	}

	return Encrypt( output, plain.data(), (unsigned int) plain.size(), keyOut, keyOutLength );
}

bool CServerCrypto::SendCryptData( const servercryptdata_t &data, int message, edict_s *recipient )
{
	if ( !recipient || !IsValidCryptData( data ) )
		return false;

	MESSAGE_BEGIN( MSG_ONE, message, NULL, recipient );
	WRITE_LONG( data.plainLength );
	WRITE_LONG( data.ivLength );

	for ( unsigned int i = 0; i < data.ivLength; i++ )
		WRITE_BYTE( data.iv[i] );

	WRITE_LONG( data.encryptedDataLength );

	for ( unsigned int i = 0; i < data.encryptedDataLength; i++ )
		WRITE_BYTE( data.encryptedData[i] );

	WRITE_LONG( SERVER_CRYPTO_DIGEST_SIZE );

	for ( unsigned int i = 0; i < SERVER_CRYPTO_DIGEST_SIZE; i++ )
		WRITE_BYTE( data.encryptedDigest[i] );

	MESSAGE_END();
	return true;
}
