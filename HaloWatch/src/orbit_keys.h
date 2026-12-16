#pragma once
#include "orbit.h"
#include <mbedtls/ecdh.h>
#include <mbedtls/sha256.h>
#include <mbedtls/platform_util.h>

namespace Orbit {
struct Key {
  using Random = int(*)(void *,unsigned char *,size_t);
  mbedtls_ecp_group group{};
  mbedtls_mpi priv{};
  Hello hello{};
  Random rng;
  explicit Key(Random generate) : rng(generate) {
    mbedtls_ecp_group_init(&group);
    mbedtls_mpi_init(&priv);
  }
  Key(const Key &)=delete;
  Key &operator=(const Key &)=delete;
  ~Key() { clear(); }
  void clear() {
    mbedtls_mpi_free(&priv);
    mbedtls_ecp_group_free(&group);
    hello=Hello{};
    mbedtls_ecp_group_init(&group);
    mbedtls_mpi_init(&priv);
  }
  bool begin() {
    clear();
    mbedtls_ecp_point pub;
    mbedtls_ecp_point_init(&pub);
    size_t written=0;
    const bool ok=!mbedtls_ecp_group_load(&group,MBEDTLS_ECP_DP_CURVE25519) &&
        !mbedtls_ecdh_gen_public(&group,&priv,&pub,rng,nullptr) &&
        !mbedtls_ecp_point_write_binary(&group,&pub,MBEDTLS_ECP_PF_UNCOMPRESSED,&written,hello.key,32) &&
        written==32 && hello.valid();
    mbedtls_ecp_point_free(&pub);
    return ok;
  }
  // An ephemeral shared secret for this game only. Mix in both public keys
  // in canonical order. Compare the code on both displays before accepting.
  bool pair(const Hello &other,Match &match,uint8_t lmk[16],uint32_t &code) {
    const int order=memcmp(hello.key,other.key,32);
    if (!order || !hello.valid() || !other.valid()) return false;
    mbedtls_ecp_point pub;
    mbedtls_mpi shared;
    mbedtls_ecp_point_init(&pub);
    mbedtls_mpi_init(&shared);
    uint8_t transcript[104]={'M','i','c','a','O','r','b',1}, digest[32]{};
    memcpy(transcript+8,order<0?hello.key:other.key,32);
    memcpy(transcript+40,order<0?other.key:hello.key,32);
    const bool ok=!mbedtls_ecp_point_read_binary(&group,&pub,other.key,32) &&
        !mbedtls_ecp_check_pubkey(&group,&pub) &&
        !mbedtls_ecdh_compute_shared(&group,&shared,&pub,&priv,rng,nullptr) &&
        mbedtls_mpi_cmp_int(&shared,0)!=0 &&
        !mbedtls_mpi_write_binary_le(&shared,transcript+72,32) &&
        !mbedtls_sha256(transcript,sizeof(transcript),digest,0);
    if (ok) {
      memcpy(lmk,digest,16);
      memcpy(match.ticket,digest+16,8);
      memcpy(&code,digest+24,4);
      code%=1000000;
      match.host=order<0;
    }
    mbedtls_platform_zeroize(transcript,sizeof(transcript));
    mbedtls_platform_zeroize(digest,sizeof(digest));
    mbedtls_mpi_free(&shared);
    mbedtls_ecp_point_free(&pub);
    return ok;
  }
};
}
