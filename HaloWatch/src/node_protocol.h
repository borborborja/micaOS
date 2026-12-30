#pragma once
// Shared by the watch's Wi-Fi client and the authenticated Pocket transport.
// No key generation, signing or device-token persistence is needed on Android.
#include <cJSON.h>
#include <sodium.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace Mica::Node {
constexpr size_t MaxLine=2048, MaxToken=192, MaxURL=162, MaxQuestion=1024, MaxAnswer=1400;
constexpr char sessionKey[]="agent:main:mica";
enum class Channel : uint8_t { Node, Chat };
enum class Route : uint8_t { Offline, Pocket, Wifi };

inline bool ascii(char c){
  return (c>='0'&&c<='9') || (c>='a'&&c<='z') || (c>='A'&&c<='Z');
}
inline bool identifier(const char *s,size_t limit=MaxToken){
  if(!s || !*s || strnlen(s,limit)>=limit)return false;
  for(;*s;s++)if(!ascii(*s) && *s!='-' && *s!='_' && *s!='.')return false;
  return true;
}
inline const char *literal(const cJSON *item){return cJSON_IsString(item)?item->valuestring:"";}
inline const cJSON *field(const cJSON *doc,const char *name){
  return cJSON_GetObjectItemCaseSensitive(doc,name);
}
inline const char *value(const cJSON *doc,const char *name){return literal(field(doc,name));}
inline bool is(const cJSON *doc,const char *name,const char *s){return !strcmp(value(doc,name),s);}
inline uint64_t number(const cJSON *doc,const char *name){
  const auto *v=field(doc,name);
  if(!cJSON_IsNumber(v) || !(v->valuedouble>0 && v->valuedouble<9007199254740992.))return 0;
  auto n=uint64_t(v->valuedouble);
  return double(n)==v->valuedouble?n:0;
}
inline bool has(const cJSON *list,const char *s){
  if(cJSON_IsArray(list)){
    const cJSON *item;
    cJSON_ArrayForEach(item,list)if(!strcmp(literal(item),s))return true;
  }
  return false;
}
inline bool safeShape(const char *text){
  if(!text)return false;
  unsigned depth=0;
  bool quoted=false;
  for(auto p=text;*p;++p){
    if(quoted && *p=='\\'){
      if(!*++p || !strncmp(p,"u0000",5))return false;
    }else if(*p=='"')quoted=!quoted;
    else if(!quoted){
      if(*p=='{' || *p=='['){if(++depth>24)return false;}
      if(*p=='}' || *p==']'){if(!depth--)return false;}
    }
  }
  return !quoted && !depth;
}
struct Json {
  cJSON *p;
  explicit Json(const char *text):p(safeShape(text)?cJSON_ParseWithOpts(text,nullptr,true):nullptr){}
  Json(const Json &)=delete;
  ~Json(){cJSON_Delete(p);}
};

// A single explicitly reviewed TLS origin. No userinfo, escapes, query,
// URL alternates or redirects. Keep this grammar aligned with SetupCode.java.
struct Endpoint {
  char host[96]={}, path[64]="/";
  uint16_t port=443;
  bool parse(const char *s){
    if(!s || strncmp(s,"wss://",6) || strnlen(s,MaxURL)>=MaxURL)return false;
    s+=6;
    size_t n=strcspn(s,":/");
    if(!n || n>=sizeof(host))return false;
    size_t label=0;
    for(size_t i=0;i<n;++i){
      char c=s[i];
      if(c=='.'){
        if(!label || s[i-1]=='-')return false;
        label=0;
      }else if((!ascii(c) && (c!='-' || !label)) || ++label>63)return false;
    }
    if(!label || s[n-1]=='-')return false;
    memcpy(host,s,n);host[n]=0;s+=n;
    port=443;
    if(*s==':'){
      unsigned p=0;
      ++s;
      if(*s=='0')return false;
      while(*s>='0' && *s<='9'){
        p=p*10+unsigned(*s++-'0');
        if(p>65535)return false;
      }
      if(!p)return false;
      port=p;
    }
    if(!*s)s="/";
    if(*s!='/' || strlen(s)>=sizeof(path) || strstr(s,"//") || strstr(s,".."))return false;
    for(const char *i=s;*i;i++)if(!ascii(*i) && !strchr("-_/.",*i))return false;
    strcpy(path,s);
    return true;
  }
};

