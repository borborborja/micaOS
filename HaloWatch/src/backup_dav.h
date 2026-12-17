#pragma once
#include "backup_transfer.h"
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <mbedtls/base64.h>

namespace VoiceBackup {
// One short-lived authenticated connection per request. Never follow a
// redirect with a password, and never retry a rejected PUT without a guard.
class Dav {
  const Policy &policy;
  bool (*stop)();
  esp_http_client_handle_t client=nullptr;
  uint8_t block[1536];
  size_t used=0;
  bool authorize(){
    char pair[242],header[334]="Basic ";
    int length=snprintf(pair,sizeof(pair),"%s:%s",policy.login,policy.password);
    size_t written=0;
    bool ok=length>0 && size_t(length)<sizeof(pair) &&
      !mbedtls_base64_encode(reinterpret_cast<uint8_t *>(header)+6,sizeof(header)-6,
        &written,reinterpret_cast<uint8_t *>(pair),length) && written<sizeof(header)-6;
    if(ok){
      header[6+written]=0;
      ok=esp_http_client_set_header(client,"Authorization",header)==ESP_OK;
    }
    Casa::wipe(header,sizeof(header));Casa::wipe(pair,sizeof(pair));
    return ok;
  }
  void close(){
    if(client)esp_http_client_cleanup(client);
    client=nullptr;used=0;
  }
  bool open(const char *url,const char *type,uint32_t length){
    close();
    if(stop())return false;
    esp_http_client_config_t options{};
    options.url=url;
    options.method=type?HTTP_METHOD_PUT:HTTP_METHOD_GET;
    options.crt_bundle_attach=esp_crt_bundle_attach;
    options.timeout_ms=9500;
    options.disable_auto_redirect=true;
    options.buffer_size=1024;
    options.buffer_size_tx=1536;
    client=esp_http_client_init(&options);
    if(!client || !authorize() ||
       esp_http_client_set_header(client,"Connection","close")!=ESP_OK ||
       esp_http_client_set_header(client,"Cache-Control","no-cache, no-store")!=ESP_OK ||
       esp_http_client_set_header(client,"Accept-Encoding","identity")!=ESP_OK)return false;
    if(type && (esp_http_client_set_header(client,"If-None-Match","*")!=ESP_OK ||
                esp_http_client_set_header(client,"Content-Type",type)!=ESP_OK))return false;
    return !stop() && esp_http_client_open(client,int(length))==ESP_OK;
  }
  bool flush(){
    for(size_t pos=0;pos<used;){
      if(stop())return false;
      const int n=esp_http_client_write(client,reinterpret_cast<char *>(block+pos),used-pos);
      if(n<=0 || size_t(n)>used-pos)return false;
      pos+=n;
    }
    used=0;
    return true;
  }
  int headers(){
    if(stop() || esp_http_client_fetch_headers(client)<0)return -1;
    return esp_http_client_get_status_code(client);
  }
public:
  Dav(const Policy &p,bool (*cancelled)()):policy(p),stop(cancelled){}
  Dav(const Dav &)=delete;
  ~Dav(){close();Casa::wipe(block,sizeof(block));}
  int get(const char *url){return open(url,nullptr,0)?headers():-1;}
  int read(uint8_t *into,size_t n){
    if(stop())return -1;
    // fetch_headers can have received the entire object (especially the
    // marks) while the response body is still cached in the IDF client.
    return esp_http_client_read(client,reinterpret_cast<char *>(into),n);
  }
  bool complete(){return !stop() && esp_http_client_is_complete_data_received(client);}
  bool create(const char *url,const char *type,uint32_t bytes){return open(url,type,bytes);}
  bool write(const uint8_t *data,size_t bytes){
    while(bytes){
      const size_t n=bytes>sizeof(block)-used?sizeof(block)-used:bytes;
      memcpy(block+used,data,n);used+=n;bytes-=n;data+=n;
      if(used==sizeof(block) && !flush())return false;
    }
    return !stop();
  }
  int finish(){return flush()?headers():-1;}
};
} // namespace VoiceBackup
