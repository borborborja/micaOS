#include "node_binding.h"
#include "node_speech.h"
#include <cassert>
#include <string>
#include <iostream>

using namespace Mica::Node;

Record persisted;
bool failWrite=false;
bool store(const Record &r){if(failWrite)return false;persisted=r;return true;}
void bindingTests(){
  const uint8_t owner[7]={1,2,3,4,5,6,7},other[7]={1,4,5,6,7,8,9};
  const char *host="wss://server.example.test/",*code="one-use-setup-token-00000000";
  const uint32_t now=UINT32_MAX-900;
  Binding link(store);
  assert(!link.offer(host,code,500,owner,1,now));
  assert(link.offer(host,code,15000,owner,1,now));
  assert(!link.approve(link.review,2,now));
  assert(!link.approve(link.review^1,1,now));
  assert(link.expired(now+15000));
  assert(!link.approve(link.review,1,now+15000));
  link.drop();
  assert(link.offer(host,code,300000,owner,1,now));
  assert(!link.expired(now+89999) && link.expired(now+90000));
  assert(!link.approve(link.review,1,now+90000));
  link.drop();
  assert(link.offer(host,code,300000,owner,1,now));
  assert(link.approve(link.review,1,now+89999));
  assert(!link.expired(now+130000) && link.expired(now+300000));
  link.drop();
  link.current.clear();
  assert(link.offer(host,code,60000,owner,2,now));
  failWrite=true;
  assert(!link.approve(link.review,2,now));
  failWrite=false;
  assert(link.approve(link.review,2,now+1000) && !link.waiting());
  assert(!link.open(other,2,host) && !link.open(owner,3,host) && !link.open(owner,2,"wss://wrong.test/"));
  char request[MaxLine];
  auto challenge=[&](Channel channel,uint32_t rid){
    return link.sign(request,sizeof(request),channel,rid,"nonce-here",1811123456789,now+1020);
  };
  assert(!challenge(Channel::Chat,1) && challenge(Channel::Node,2));
  assert(!challenge(Channel::Node,3));
  Json node(R"({"role":"node","deviceToken":"local-node","scopes":[]})");
  Json chat(R"({"role":"operator","deviceToken":"local-chat","scopes":["operator.read","operator.write"]})");
  Json extra(R"({"role":"operator","deviceToken":"bad","scopes":["operator.read","operator.write","operator.admin"]})");
  Phase error=Phase::Empty;
  assert(!link.grant(Channel::Node,9,node.p,now+1030,error));
  assert(link.grant(Channel::Node,2,node.p,now+1030,error));
  assert(link.needsChat() && challenge(Channel::Chat,4));
  assert(!link.grant(Channel::Chat,4,extra.p,now+1040,error));
  assert(challenge(Channel::Chat,5) && link.grant(Channel::Chat,5,chat.p,now+1040,error));
  assert(link.chatUp && link.nodeUp && !link.enrolling());
  assert(!link.refresh(Channel::Chat,extra.p));
  assert(!strcmp(persisted.chat,"local-chat"));
  Binding restart(store);
  assert(restart.load(persisted) && !strcmp(restart.device.id,link.device.id));
  assert(restart.open(owner,4,host) && !restart.open(other,4,host));
  assert(restart.enable(false) && !restart.open(owner,4,host));
  assert(restart.enable(true) && restart.open(owner,5,host));
  assert(restart.forget() && !restart.current.paired() && sodium_is_zero(persisted.seed,32));
}
void speechTests(){
  assert(uLaw(0)==255 && uLaw(32767)==128 && uLaw(-32768)==0);
  Clip clip;
  int16_t block[960]={};
  for(int i=0;i<800;i++)assert(clip.consume(block,480)==0);
  assert(clip.used==120000 && clip.audio[0]==255 && clip.audio[119999]==255);
  assert(!safeShape("{\"name\":\"x\\u0000y\"}") && !safeShape("[[[[[[[[[[[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]]]]]]]]]]]"));
}

