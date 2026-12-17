#pragma once
// Host transport for the unmodified device DAV adapter. Tests use a real
// loopback TLS server. Only this fixture buffers the request for libcurl.
#include <curl/curl.h>
#include <cassert>
#include <algorithm>
#include <cstdlib>
#include <string>
#include <map>
#include <cstring>

constexpr int ESP_OK=0,HTTP_METHOD_GET=0,HTTP_METHOD_PUT=3;
struct esp_http_client_config_t {
  const char *url;
  int method,timeout_ms,buffer_size,buffer_size_tx;
  void (*crt_bundle_attach)();
  bool disable_auto_redirect;
};
struct Handle {
  std::string url,bytes,response;
  std::map<std::string,std::string> headers;
  size_t position=0,expected=0;
  bool put=false;
  int status=0;
};
using esp_http_client_handle_t=Handle *;
inline auto esp_http_client_init(const esp_http_client_config_t *opts){
  assert(opts->disable_auto_redirect && opts->crt_bundle_attach && opts->timeout_ms>0);
  assert(!strncmp(opts->url,"https://127.0.0.1:",18));
  auto *h=new Handle();
  h->url=opts->url;h->put=opts->method==HTTP_METHOD_PUT;
  return h;
}
inline void esp_http_client_cleanup(Handle *h){delete h;}
inline int esp_http_client_set_header(Handle *h,const char *name,const char *value){
  h->headers[name]=value;return ESP_OK;
}
inline int esp_http_client_open(Handle *h,int length){
  assert(h->put==(length>0));
  assert(h->headers["Authorization"].find("Basic ")==0 && h->headers["Accept-Encoding"]=="identity");
  assert(!h->put || (h->headers["If-None-Match"]=="*" && !h->headers["Content-Type"].empty()));
  h->expected=length;return ESP_OK;
}
inline int esp_http_client_write(Handle *h,const char *data,size_t length){
  if(getenv("MICA_DROP_DAV") && h->bytes.size()>1024)return -1;
  unsigned n=unsigned(std::min(length,size_t(397)));
  h->bytes.append(data,n);
  return int(n);
}
inline size_t dataFromServer(char *buffer,size_t size,size_t n,void *arg){
  auto *response=static_cast<std::string *>(arg);
  if(response->size()+size*n>21000000)return 0;
  response->append(buffer,size*n);
  return size*n;
}
inline int esp_http_client_fetch_headers(Handle *h){
  assert(h->expected==h->bytes.size());
  CURL *c=curl_easy_init();assert(c);
  curl_slist *headers=nullptr;
  for(const auto &row:h->headers)
    headers=curl_slist_append(headers,(row.first+": "+row.second).c_str());
  headers=curl_slist_append(headers,"Expect:");
  curl_easy_setopt(c,CURLOPT_URL,h->url.c_str());
  curl_easy_setopt(c,CURLOPT_TIMEOUT,10L);
  curl_easy_setopt(c,CURLOPT_NOPROXY,"*");
  curl_easy_setopt(c,CURLOPT_HTTPHEADER,headers);
  curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
  curl_easy_setopt(c,CURLOPT_CAINFO,getenv("MICA_TEST_CA"));
  curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,dataFromServer);
  curl_easy_setopt(c,CURLOPT_WRITEDATA,&h->response);
  if(h->put){
    curl_easy_setopt(c,CURLOPT_CUSTOMREQUEST,"PUT");
    curl_easy_setopt(c,CURLOPT_POSTFIELDS,h->bytes.data());
    curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE,long(h->bytes.size()));
  }
  auto r=curl_easy_perform(c);
  long code=0;
  curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&code);
  h->status=int(code);
  curl_easy_cleanup(c);curl_slist_free_all(headers);
  return r==CURLE_OK?int(h->response.size()):-1;
}
inline int esp_http_client_get_status_code(Handle *h){return h->status;}
// Match IDF: the parser can receive the entire body during fetch_headers
// before the application has read a single byte of its cached data.
inline bool esp_http_client_is_complete_data_received(Handle *h){
  return h->response.size()<=1536 || h->position==h->response.size();
}
inline int esp_http_client_read(Handle *h,char *data,size_t length){
  const auto n=std::min({size_t(489),length,h->response.size()-h->position});
  memcpy(data,h->response.data()+h->position,n);
  h->position+=n;return int(n);
}
