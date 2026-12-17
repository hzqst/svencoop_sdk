#ifndef SERVERCRYPTDATA_H
#define SERVERCRYPTDATA_H

// The player cache and temporary recipient messages each own their buffers.
struct servercryptdata_t
{
	servercryptdata_t() = default;
	servercryptdata_t( const servercryptdata_t & ) = delete;
	servercryptdata_t &operator=( const servercryptdata_t & ) = delete;
	~servercryptdata_t() { Clear(); }

	void Clear();

	unsigned int   plainLength = 0;
	unsigned char  *iv = nullptr;
	unsigned int   ivLength = 0;
	unsigned char  *encryptedData = nullptr;
	unsigned int   encryptedDataLength = 0;
	unsigned char  *encryptedDigest = nullptr;
};

#endif
