#pragma once
#include "node_note.h"
#include "node_audio.h"

namespace Mica::Node {
// One authenticated push-to-talk session with the Gateway's own voice
// provider. The assistant transcript is already a reply, never a new command.
struct Realtime {
  enum class Progress:uint8_t { More, Text, Play, Error };
  bool active=false,ready=false,spoken=false,ended=false;
  unsigned sequence=0;
  size_t offset=0;
  const PcmClip *clip=nullptr;
  char sid[128]={},relay[128]={},pending[32]={};
  char marks[8][24]={};
  char partial[MaxAnswer]={},question[MaxQuestion+1]={};
  uint64_t lastSeq=0;
  void reset(){sodium_memzero(this,sizeof(*this));}
  ~Realtime(){reset();}
  template<class Stream>
  bool start(Stream &wire,const PcmClip &pcm,bool sound,const char *session=sessionKey,Speech::Languages languages={}){
    reset();
    if(!languages.valid() || !pcm.realtime || !pcm.audibleLength())return false;
    clip=&pcm;spoken=sound;
    strcpy(pending,"live");
    char line[320];
    const int n=snprintf(line,sizeof(line),"{\"type\":\"req\",\"id\":\"live\",\"method\":\"talk.session.create\","
      "\"params\":{\"sessionKey\":\"%s\",\"mode\":\"realtime\",\"transport\":\"gateway-relay\",\"brain\":\"agent-consult\",\"language\":\"%s\"}}",session,languages.code());
    active=n>0 && size_t(n)<sizeof(line) && wire.send(line);
    return active;
  }
  template<class Stream> void close(Stream &wire){
    if(*sid){
      char line[288];
      snprintf(line,sizeof(line),"{\"type\":\"req\",\"id\":\"end-live\",\"method\":\"talk.session.close\","
        "\"params\":{\"sessionId\":\"%s\"}}",sid);
      wire.send(line);
    }
    reset();
  }
  template<class Stream> bool next(Stream &wire,char *chunk,size_t cap){
    // Leave enough silence for end-of-speech detection. Only one append
    // can be in flight, so an ACK cannot advance a different recording.
    constexpr size_t tail=57600, slice=6000;
    if(!ready || *pending || !clip || offset>=clip->used+tail)return true;
    const bool silence=offset>=clip->used;
    size_t n=(silence?clip->used+tail:clip->used)-offset;
    if(n>slice)n=slice;
    snprintf(pending,sizeof(pending),"live-%u",++sequence);
    int prefix=snprintf(chunk,cap,"{\"type\":\"req\",\"id\":\"%s\",\"method\":\"talk.session.appendAudio\","
      "\"params\":{\"sessionId\":\"%s\",\"audioBase64\":\"",pending,sid);
    if(prefix<=0 || size_t(prefix)+4*((n+2)/3)+5>cap)return false;
    if(silence){
      // Both tail and slice are exact multiples of three zero bytes.
      memset(chunk+prefix,'A',4*(n/3));chunk[prefix+4*(n/3)]=0;
    }else if(!sodium_bin2base64(chunk+prefix,cap-prefix,clip->data+offset,n,sodium_base64_VARIANT_ORIGINAL))
      return false;
    strcat(chunk+prefix,"\"}}");offset+=n;
    const bool ok=wire.send(chunk);
    sodium_memzero(chunk,cap);
    return ok;
  }
  Progress result(char *reply){
    if(!ended)return Progress::Error;
    if(!*reply)append(reply,MaxAnswer,partial);
    if(spoken && Speaker::prepared())return Progress::Play;
    return *reply?Progress::Text:Progress::Error;
  }
  // audioDone can precede both the last append and mark receipts.
  // Leave the session open until outstanding requests have settled.
  Progress settled(char *reply){
    if(!ended || *pending)return Progress::More;
    for(auto &id:marks)if(*id)return Progress::More;
    return result(reply);
  }
  template<class Stream>
  Progress receive(Stream &wire,const cJSON *msg,char *chunk,size_t cap,char *reply){
    const auto *p=field(msg,"payload");
    if(is(msg,"type","res")){
      for(auto &id:marks)if(*id && is(msg,"id",id)){
        *id=0;return settled(reply);
      }
      if(!*pending || !is(msg,"id",pending))return Progress::More;
      pending[0]=0;
      if(ended)return settled(reply);
      if(!cJSON_IsTrue(field(msg,"ok")))return Progress::Error;
      if(!*sid){
        const auto *format=field(p,"audio");
        const char *session=value(p,"sessionId"),*events=value(p,"relaySessionId");
        if(!*events)events=session;
        if(!identifier(session,sizeof(sid)) || !identifier(events,sizeof(relay)))return Progress::Error;
        strcpy(sid,session);
        if(!is(format,"inputEncoding","pcm16") || number(format,"inputSampleRateHz")!=24000 ||
           !is(format,"outputEncoding","pcm16") || number(format,"outputSampleRateHz")!=24000)return Progress::Error;
        ready=!strcmp(relay,events);
        strcpy(relay,events);
      }
    }else if(is(msg,"type","event") && is(msg,"event","talk.event")){
      const char *id=value(p,"relaySessionId");
      const auto *event=field(p,"talkEvent");
      const bool start=is(p,"type","ready") || is(event,"type","session.ready");
      if(!*sid){
        if(start && identifier(id,sizeof(relay)))strcpy(relay,id);
        return Progress::More;
      }
      if(strcmp(relay,id))return Progress::More;
      uint64_t seq=number(event,"seq");
      if(seq && seq<=lastSeq)return Progress::More;
      if(seq)lastSeq=seq;
      if(start)ready=true;
      if(is(p,"type","close") || is(event,"type","session.closed")){
        sid[0]=0;return result(reply);
      }
      if(is(p,"type","error") || is(event,"type","session.error"))return result(reply);
      if(ended)return Progress::More;
      if(is(p,"type","clear")){
        partial[0]=reply[0]=0;
        Speaker::stop();
      }else if(is(p,"type","transcript") && is(p,"role","user") && cJSON_IsTrue(field(p,"final"))){
        const char *part=value(p,"text");
        if(*part){question[0]=0;append(question,sizeof(question),part);}
      }else if(is(p,"type","transcript") && is(p,"role","assistant")){
        const char *part=value(p,"text");
        if(cJSON_IsTrue(field(p,"final"))){
          if(*part){reply[0]=0;append(reply,MaxAnswer,part);}
        }else if(*part){
          if(!strncmp(part,partial,strlen(partial)))partial[0]=0;
          append(partial,sizeof(partial),part,false);
        }
      }else if(is(p,"type","audio") && spoken){
        if(!Speaker::live(value(p,"audioBase64"))){
          spoken=false;Speaker::stop();
        }
      }else if(is(p,"type","mark")){
        const char *name=value(p,"markName");
        if(identifier(name,200)){
          char *mark=nullptr;
          for(auto &nameId:marks)if(!*nameId){mark=nameId;break;}
          if(!mark)return Progress::Error;
          snprintf(mark,sizeof(marks[0]),"mark-%u",++sequence);
          int n=snprintf(chunk,cap,"{\"type\":\"req\",\"id\":\"%s\",\"method\":\"talk.session.acknowledgeMark\","
            "\"params\":{\"sessionId\":\"%s\",\"markName\":\"%s\"}}",mark,sid,name);
          if(n<=0 || size_t(n)>=cap || !wire.send(chunk))return Progress::Error;
        }
      }
      if(is(p,"type","audioDone") || is(event,"type","turn.ended")){
        ended=true;return settled(reply);
      }
    }
    return next(wire,chunk,cap)?Progress::More:Progress::Error;
  }
};
} // namespace Mica::Node
