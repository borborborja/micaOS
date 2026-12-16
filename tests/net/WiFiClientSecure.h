#pragma once
// Use a real validating mbedTLS client with the S3's CA + host contract.
// All connects go to loopback in the test. Split headers and payloads to
// exercise the native incremental reader and use only TLS 1.2 for parity.
#include "Arduino.h"
#include <mbedtls/ssl.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/x509_crt.h>

class WiFiClientSecure {
  mbedtls_net_context net;
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context gen;
  mbedtls_ssl_context ssl;
  mbedtls_ssl_config config;
  mbedtls_x509_crt ca;
  bool live=false;
  unsigned part=0;
  size_t at=0,used=0;
  uint8_t input[4096];
public:
  WiFiClientSecure() {
    mbedtls_net_init(&net);
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&config);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&gen);
    mbedtls_x509_crt_init(&ca);
  }
  WiFiClientSecure(const WiFiClientSecure&)=delete;
  ~WiFiClientSecure(){
    stop();
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config);
    mbedtls_ctr_drbg_free(&gen);
    mbedtls_entropy_free(&entropy);
    mbedtls_x509_crt_free(&ca);
  }
  void setCACert(const char *pem) {
    assert(!mbedtls_x509_crt_parse(&ca,reinterpret_cast<const uint8_t *>(pem),strlen(pem)+1));
  }
  void setHandshakeTimeout(unsigned seconds){assert(seconds>=1);}
  bool connect(const char *host,uint16_t port,unsigned){
    const auto service=std::to_string(port);
    if(mbedtls_net_connect(&net,"127.0.0.1",service.c_str(),MBEDTLS_NET_PROTO_TCP))return false;
    assert(!mbedtls_ctr_drbg_seed(&gen,mbedtls_entropy_func,&entropy,nullptr,0));
    assert(!mbedtls_ssl_config_defaults(&config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT));
    mbedtls_ssl_conf_authmode(&config,MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&config,&ca,nullptr);
    mbedtls_ssl_conf_max_tls_version(&config,MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_rng(&config,mbedtls_ctr_drbg_random,&gen);
    assert(!mbedtls_ssl_setup(&ssl,&config));
    assert(!mbedtls_ssl_set_hostname(&ssl,host));
    mbedtls_ssl_set_bio(&ssl,&net,mbedtls_net_send,mbedtls_net_recv,mbedtls_net_recv_timeout);
    if(mbedtls_ssl_handshake(&ssl) || mbedtls_ssl_get_verify_result(&ssl)!=0)return false;
    assert(!mbedtls_net_set_nonblock(&net));
    mbedtls_ssl_set_bio(&ssl,&net,mbedtls_net_send,mbedtls_net_recv,nullptr);
    return live=true;
  }
  void stop(){
    if(live)mbedtls_ssl_close_notify(&ssl);
    live=false;
    mbedtls_net_free(&net);
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config);
    mbedtls_ctr_drbg_free(&gen);
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&config);
    mbedtls_ctr_drbg_init(&gen);
  }
  bool connected()const{return live;}
  int available(){
    if(!live)return 0;
    if(at==used){
      int n=mbedtls_ssl_read(&ssl,input,sizeof(input));
      if(n==MBEDTLS_ERR_SSL_WANT_READ||n==MBEDTLS_ERR_SSL_WANT_WRITE)return 0;
      if(n<=0){live=false;return 0;}
      at=0;used=size_t(n);
    }
    return int(used-at);
  }
  int read(uint8_t *dest, size_t n){
    n=min(n,used-at);
    if((part++%9)==0)n=min(n,size_t(1));
    else n=min(n,size_t(1301));
    memcpy(dest,input+at,n);
    at+=n;
    return int(n);
  }
  size_t write(const uint8_t *data,size_t length){
    if(!live)return 0;
    assert(length>=3 && length==3u+256u*data[1]+data[2]);
    for(unsigned attempt=0;attempt<30;attempt++){
      int n=mbedtls_ssl_write(&ssl,data,length);
      if(n>0)return size_t(n);
      if(n!=MBEDTLS_ERR_SSL_WANT_WRITE && n!=MBEDTLS_ERR_SSL_WANT_READ)break;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return 0;
  }
};
