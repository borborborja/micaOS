#pragma once
#include "screen_code.h"
#include <mbedtls/pkcs5.h>

namespace Mica::Screen {
// Fixed for screen record format v1. On the MCU we limit interactive
// retries independently. This is not a key for encrypting the partition.
inline bool kdf(const Digits &pin,const Salt &salt,Digest &key) {
  return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,pin,sizeof(pin),salt,sizeof(salt),
                                      24000,sizeof(key),key)==0;
}
}