void sign(const Record &r,Channel ch,const char *setup){
  char out[MaxLine];
  Identity me;
  assert(me.connect(out,sizeof(out),r,ch,setup,"abc-def_123",1811123456789));
  Json msg(out);
  const auto *params=field(msg.p,"params"), *device=field(params,"device"), *auth=field(params,"auth");
  const bool chat=ch==Channel::Chat;
  assert(is(msg.p,"type","req") && is(msg.p,"method","connect"));
  assert(is(device,"id",me.id) && is(device,"publicKey",me.key));
  assert(is(auth,setup?"bootstrapToken":"deviceToken",setup?setup:chat?r.chat:r.node));
  assert(!field(auth,"token") && !field(auth,"password") && !field(device,"privateKey"));
  assert(cJSON_GetArraySize(field(params,"scopes"))==(chat?2:0));
  assert(cJSON_GetArraySize(field(params,"commands"))==(chat?0:1));
  assert(!strstr(out,"operator.admin"));
  unsigned char pub[32],sig[64],hash[32];
  char hex[65];
  auto decode=[](const char *v,uint8_t *dst,size_t cap){
    size_t n=0;
    assert(!sodium_base642bin(dst,cap,v,strlen(v),nullptr,&n,nullptr,sodium_base64_VARIANT_URLSAFE_NO_PADDING));
    assert(n==cap);
  };
  decode(value(device,"signature"),sig,sizeof(sig));
  decode(value(device,"publicKey"),pub,sizeof(pub));
  assert(!crypto_hash_sha256(hash,pub,sizeof(pub)));
  assert(!strcmp(me.id,sodium_bin2hex(hex,sizeof(hex),hash,sizeof(hash))));
  std::string plain=std::string("v3|")+me.id+"|"+
    (chat?"gateway-client|cli|operator|operator.read,operator.write":"node-host|node|node|")+"|1811123456789|"+
    (setup?setup:chat?r.chat:r.node)+"|abc-def_123|esp32|esp32";
  assert(!crypto_sign_verify_detached(sig,(const unsigned char *)plain.data(),plain.size(),pub));
  plain[0]='x';
  assert(crypto_sign_verify_detached(sig,(const unsigned char *)plain.data(),plain.size(),pub));
  assert(!me.connect(out,sizeof(out),r,ch,setup,"x|inject",1811123456789));
  assert(!me.connect(out,sizeof(out),r,ch,setup,"valid",4));
}
int main(){
  assert(sodium_init()>=0);
  bindingTests();
  speechTests();
  Endpoint url;
  assert(url.parse("wss://node.example.org") && url.port==443 && !strcmp(url.path,"/"));
  assert(url.parse("wss://gateway.example:18789/mica/") && url.port==18789 && !strcmp(url.host,"gateway.example"));
  for(auto s:{"ws://plain","http://rejected","wss://x@evil","wss://a.b?q","wss://a.b/x#y",
              "wss://a..b","wss://-a","wss://a-","wss://a:/","wss://a:0","wss://a:65536",
              "wss://a\"bad","wss://a//x","wss://a/../x","wss://a/a%25","wss://a/ bad"})assert(!url.parse(s));

  Record r;
  assert(!r.paired());
  randombytes_buf(r.seed,sizeof(r.seed));
  strcpy(r.url,"wss://example.test");
  Identity first,second;
  assert(first.load(r));
  sign(r,Channel::Node,"one-use");
  assert(!r.paired());
  Json hello(R"({"role":"node","deviceToken":"node-grant","deviceTokens":[{"role":"operator","deviceToken":"chat-grant","scopes":["operator.write","operator.read"]}]})");
  assert(accept(r,Channel::Node,hello.p,true) && r.paired());
  assert(second.load(r) && !strcmp(first.id,second.id));
  sign(r,Channel::Node,nullptr);
  sign(r,Channel::Chat,nullptr);
  Json bad(R"({"role":"node","deviceToken":"bad|token"})");
  assert(!accept(r,Channel::Node,bad.p,true));
  assert(!accept(r,Channel::Chat,hello.p,false));
  Json renew(R"({"role":"operator","deviceToken":"rotated","scopes":["operator.read","operator.write"]})");
  assert(accept(r,Channel::Chat,renew.p,false) && !strcmp(r.chat,"rotated"));
  Json admin(R"({"role":"node","deviceToken":"new","deviceTokens":[{"role":"operator","deviceToken":"admin","scopes":["operator.admin","operator.read","operator.write"]}]})");
  assert(accept(r,Channel::Node,admin.p,true) && !*r.chat);
  r.clear();
  assert(!r.paired() && sodium_is_zero(r.seed,sizeof(r.seed)));
  Fragments f;
  const char a[]={'#',0,'a','b'}, b[]={'#',char(0x81),'c'};
  assert(f.add(b,3,1,7)==Fragments::Invalid);
  assert(f.add(a,4,1,8)==Fragments::More);
  assert(f.add(b,3,2,9)==Fragments::Invalid);
  assert(f.add(a,4,2,10)==Fragments::More);
  assert(f.add(b,3,2,99)==Fragments::Done && !strcmp(f.data,"abc"));
  assert(f.add(a,4,2,100)==Fragments::More);
  assert(f.add(b,3,2,6000)==Fragments::Invalid);
  Json final(R"({"type":"event","event":"chat","payload":{"state":"final","sessionKey":"agent:main:mica","runId":"b","message":{"role":"assistant","content":[{"type":"thinking","text":"private"},{"type":"text","text":"Molt bé"}]}}})");
  char answer[32]={};
  assert(!finalText(final.p,"a",answer,sizeof(answer)));
  assert(finalText(final.p,"b",answer,sizeof(answer)) && !strcmp(answer,"Molt bé"));
  assert(finalText(final.p,"b",answer,8) && !strcmp(answer,"Molt b"));
  std::cout<<"Node identity, grants, routes, framing and chat isolation passed\n";
}
