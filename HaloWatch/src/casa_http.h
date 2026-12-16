#pragma once
#include "casa_link.h"
#include <cJSON.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>

// A bounded, single-origin Home Assistant REST client. No automatic
// redirects, reauthentication, retries of actions, state writes or toggles.
namespace Casa {
namespace Detail {
inline bool shape(const char *data,unsigned n) {
  // Bound recursive descent and the number of cJSON allocations even on
  // a reply containing a large attribute graph or malformed escaped keys.
  unsigned depth=0,items=0;
  bool quoted=false;
  for(unsigned i=0;i<n;++i) {
    const char c=data[i];
    if(!c)return false;
    if(quoted && c=='\\') {
      if(++i==n || !data[i] || (n-i>=5 && !memcmp(data+i,"u0000",5)))return false;
    } else if(c=='"')quoted=!quoted;
    else if(!quoted) {
      if((c=='[' || c=='{') && ++depth>10)return false;
      if(c==']' || c=='}'){if(!depth)return false;--depth;}
      if((c=='[' || c=='{' || c==',') && ++items>195)return false;
    }
  }
  return !quoted && !depth;
}
inline const cJSON *field(const cJSON *object,const char *name) {
  const cJSON *found=nullptr;
  if(cJSON_IsObject(object))for(auto *p=object->child;p;p=p->next) {
    if(p->string && !strcmp(p->string,name)) {
      if(found)return nullptr;
      found=p;
    }
  }
  return found;
}
inline Issue parse(const char *data,unsigned n,const char *entity,Value &out) {
  if(!shape(data,n))return Issue::Format;
  const char *end=nullptr;
  auto *root=cJSON_ParseWithLengthOpts(data,n,&end,false);
  if(!root)return Issue::Format;
  while(end<data+n && (*end==' ' || *end=='\r' || *end=='\n' || *end=='\t'))++end;
  const auto *id=field(root,"entity_id"),*state=field(root,"state");
  Issue issue=Issue::Format;
  if(end==data+n && cJSON_IsString(id) && !strcmp(id->valuestring,entity) && cJSON_IsString(state)) {
    const auto *s=state->valuestring;
    const auto len=strlen(s);
    if(!strcmp(s,"unavailable") || !strcmp(s,"unknown") || !len)issue=Issue::Unavailable;
    else if(len<sizeof(out.text) && Mica::watchText(s,len)) {
      strcpy(out.text,s);
      out.power=!strcmp(s,"on")?1:!strcmp(s,"off")?0:-1;
      const auto *unit=field(field(root,"attributes"),"unit_of_measurement");
      if(cJSON_IsString(unit)) {
        const auto size=strlen(unit->valuestring);
        if(size<sizeof(out.unit) && Mica::watchText(unit->valuestring,size))strcpy(out.unit,unit->valuestring);
      }
      issue=Issue::Ok;
    } else if(len>=sizeof(out.text))issue=Issue::Limit;
  }
  cJSON_Delete(root);
  return issue;
}
inline Issue status(int code,bool action) {
  if(code==200)return Issue::Ok;
  if(code==401 || code==403)return Issue::Access;
  if(code>=300 && code<400)return Issue::Redirect;
  if(code==404)return Issue::Missing;
  if(code==429)return Issue::Limit;
  return action?Issue::Unconfirmed:Issue::Server;
}
inline bool fatal(Issue issue) {
  switch(issue) {
    case Issue::Access:case Issue::Certificate:case Issue::Redirect:case Issue::Connect:
    case Issue::Memory:case Issue::Cancelled:case Issue::Unconfirmed:case Issue::Network:return true;
    default:return false;
  }
}
} // namespace Detail

struct Client {
  static constexpr unsigned maxReply=12288;
  Profile profile;
  Video::Feed *video=nullptr;
  char data[maxReply+1];
  bool (*stop)()=nullptr;
  bool cancelled()const{return stop && stop();}
  ~Client(){wipe(data,sizeof(data));if(video)video->drop();}
  Issue request(const Tile &tile,Value *value,int8_t desired=-1) {
    if(cancelled())return Issue::Cancelled;
    const auto &v=profile.view;
    const bool action=desired>=0;
    const auto *group=domain(tile.entity,action);
    if(tile.camera() || !group || (action && (!tile.control || desired>1)) || (!action && !value))return Issue::Access;
    char url[226],auth[tokenMax+9],path[100],body[96]{};
    if(action) {
      snprintf(path,sizeof(path),"/api/services/%s/turn_%s",group,desired?"on":"off");
      snprintf(body,sizeof(body),"{\"entity_id\":\"%s\"}",tile.entity);
    } else snprintf(path,sizeof(path),"/api/states/%s",tile.entity);
    snprintf(url,sizeof(url),"%s://%s:%u%s",v.tls?"https":"http",v.host,unsigned(v.port),path);
    esp_http_client_config_t options{};
    options.url=url;
    options.method=action?HTTP_METHOD_POST:HTTP_METHOD_GET;
    options.disable_auto_redirect=true;
    options.max_authorization_retries=-1;
    options.buffer_size_tx=1536;options.buffer_size=1536;
    options.timeout_ms=5200;
    if(v.tls) {
      if(v.custom)options.cert_pem=profile.ca;
      else options.crt_bundle_attach=esp_crt_bundle_attach;
    }
    auto http=esp_http_client_init(&options);
    if(!http)return Issue::Memory;
    auto finish=[&](Issue issue) {
      esp_http_client_cleanup(http);
      return issue;
    };
    snprintf(auth,sizeof(auth),"Bearer %s",profile.token);
    const bool authOk=esp_http_client_set_header(http,"Authorization",auth)==ESP_OK;
    wipe(auth,sizeof(auth));
    if(!authOk || esp_http_client_set_header(http,"Accept","application/json")!=ESP_OK ||
       esp_http_client_set_header(http,"Connection","close")!=ESP_OK ||
       (action && esp_http_client_set_header(http,"Content-Type","application/json")!=ESP_OK))return finish(Issue::Memory);
    const auto start=millis();
    const int size=int(strlen(body));
    if(esp_http_client_open(http,size)!=ESP_OK) {
      int code=0,flags=0;
      esp_http_client_get_and_clear_last_tls_error(http,&code,&flags);
      return finish(v.tls && (flags || code)?Issue::Certificate:Issue::Connect);
    }
    if(cancelled())return finish(Issue::Cancelled);
    // open()/write() is deliberately one attempt, including after a timeout.
    if(action && esp_http_client_write(http,body,size)!=size)return finish(Issue::Unconfirmed);
    const auto len=esp_http_client_fetch_headers(http);
    if(len<0)return finish(action?Issue::Unconfirmed:Issue::Connect);
    const auto result=Detail::status(esp_http_client_get_status_code(http),action);
    // The service returns a list of any states affected, possibly empty.
    // Only a new GET for the exact entity confirms what actually happened.
    if(result!=Issue::Ok || action)return finish(result);
    if(len>maxReply)return finish(Issue::Limit);
    unsigned n=0;
    while(n<maxReply) {
      if(cancelled())return finish(Issue::Cancelled);
      if(millis()-start>=9500)return finish(Issue::Connect);
      const auto got=esp_http_client_read(http,data+n,min(1024u,maxReply-n));
      if(got<0)return finish(Issue::Connect);
      if(!got)break;
      n+=unsigned(got);
      if(len>0 && n==len)break;
    }
    if(!esp_http_client_is_complete_data_received(http))return finish(n==maxReply?Issue::Limit:Issue::Connect);
    esp_http_client_cleanup(http);
    data[n]=0;
    return Detail::parse(data,n,tile.entity,*value);
  }
  Value read(unsigned which) {
    Value out;
    out.issue=which>=profile.view.count?Issue::Access:request(profile.view.tiles[which],&out);
    out.at=millis();
    return out;
  }
  Issue set(unsigned which,bool desired,Value &actual) {
    if(which>=profile.view.count || !profile.view.tiles[which].control ||
       actual.issue!=Issue::Ok || actual.power<0 || int(desired)==actual.power)return Issue::Access;
    // Do not act on a state that changed after the user opened the prompt.
    const auto previous=actual.power;
    actual=read(which);
    if(actual.issue!=Issue::Ok)return actual.issue;
    if(actual.power!=previous)return Issue::Stale;
    const auto result=request(profile.view.tiles[which],nullptr,int8_t(desired));
    if(result!=Issue::Ok) {
      if(result==Issue::Unconfirmed)actual.issue=result;
      return result;
    }
    for(unsigned i=0;i<3 && !cancelled();i++) {
      if(i)delay(i==1?300:700);
      actual=read(which);
      if(actual.issue==Issue::Ok && actual.power==int(desired))return Issue::Ok;
      if(actual.issue!=Issue::Ok)break;
    }
    actual.issue=Issue::Unconfirmed;
    return Issue::Unconfirmed;
  }
};
} // namespace Casa