struct Record {
  uint32_t version=1;
  uint8_t seed[32]={};     // Only stored in the dedicated watch NVS namespace.
  uint8_t peer[7]={};
  bool enabled=false;
  char url[MaxURL]={}, node[MaxToken]={}, chat[MaxToken]={};
  bool paired() const {
    Endpoint endpoint;
    return version==1 && !sodium_is_zero(seed,sizeof(seed)) && identifier(node) &&
      (!chat[0] || identifier(chat)) && endpoint.parse(url);
  }
  void clear(){sodium_memzero(this,sizeof(*this));}
};

struct Identity {
  char id[65]={}, key[44]={};
  bool derive(const uint8_t seed[32],uint8_t secret[64]){
    uint8_t pub[32],hash[32];
    if(crypto_sign_ed25519_seed_keypair(pub,secret,seed) || crypto_hash_sha256(hash,pub,sizeof(pub)))return false;
    return sodium_bin2hex(id,sizeof(id),hash,sizeof(hash)) &&
      sodium_bin2base64(key,sizeof(key),pub,sizeof(pub),sodium_base64_VARIANT_URLSAFE_NO_PADDING);
  }
  bool load(const Record &record){
    uint8_t secret[64];
    bool ok=derive(record.seed,secret);
    sodium_memzero(secret,sizeof(secret));
    return ok;
  }

  // OpenClaw v3 signs an exact pipe-separated value. The challenge timestamp
  // is the gateway's, not a local estimate. Never sign arbitrary bytes or
  // scopes supplied by the relay. The same key signs both roles.
  bool connect(char *out,size_t cap,const Record &rec,Channel ch,const char *bootstrap,
               const char *nonce,uint64_t ts){
    const bool chat=ch==Channel::Chat;
    const char *token=bootstrap?bootstrap:(chat?rec.chat:rec.node);
    if(!identifier(token) || !identifier(nonce,129) ||
       ts<1600000000000ULL || ts>4200000000000ULL || sodium_is_zero(rec.seed,sizeof(rec.seed)))return false;
    const char *mode=chat?"cli":"node", *role=chat?"operator":"node", *client=chat?"gateway-client":"node-host";
    char payload[576],sig[87];
    uint8_t secret[64],raw[64];
    const bool ready=derive(rec.seed,secret);
    const int len=snprintf(payload,sizeof(payload),"v3|%s|%s|%s|%s|%s|%llu|%s|%s|esp32|esp32",
      id,client,mode,role,chat?"operator.read,operator.write":"",(unsigned long long)ts,token,nonce);
    const bool signedOk=ready && len>0 && size_t(len)<sizeof(payload) &&
      !crypto_sign_ed25519_detached(raw,nullptr,(const unsigned char *)payload,len,secret);
    sodium_memzero(secret,sizeof(secret));
    sodium_memzero(payload,sizeof(payload));
    if(!signedOk || !sodium_bin2base64(sig,sizeof(sig),raw,sizeof(raw),sodium_base64_VARIANT_URLSAFE_NO_PADDING))return false;
    const int n=snprintf(out,cap,
      "{\"type\":\"req\",\"id\":\"connect\",\"method\":\"connect\",\"params\":{"
      "\"minProtocol\":3,\"maxProtocol\":4,\"client\":{\"id\":\"%s\","
      "\"displayName\":\"Mica\",\"platform\":\"esp32\",\"deviceFamily\":\"esp32\","
      "\"version\":\"0.9.0\",\"mode\":\"%s\"},\"role\":\"%s\",\"scopes\":[%s],"
      "\"caps\":[\"hello-health-on-demand\",\"hello-presence-self\",\"hello-feature-catalog-v1\"%s],"
      "\"commands\":[%s],\"auth\":{\"%s\":\"%s\"},\"device\":{\"id\":\"%s\","
      "\"publicKey\":\"%s\",\"signature\":\"%s\",\"signedAt\":%llu,\"nonce\":\"%s\"}}}",
      client,mode,role,chat?"\"operator.read\",\"operator.write\"":"",chat?",\"chat-only-assistant-text\",\"tool-events\",\"compact-tool-events\",\"agent-kind\"":",\"device\"",
      chat?"":"\"device.info\"",bootstrap?"bootstrapToken":"deviceToken",token,id,key,sig,(unsigned long long)ts,nonce);
    return n>0 && size_t(n)<cap;
  }
};

