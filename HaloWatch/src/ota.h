#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <mica_trust.h>

namespace Mica::Update {
constexpr size_t headerLength=132;
inline uint32_t little(const uint8_t *p) {
  return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}
inline bool validRevision(uint32_t number) {
  return number<1000000000 && number%1000!=0;
}
// A release candidate may follow the test channel. A stable device only
// offers a later stable build over the network. The local portal still
// accepts an explicit, signed reinstall with the same revision.
inline bool newer(uint32_t offered,uint32_t current) {
  return validRevision(offered) && offered>current &&
         (current%1000!=999 || offered%1000==999);
}
template<size_t N> inline bool verifySignature(const uint8_t *p,const uint8_t (&der)[N]) {
  const uint32_t length=little(p+56);
  if (length<8 || length>72) return false;
  for (size_t i=60+length;i<headerLength;i++) if (p[i]) return false;
  uint8_t hash[32];
  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  bool ok=mbedtls_sha256(p,56,hash,0)==0 &&
          mbedtls_pk_parse_public_key(&key,der,N)==0 &&
          mbedtls_pk_can_do(&key,MBEDTLS_PK_ECDSA) &&
          mbedtls_pk_verify(&key,MBEDTLS_MD_SHA256,hash,sizeof(hash),p+60,length)==0;
  mbedtls_pk_free(&key);
  return ok;
}
// Verify the origin and minimum version before writing even the inactive slot.
// The signed header binds the board, the exact image size, SHA-256 and release.
inline bool authenticate(const uint8_t *p,size_t total) {
  if (!p || total<=headerLength || total>0x480000+headerLength ||
      memcmp(p,"MICA-S3-175C",12) || little(p+12)!=total-headerLength ||
      memcmp(p+48,"SIG2",4) || !validRevision(little(p+52)) || little(p+52)<Trust::minimum) return false;
  return verifySignature(p,Trust::publicKey);
}
}
