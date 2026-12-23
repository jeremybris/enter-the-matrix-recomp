#pragma once
// SHA-1 alone, through kernel/crypto.cpp
#include "kernel/crypto.h"
struct BcryptSha1 {
    alignas(8) uint8_t ctx[128];
};
using BCRYPT_ALG_HANDLE = void*;
using BCRYPT_HASH_HANDLE = BcryptSha1*;
#define BCRYPT_SHA1_ALGORITHM L"SHA1"
inline int BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE* alg, const wchar_t*, const wchar_t*, unsigned) {
    *alg = alg;
    return 0;
}
inline int BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE, unsigned) { return 0; }
inline int BCryptCreateHash(BCRYPT_ALG_HANDLE, BCRYPT_HASH_HANDLE* hash, uint8_t*, unsigned, uint8_t*, unsigned, unsigned) {
    *hash = new BcryptSha1;
    crypto::ShaInit((*hash)->ctx);
    return 0;
}
inline int BCryptHashData(BCRYPT_HASH_HANDLE hash, uint8_t* data, unsigned size, unsigned) {
    crypto::ShaUpdate(hash->ctx, data, size);
    return 0;
}
inline int BCryptFinishHash(BCRYPT_HASH_HANDLE hash, uint8_t* digest, unsigned, unsigned) {
    crypto::ShaFinal(hash->ctx, digest);
    return 0;
}
inline int BCryptDestroyHash(BCRYPT_HASH_HANDLE hash) {
    delete hash;
    return 0;
}
