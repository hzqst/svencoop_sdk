#ifndef CSERVERCRYPTO_H
#define CSERVERCRYPTO_H

#include "../external/cryptopp/gcm.h"
#include "../external/cryptopp/aes.h"
#include "../external/cryptopp/sha.h"
#include "../external/cryptopp/osrng.h"
#include "../external/cryptopp/secblock.h"

struct edict_s;

enum
{
	SERVER_CRYPTO_DIGEST_SIZE = 32,
	SERVER_CRYPTO_TAG_SIZE = 12
};

struct servercryptdata_t
{
	unsigned int   plainLength;
	unsigned char  *iv;
	unsigned int   ivLength;
	unsigned char  *encryptedData;
	unsigned int   encryptedDataLength;
	unsigned char  *encryptedDigest;
};

class CServerCrypto
{
public:
	void Digest( unsigned char output[SERVER_CRYPTO_DIGEST_SIZE], const unsigned char *data, unsigned int length );
	bool Encrypt( servercryptdata_t &data, const unsigned char *plain, unsigned int length,
	              const unsigned char *key, unsigned int keyLength );
	bool Decrypt( const servercryptdata_t &data, CryptoPP::SecByteBlock &plain,
	              const unsigned char *key, unsigned int keyLength );
	bool Recrypt( const servercryptdata_t &input, const unsigned char *keyIn, unsigned int keyInLength,
	              servercryptdata_t &output, const unsigned char *keyOut, unsigned int keyOutLength );
	void ClearCryptData( servercryptdata_t &data );
	bool SendCryptData( const servercryptdata_t &data, int message, edict_s *recipient );

private:
	bool IsValidCryptData( const servercryptdata_t &data );

	CryptoPP::AutoSeededRandomPool            m_Random;
	CryptoPP::GCM<CryptoPP::AES>::Encryption  m_Encrypter;
	CryptoPP::GCM<CryptoPP::AES>::Decryption  m_Decrypter;
	CryptoPP::SHA256                          m_Digester;
};

#endif
