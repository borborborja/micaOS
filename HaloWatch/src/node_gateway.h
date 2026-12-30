#pragma once
#include "node_binding.h"
#include "node_speech.h"
#include "node_note.h"
#include "node_realtime.h"
#include "node_audio.h"
#include "agent_profiles.h"

namespace Mica::Node {
inline void uuid(char (&out)[37]){
  uint8_t bytes[16];
  randombytes_buf(bytes,sizeof(bytes));
  bytes[6]=(bytes[6]&15)|64;
  bytes[8]=(bytes[8]&63)|128;
  char hex[33];
  sodium_bin2hex(hex,sizeof(hex),bytes,sizeof(bytes));
  snprintf(out,sizeof(out),"%.8s-%.4s-%.4s-%.4s-%.12s",hex,hex+8,hex+12,hex+16,hex+20);
}

inline bool chatRequest(char *out,size_t cap,const char *run,const char *text,const char *session=sessionKey){
  if(!*text || strlen(text)>MaxQuestion || !identifier(run,37))return false;
  cJSON *item=cJSON_CreateString(text);
  if(!item)return false;
  char *escaped=cJSON_PrintUnformatted(item);
  cJSON_Delete(item);
  if(!escaped)return false;
  int n=snprintf(out,cap,"{\"type\":\"req\",\"id\":\"ask\",\"method\":\"chat.send\",\"params\":{"
    "\"sessionKey\":\"%s\",\"message\":%s,\"deliver\":false,\"timeoutMs\":80000,\"idempotencyKey\":\"%s\"}}",
    session,escaped,run);
  cJSON_free(escaped);
  return n>0 && size_t(n)<cap;
}

// No shell, sensors, settings, personal data or generic RPC forwarding.
// Even an approved gateway can ask this node for only static device info.
inline bool infoReply(char *out,size_t cap,const cJSON *p,const char *deviceId){
  const char *request=value(p,"id");
  if(!identifier(request,128) || !is(p,"nodeId",deviceId))return false;
  const char *result=is(p,"command","device.info")?
    "\"ok\":true,\"payloadJSON\":\"{\\\"platform\\\":\\\"esp32\\\",\\\"deviceFamily\\\":\\\"esp32\\\","
      "\\\"modelIdentifier\\\":\\\"Mica\\\",\\\"systemName\\\":\\\"micaOS\\\"}\"":
    "\"ok\":false,\"error\":{\"code\":\"UNAVAILABLE\",\"message\":\"Unsupported command\"}";
  int n=snprintf(out,cap,"{\"type\":\"req\",\"id\":\"info-%s\",\"method\":\"node.invoke.result\","
      "\"params\":{\"id\":\"%s\",\"nodeId\":\"%s\",%s}}",request,request,deviceId,result);
  return n>0 && size_t(n)<cap;
}
enum class Step : uint8_t { Closed, Challenge, Hello, Open };
enum class Result : uint8_t { Idle, Ready, Answer, Failed, Denied, Dropped, BadTLS,
                             Transcript, NoTranscript, NoSpeech, Play, TextOnly };

// Each socket has one owner. Direct chat is opened on demand, closed after
// the turn, and never retransmitted after an interrupted send.
template<class Stream> class Gateway {
  Stream wire;
  Channel ch;
  Step step=Step::Closed;
  uint32_t last=0;
  char session[64]="agent:main:mica";
 public:
  char run[37]={};
  explicit Gateway(Channel channel):ch(channel){}
  bool target(const Agents::Profiles &p){
    return ch==Channel::Chat && closed() && p.session(session);
  }
  bool ready() const {return step==Step::Open;}
  bool closed() const {return step==Step::Closed;}
  void stop(){
    wire.close();
    step=Step::Closed;
    run[0]=0;
  }
  Result start(const Record &r,uint32_t now){
    stop();
    Endpoint endpoint;
    if(!r.enabled || !r.paired() || !endpoint.parse(r.url) || (ch==Channel::Chat && !r.chat[0]))return Result::Denied;
    if(!wire.open(endpoint)){stop();return Result::BadTLS;}
    step=Step::Challenge;last=now;
    return Result::Idle;
  }
  bool sendQuestion(const char *text,char *scratch,size_t cap){
    if(!ready() || ch!=Channel::Chat || run[0])return false;
    uuid(run);
    return chatRequest(scratch,cap,run,text,session) && wire.send(scratch);
  }
  template<class Allowed> bool note(Dictation &memory,PcmClip &clip,Allowed allowed){
    if(!ready() || ch!=Channel::Chat || run[0])return false;
    uuid(run);
    const bool sent=sendNote(wire,run,clip,memory.chunk,sizeof(memory.chunk),allowed,session);
    memory.reset();
    if(!sent)stop();
    return sent;
  }
  bool dictate(Dictation &dictation,const Clip &clip){
    return ch==Channel::Chat && ready() && !*run && dictation.start(wire,clip,session);
  }
  bool realtime(Realtime &live,const PcmClip &clip,bool spoken){
    return ch==Channel::Chat && ready() && !*run && live.start(wire,clip,spoken,session);
  }
  void closeVoice(Realtime &live){
    if(live.active && ready())live.close(wire);
    else live.reset();
  }
  bool speak(Dictation &dictation,const char *text){
    run[0]=0;
    return ch==Channel::Chat && ready() && dictation.synthesize(wire,text);
  }
  void cancel(){
    if(!run[0] || !ready())return;
    char line[256];
    snprintf(line,sizeof(line),"{\"type\":\"req\",\"id\":\"stop\",\"method\":\"chat.abort\","
      "\"params\":{\"sessionKey\":\"%s\",\"runId\":\"%s\"}}",session,run);
    wire.send(line);
    run[0]=0;
  }
  Result read(Binding &binding,uint32_t now,char *scratch,size_t cap,char *reply,Dictation *speech=nullptr,
              Realtime *live=nullptr){
    if(closed())return Result::Dropped;
    const char *data=nullptr;
    int n=wire.read(data);
    if(n<0 || elapsed(now,last,ready()?85000:20000))return Result::Dropped;
    if(!n)return Result::Idle;
    Json doc(data);
    wire.clear();
    auto *msg=doc.p;
    if(!msg)return Result::Dropped;
    auto *p=field(msg,"payload");
    if(step==Step::Challenge){
      if(!is(msg,"type","event") || !is(msg,"event","connect.challenge"))return Result::Dropped;
      const bool sent=binding.device.connect(scratch,cap,binding.current,ch,nullptr,value(p,"nonce"),number(p,"ts")) &&
        wire.send(scratch);
      sodium_memzero(scratch,cap);
      if(!sent)return Result::Dropped;
      step=Step::Hello;
      last=now;
      return Result::Idle;
    }
    if(step==Step::Hello){
      if(!is(msg,"type","res") || !is(msg,"id","connect"))return Result::Idle;
      if(!cJSON_IsTrue(field(msg,"ok")) || !is(p,"type","hello-ok") ||
         (number(p,"protocol")!=3 && number(p,"protocol")!=4) ||
         !binding.refresh(ch,field(p,"auth")))return Result::Denied;
      step=Step::Open;
      last=now;
      return Result::Ready;
    }
    last=now;
    if(ch==Channel::Node){
      if(is(msg,"type","event") && is(msg,"event","node.invoke.request") &&
         infoReply(scratch,cap,p,binding.device.id) && !wire.send(scratch))return Result::Dropped;
    }else if(live && live->active && speech){
      switch(live->receive(wire,msg,speech->chunk,sizeof(speech->chunk),reply)){
        case Realtime::Progress::Text:return Result::Answer;
        case Realtime::Progress::Play:return Result::Play;
        case Realtime::Progress::Error:return Result::Failed;
        default:break;
      }
    }else if(speech && speech->state!=Dictation::Off){
      switch(speech->event(wire,msg)){
        case SpeechResult::Text:return Result::Transcript;
        case SpeechResult::Empty:return Result::NoSpeech;
        case SpeechResult::Audio:return Speaker::prepare(p)?Result::Play:Result::TextOnly;
        case SpeechResult::Failed:return speech->state==Dictation::Synthesize?Result::TextOnly:Result::NoTranscript;
        default:break;
      }
    }else if(*run){
      if(is(msg,"type","res") && is(msg,"id","ask") &&
         (!cJSON_IsTrue(field(msg,"ok")) || is(p,"status","rejected") || is(p,"status","error") ||
          (field(p,"runId") && !is(p,"runId",run))))return Result::Failed;
      if(assistant(msg,run,session)){
        if(is(p,"state","error") || is(p,"state","aborted"))return Result::Failed;
        if(is(p,"state","final"))
          return finalText(msg,run,reply,MaxAnswer,session)?Result::Answer:Result::Failed;
      }
    }
    return Result::Idle;
  }
};
} // namespace Mica::Node
