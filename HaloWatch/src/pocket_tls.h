#pragma once
#include <mbedtls/ssl.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/platform_util.h>
#include <cstring>

// Mica and Pocket are the only two trust anchors. Certificates are exchanged
// (Android leaf in, watch SHA-256 out) over the existing authenticated bond.
// Neither discovery nor a first connection on a LAN can establish trust.
namespace Phone::Lan {
using Random=int (*)(void *,unsigned char *,size_t);
// A rotating discovery packet contains no stable identifier. The separate
// discovery key only filters announcements. TLS authenticates both peers.
inline bool beacon(uint8_t (&packet)[49],const uint8_t *key,uint32_t ip,Random random){
  memcpy(packet,"Mica!",5);
  for(unsigned i=0;i<4;i++)packet[5+i]=uint8_t(ip>>(24-8*i));
  const auto *sha=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  return key && sha && !random(nullptr,packet+9,8) &&
         !mbedtls_md_hmac(sha,key,32,packet,17,packet+17);
}
struct Identity {
  uint16_t keySize,certSize,clientSize;
  uint8_t key[144],cert[384],client[512];
  bool valid() const {
    return keySize && keySize<=sizeof(key) && certSize && certSize<=sizeof(cert) &&
           clientSize && clientSize<=sizeof(client);
  }
  bool pins(uint8_t *pair) const {
    return valid() && !mbedtls_sha256(client,clientSize,pair,0) &&
                      !mbedtls_sha256(cert,certSize,pair+32,0);
  }
  void clear(){mbedtls_platform_zeroize(this,sizeof(*this));}
};

inline bool issue(Identity &id,Random random,void *arg){
  mbedtls_pk_context pk;
  mbedtls_x509write_cert crt;
  mbedtls_pk_init(&pk);
  mbedtls_x509write_crt_init(&crt);
  const bool ok=[&](){
    if(mbedtls_pk_setup(&pk,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) ||
       mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(pk),random,arg))return false;
    const int size=mbedtls_pk_write_key_der(&pk,id.key,sizeof(id.key));
    if(size<=0)return false;
    id.keySize=size;
    memmove(id.key,id.key+sizeof(id.key)-size,size);
    mbedtls_platform_zeroize(id.key+size,sizeof(id.key)-size);
    uint8_t serial[16];
    if(random(arg,serial,sizeof(serial)))return false;
    serial[0]=(serial[0]&0x7f)|1;
    constexpr char name[]="CN=Mica";
    mbedtls_x509write_crt_set_md_alg(&crt,MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&crt,&pk);
    mbedtls_x509write_crt_set_issuer_key(&crt,&pk);
    if(mbedtls_x509write_crt_set_subject_name(&crt,name) ||
       mbedtls_x509write_crt_set_issuer_name(&crt,name) ||
       mbedtls_x509write_crt_set_serial_raw(&crt,serial,sizeof(serial)) ||
       mbedtls_x509write_crt_set_validity(&crt,"19700101000000","20991231235959") ||
       mbedtls_x509write_crt_set_basic_constraints(&crt,0,-1) ||
       mbedtls_x509write_crt_set_key_usage(&crt,MBEDTLS_X509_KU_DIGITAL_SIGNATURE))return false;
    const int bytes=mbedtls_x509write_crt_der(&crt,id.cert,sizeof(id.cert),random,arg);
    if(bytes<=0)return false;
    id.certSize=bytes;
    memmove(id.cert,id.cert+sizeof(id.cert)-bytes,bytes);
    return true;
  }();
  mbedtls_x509write_crt_free(&crt);
  mbedtls_pk_free(&pk);
  if(!ok)id.clear();
  return ok;
}

// Owned exclusively by the TLS task. A single client, no session tickets or
// cached sessions to outlive a revocation. mbedTLS accepts an exact locally
// trusted self-issued leaf. Also disallow all certificate chains below it.
struct Server {
  mbedtls_ssl_config config;
  mbedtls_ssl_context ssl;
  mbedtls_x509_crt server,client;
  mbedtls_pk_context key;
  Server(){
    mbedtls_ssl_config_init(&config);mbedtls_ssl_init(&ssl);
    mbedtls_x509_crt_init(&server);mbedtls_x509_crt_init(&client);mbedtls_pk_init(&key);
  }
  Server(const Server &)=delete;
  Server &operator=(const Server &)=delete;
  ~Server(){
    mbedtls_ssl_free(&ssl);mbedtls_ssl_config_free(&config);
    mbedtls_x509_crt_free(&server);mbedtls_x509_crt_free(&client);mbedtls_pk_free(&key);
  }
  static int exact(void *p,mbedtls_x509_crt *candidate,int depth,uint32_t *flags){
    const auto &leaf=static_cast<Server *>(p)->client.raw;
    if(depth!=0 || candidate->raw.len!=leaf.len || memcmp(candidate->raw.p,leaf.p,leaf.len))
      *flags|=MBEDTLS_X509_BADCERT_NOT_TRUSTED;
    return 0;
  }
  bool init(const Identity &id,Random random,void *arg){
    if(!id.valid() || mbedtls_pk_parse_key(&key,id.key,id.keySize,nullptr,0,random,arg) ||
       mbedtls_x509_crt_parse_der(&server,id.cert,id.certSize) ||
       mbedtls_x509_crt_parse_der(&client,id.client,id.clientSize) ||
       client.raw.len!=id.clientSize || !mbedtls_pk_can_do(&client.pk,MBEDTLS_PK_ECDSA) ||
       mbedtls_pk_get_bitlen(&client.pk)!=256 ||
       mbedtls_ssl_config_defaults(&config,MBEDTLS_SSL_IS_SERVER,MBEDTLS_SSL_TRANSPORT_STREAM,
                                  MBEDTLS_SSL_PRESET_DEFAULT))return false;
    mbedtls_ssl_conf_rng(&config,random,arg);
    mbedtls_ssl_conf_min_tls_version(&config,MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&config,MBEDTLS_SSL_VERSION_TLS1_2);
    static const int suites[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
    mbedtls_ssl_conf_ciphersuites(&config,suites);
    mbedtls_ssl_conf_authmode(&config,MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&config,&client,nullptr);
    mbedtls_ssl_conf_verify(&config,exact,this);
    mbedtls_ssl_conf_cert_req_ca_list(&config,MBEDTLS_SSL_CERT_REQ_CA_LIST_DISABLED);
    return !mbedtls_ssl_conf_own_cert(&config,&server,&key) && !mbedtls_ssl_setup(&ssl,&config);
  }
};
}