// Adopt just the two device grants. A setup code is neither a reusable
// gateway credential nor a fallback when a device grant has been revoked.
inline bool chatScopes(const cJSON *scopes){
  return cJSON_IsArray(scopes) && cJSON_GetArraySize(scopes)==2 &&
     has(scopes,"operator.read") && has(scopes,"operator.write");
}
inline bool accept(Record &next,Channel channel,const cJSON *auth,bool setup){
  const bool chat=channel==Channel::Chat;
  if(!is(auth,"role",chat?"operator":"node"))return false;
  const char *token=value(auth,"deviceToken");
  if((*token && !identifier(token)) || (setup && !*token))return false;
  if(chat){
    if(!chatScopes(field(auth,"scopes")))return false;
    if(*token)strcpy(next.chat,token);
  }else{
    const auto *nodeScopes=field(auth,"scopes");
    if(nodeScopes && (!cJSON_IsArray(nodeScopes) || cJSON_GetArraySize(nodeScopes)))return false;
    if(*token)strcpy(next.node,token);
    if(setup){
      next.chat[0]=0;
      const auto *extra=field(auth,"deviceTokens");
      if(cJSON_IsArray(extra)){
        const cJSON *item;
        cJSON_ArrayForEach(item,extra){
          auto scopes=field(item,"scopes");
          if(is(item,"role","operator") && chatScopes(scopes) && identifier(value(item,"deviceToken"))){
            strcpy(next.chat,value(item,"deviceToken"));
            break;
          }
        }
      }
    }
  }
  return next.paired();
}

// Every message fits in a short sequence of ordered writes/notifications.
// A missing fragment, reconnect or timeout discards the entire partial line.
struct Fragments {
  char data[MaxLine]={};
  size_t used=0;
  uint32_t epoch=0,last=0;
  uint8_t seq=0;
  void reset(){sodium_memzero(data,used);used=0;seq=0;epoch=0;}
  enum Result { Invalid, More, Done };
  Result add(const void *p,size_t n,uint32_t link,uint32_t ms){
    const auto *bytes=static_cast<const uint8_t *>(p);
    if(!link || n<=2 || n>172 || bytes[0]!='#' || memchr(bytes+2,0,n-2)){reset();return Invalid;}
    const unsigned i=bytes[1]&127;
    if(!i){reset();epoch=link;}
    if(i!=seq || epoch!=link || (i && ms-last>5000) || n-2>=sizeof(data)-used){
      reset();return Invalid;
    }
    last=ms;
    memcpy(data+used,bytes+2,n-2);used+=n-2;data[used]=0;++seq;
    return (bytes[1]&128)?Done:More;
  }
};

inline bool assistant(const cJSON *event,const char *run,const char *session=sessionKey){
  const auto *p=field(event,"payload");
  return *run && is(event,"type","event") && is(event,"event","chat") &&
    is(p,"runId",run) && is(p,"sessionKey",session);
}
inline void append(char *dst,size_t cap,const char *text,bool separate=true){
  size_t off=strlen(dst),n=strlen(text);
  if(off+1>=cap || !n)return;
  if(off && separate)dst[off++]='\n';
  if(n>=cap-off){
    n=cap-off-1;
    while(n && (uint8_t(text[n])&0xc0)==0x80)--n;
  }
  memcpy(dst+off,text,n);
  dst[off+n]=0;
}
inline bool finalText(const cJSON *event,const char *run,char *dst,size_t cap,const char *session=sessionKey){
  const auto *p=field(event,"payload"), *message=field(p,"message"), *content=field(message,"content");
  if(!assistant(event,run,session) || !is(p,"state","final") || !is(message,"role","assistant"))return false;
  dst[0]=0;
  if(cJSON_IsArray(content)){
    const cJSON *part;
    cJSON_ArrayForEach(part,content)if(is(part,"type","text"))append(dst,cap,value(part,"text"));
  }else append(dst,cap,literal(content));
  return *dst;
}
} // namespace Mica::Node
