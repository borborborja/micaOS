#include "node_gateway.h"
#include "node_realtime.h"
#include "conversation.h"
#include <vector>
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

namespace Mica::Node::Speaker {
void stop(){}
bool live(const char *){return false;}
bool prepared(){return false;}
}
void voiceTests(){
  using namespace Mica::Speech;
  for(int n=0;n<100;n++){
    const auto langs=Languages::unpack(n);
    const bool valid=n/10>=1 && n/10<=4 && n%10<=4 && n/10!=n%10;
    assert(langs.valid()==valid);
    char prompt[384];
    assert(quoteRequest(prompt,sizeof(prompt),langs)==valid);
    if(valid){
      assert(langs.pack()==n && strstr(prompt,langs.name(langs.primary)));
      assert(strstr(prompt,"[[q]]") && strstr(prompt,"[[/q]]"));
      assert(!strchr(prompt,'"') && !strchr(prompt,'\\'));
      if(langs.secondary)assert(strstr(prompt,langs.name(langs.secondary)));
    }
  }
  struct Wire {
    std::string data;
    int count=0;
    bool complete=false;
    bool part(const char *p,size_t n,bool first,bool last){
      assert(!complete && first==(count==0) && n && n<=8005);
      ++count;data.append(p,n);complete=last;
      return true;
    }
    bool send(const char *p){data=p;++count;return true;}
  };
  std::vector<uint8_t> buf(PcmClip::bytes(true));
  PcmClip clip;
  clip.start(buf.data(),false);
  int16_t block[962];
  for(int i=0;i<962;++i)block[i]=int16_t(i*193);
  char chunk[8500];
  Wire wire;
  auto allow=[](){return true;};
  assert(!sendNote(wire,"run",clip,chunk,sizeof(chunk),allow));
  for(int i=0;i<751;++i)clip.consume(block,481);
  assert(clip.full() && clip.used==480044);
  assert(!sendNote(wire,"a\"b",clip,chunk,sizeof(chunk),allow));
  assert(!sendNote(wire,"run",clip,chunk,8000,allow));
  assert(!wire.count);
  assert(!sendNote(wire,"run",clip,chunk,sizeof(chunk),[&](){return wire.count<3;}));
  assert(!wire.complete && wire.count==3 && sodium_is_zero((unsigned char *)chunk,sizeof(chunk)));
  wire={};
  assert(sendNote(wire,"run",clip,chunk,8006,allow,sessionKey,{1,2}));
  assert(wire.complete && wire.count==82);
  Json req(wire.data.c_str());
  const auto *params=field(req.p,"params"),*files=field(params,"attachments");
  assert(is(req.p,"method","chat.send") && is(params,"idempotencyKey","run") && is(params,"sessionKey",sessionKey));
  assert(cJSON_IsFalse(field(params,"deliver")) && cJSON_GetArraySize(files)==1);
  assert(strstr(value(params,"message"),"Català (ca) / Castellano (es)") &&
         strstr(value(params,"message"),"sense traduir") && !field(params,"language"));
  auto *file=cJSON_GetArrayItem(files,0);
  assert(is(file,"type","file") && is(file,"mimeType","audio/wav") && is(file,"fileName","mica.wav"));
  const char *content=value(file,"content");
  std::vector<uint8_t> decoded(480044);
  size_t used=0;
  assert(!sodium_base642bin(decoded.data(),decoded.size(),content,strlen(content),nullptr,&used,nullptr,sodium_base64_VARIANT_ORIGINAL));
  assert(used==clip.used && !memcmp(buf.data(),decoded.data(),used));
  assert(!memcmp(buf.data(),"RIFF",4) && !memcmp(buf.data()+8,"WAVEfmt ",8));
  assert(!memcmp(buf.data()+24,"\x80\x3e\0\0\0\x7d\0\0",8) && !memcmp(buf.data()+36,"data\0\x53\x07\0",8));
  clip.clear();
  assert(sodium_is_zero(buf.data(),buf.size()) && !clip.audibleLength());
  clip.start(buf.data(),true);
  for(int i=0;i<750;++i)clip.consume(block,480);
  assert(clip.full() && clip.used==720000 && !clip.wav());
  Realtime rt;
  wire={};
  char reply[MaxAnswer]={};
  using P=Realtime::Progress;
  auto take=[&](const char *s){
    Json msg(s);assert(msg.p);
    return rt.receive(wire,msg.p,chunk,sizeof(chunk),reply);
  };
  assert(rt.start(wire,clip,false,sessionKey,{2,1}));
  assert(wire.data.find("\"language\":\"es\"")!=std::string::npos);
  assert(take(R"({"type":"event","event":"talk.event","payload":{"relaySessionId":"relay","type":"ready"}})")==P::More);
  assert(take(R"({"type":"res","id":"live","ok":true,"payload":{"sessionId":"a","relaySessionId":"relay","audio":{"inputEncoding":"pcm16","outputEncoding":"pcm16","inputSampleRateHz":24000,"outputSampleRateHz":24000}}})")==P::More);
  assert(rt.offset==6000 && wire.count==2);
  assert(take(R"({"type":"res","id":"other","ok":true})")==P::More && rt.offset==6000);
  assert(take(R"({"type":"event","event":"talk.event","payload":{"relaySessionId":"different","type":"audioDone"}})")==P::More);
  assert(take(R"({"type":"event","event":"talk.event","payload":{"relaySessionId":"relay","role":"assistant","type":"transcript","text":"Un","talkEvent":{"seq":4}}})")==P::More);
  assert(take(R"({"type":"event","event":"talk.event","payload":{"relaySessionId":"relay","role":"assistant","type":"transcript","text":"X","talkEvent":{"seq":4}}})")==P::More);
  assert(take(R"({"type":"event","event":"talk.event","payload":{"relaySessionId":"relay","role":"assistant","type":"transcript","text":" dos","talkEvent":{"seq":5}}})")==P::More);
  assert(take(R"({"type":"event","event":"talk.event","payload":{"relaySessionId":"relay","type":"mark","markName":"played"}})")==P::More);
  assert(take(R"({"type":"event","event":"talk.event","payload":{"relaySessionId":"relay","type":"audioDone"}})")==P::More);
  assert(take(R"({"type":"res","id":"live-1","ok":true})")==P::More && rt.offset==6000);
  assert(take(R"({"type":"res","id":"mark-2","ok":true})")==P::Text);
  assert(!strcmp(reply,"Un dos"));
  rt.close(wire);
  assert(!rt.active && wire.data.find("talk.session.close")!=std::string::npos);
  clip.clear();assert(sodium_is_zero(buf.data(),buf.size()));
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
  assert(has(field(params,"caps"),"tool-events")==chat);
  assert(has(field(params,"caps"),"compact-tool-events")==chat);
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
void activityChecks(){
  Activity a;
  auto apply=[&](const char *id,const char *phase,const char *name,const char *session=sessionKey,const char *run="x"){
    char text[512];
    snprintf(text,sizeof(text),R"({"stream":"tool","runId":"%s","sessionKey":"%s","data":{"phase":"%s","name":"%s","toolCallId":"%s","args":"private","result":"private"}})",run,session,phase,name,id);
    Json packet(text);
    a.event(packet.p,"x",sessionKey);
  };
  apply("1","start","web_search","agent:gala:mica");
  apply("1","start","web_search",sessionKey,"y");
  assert(a.current==Task::None);
  Json phase(R"({"phase":"preparing_context"})");
  a.status(phase.p);assert(a.current==Task::Context);
  apply("1","start","web_search");assert(a.current==Task::Search);
  a.status(phase.p);assert(a.current==Task::Search);
  apply("2","start","read");assert(a.current==Task::Read);
  apply("1","result","web_search");assert(a.current==Task::Read);
  apply("2","end","read");assert(a.current==Task::Wait);
  apply("3","start","private");assert(a.current==Task::Tool);
  for(unsigned i=4;i<80;i++)apply(std::to_string(i).c_str(),"start","calendar");
  assert(a.count==4 && a.current==Task::Calendar);
}
void profilesAndHistory(){
  using namespace Mica::Conversation;
  using namespace Mica::Agents;
  Profiles p;
  char session[64];
  assert(p.valid() && p.session(session) && !strcmp(session,sessionKey) && !p.multiple());
  for(auto id:{"","-bad","_bad","Main","one:two","abc/main","test\n","agent:main:mica","òrbita"})
    assert(!validId(id));
  assert(validId("1_a-z") && validId(std::string(48,'a').c_str()) && !validId(std::string(49,'a').c_str()));
  strcpy(p.second,"main");assert(!p.valid());
  strcpy(p.second,"gala");assert(p.valid() && p.next()==1);
  p.current=1;assert(p.session(session) && !strcmp(session,"agent:gala:mica") && p.next()==0);
  p.provider=2;assert(!p.valid());p.alternate=7;
  p.current=p.next();assert(p.current==other && p.valid() && p.viaPhone() && !p.session(session) && !*session);
  p.revision=UINT32_MAX;p.advance();assert(p.revision==1);
  p.provider=7;assert(!p.valid());
  strcpy(p.third,"nova");p.provider=2;assert(!p.valid());
  p.provider=0;p.alternate=0;
  assert(p.valid() && p.enabled(2) && !p.viaPhone() && p.next()==0 &&
         p.session(session) && !strcmp(session,"agent:nova:mica"));
  strcpy(p.third,"gala");assert(!p.valid());
  strcpy(p.third,"main");assert(!p.valid());
  char quoted[128]="[[q]]  Quin dia és? \n[[/q]]\n Avui és dilluns.",question[32]{};
  assert(splitQuote(quoted,question,sizeof(question)) && !strcmp(question,"Quin dia és?") && !strcmp(quoted,"Avui és dilluns."));
  for(auto malformed:{"[[q]]partial","[[q]][[/q]] answer","[[q]]no answer[[/q]] ","answer[[/q]]"}){
    strcpy(quoted,malformed);
    assert(!splitQuote(quoted,question,sizeof(question)) && !strcmp(quoted,malformed));
  }
  Journal one,two;
  std::vector<uint8_t> a(one.bytes()),b(two.bytes()),disk(Archive::capacity);
  assert(!one.begin(nullptr) && one.begin(a.data()) && two.begin(b.data()));
  uint32_t version;
  Thread copy;
  assert(!one.snapshot(0,copy,version) && !one.changed());
  one.add(0,"missing","");one.add(0,"\xff","bad");one.add(destinations,"wrong","slot");
  assert(!one.changed());
  one.add(0,nullptr,"Sense\ntranscripció");
  assert(one.snapshot(0,copy,version) && !*copy.turns[0].question && !strcmp(copy.turns[0].reply,"Sense transcripció"));
  auto longText=std::string(1023,'x')+"🎧";
  auto longReply=std::string(1839,'y')+"à";
  for(unsigned j=0;j<slots;++j){
    for(unsigned i=0;i<depth+3;++i)
      one.add(j,("qüestió "+std::to_string(i)).c_str(),std::to_string(j).c_str());
    one.add(j,longText.c_str(),longReply.c_str());
    assert(one.snapshot(j,copy,version) && copy.count==depth && !strcmp(copy.turns[0].question,"qüestió 4"));
    assert(strlen(copy.turns[depth-1].question)==1023 && strlen(copy.turns[depth-1].reply)==1839);
  }
  auto used=one.save(disk.data(),version);
  assert(used<disk.size() && !two.restore(disk.data(),used-1) && !two.restore(disk.data(),used+1));
  disk[4]=depth+1;assert(!two.restore(disk.data(),used));disk[4]=depth;
  assert(two.restore(disk.data(),used) && !two.changed());
  one.clear(1);one.saved(version);
  assert(one.changed() && one.restore(disk.data(),used) && !one.count(1,version));
  for(unsigned j=0;j<slots;++j){
    assert(two.snapshot(j,copy,version) && copy.count==depth && copy.turns[0].reply[0]=='0'+int(j));
    assert(one.count(j,version)==(j==1?0:depth));
  }
  one.clear();assert(one.save(disk.data(),version)==4+slots);one.saved(version);assert(!one.changed());
  assert(!memcmp(disk.data(),"MCH1",4));
  two.identify(124);
  two.add(standalone,"Pregunta","Resposta");
  two.identify(124);
  used=two.save(disk.data(),version);
  assert(!memcmp(disk.data(),"MCH2",4));
  assert(!one.restore(disk.data(),used-1) && !one.restore(disk.data(),used+1));
  one.identify(124);
  assert(one.restore(disk.data(),used) && one.count(standalone,version)==1);
  one.identify(125);
  assert(!one.count(standalone,version) && one.count(0,version)==depth && one.changed());
  one.saved(version);
  assert(one.restore(disk.data(),used) && !one.count(standalone,version) && one.changed());
  assert(one.count(0,version)==depth && one.count(1,version)==depth);
  two.clear(standalone);
  assert(!two.count(standalone,version) && two.count(0,version)==depth);
  std::cout<<"Agent routes, voice quotes and isolated chat archives passed\n";
}
int main(){
  assert(sodium_init()>=0);
  activityChecks();profilesAndHistory();
  bindingTests();
  speechTests();
  voiceTests();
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
  assert(!finalText(final.p,"b",answer,sizeof(answer),"agent:gala:mica"));
  assert(finalText(final.p,"b",answer,sizeof(answer)) && !strcmp(answer,"Molt bé"));
  assert(finalText(final.p,"b",answer,8) && !strcmp(answer,"Molt b"));
  std::cout<<"Node identity, grants, routes, framing and chat isolation passed\n";
}
