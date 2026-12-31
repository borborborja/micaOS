#pragma once
#include "node_protocol.h"
#include "speech_languages.h"

namespace Mica::Node {
// Talk's transcription relay accepts mono G.711 µ-law at 8 kHz.
// Only the current push-to-talk clip is held, never in the recorder store.
constexpr unsigned voiceRate=8000,voiceSeconds=15;
constexpr size_t voiceLimit=voiceRate*voiceSeconds;
inline uint8_t uLaw(int value){
  const int mask=value<0?0x7f:0xff;
  if(value<0)value=-value;
  value=(value>32635?32635:value)+132;
  int exponent=7;
  while(exponent && !(value&(1<<(7+exponent))))--exponent;
  return uint8_t(mask^((exponent<<4)|((value>>(exponent+3))&15)));
}
struct Clip {
  uint8_t audio[voiceLimit]={};
  size_t used=0;
  unsigned phase=0;
  int sum=0;
  uint16_t consume(const int16_t *stereo,size_t frames){
    uint32_t level=0;
    for(size_t i=0;i<frames && used<sizeof(audio);i++){
      int sample=(int(stereo[2*i])+int(stereo[2*i+1]))/2;
      level+=unsigned(sample<0?-sample:sample);
      sum+=sample;
      if(++phase==3){
        audio[used++]=uLaw(sum/3);
        phase=0;sum=0;
      }
    }
    return frames?uint16_t(level/frames):0;
  }
};
enum class SpeechResult : uint8_t { More, Text, Empty, Audio, Failed };
struct Dictation {
  enum State : uint8_t { Off, Create, Upload, Drain, Synthesize } state=Off;
  static constexpr size_t slice=6000;
  // Talk RPCs use sessionId. Broadcasts use transcriptionSessionId,
  // including the ready event that may arrive before the create reply.
  char sid[128]={},eventId[128]={},text[MaxQuestion+1]={};
  char chunk[8500]={};
  size_t offset=0;
  const Clip *clip=nullptr;
  bool ready=false,waiting=false;
  unsigned sequence=0;
  void reset(){sodium_memzero(this,sizeof(*this));}
  ~Dictation(){reset();}
  template<class Stream> bool start(Stream &wire,const Clip &recording,const char *session=sessionKey,Speech::Languages languages={}){
    reset();
    if(!languages.valid() || recording.used<voiceRate/4 || recording.used>voiceLimit)return false;
    clip=&recording;
    state=Create;
    snprintf(chunk,sizeof(chunk),"{\"type\":\"req\",\"id\":\"dictate\",\"method\":\"talk.session.create\","
      "\"params\":{\"mode\":\"transcription\",\"sessionKey\":\"%s\","
      "\"transport\":\"gateway-relay\",\"brain\":\"none\",\"language\":\"%s\"}}",session,languages.code());
    return wire.send(chunk);
  }
  template<class Stream> bool synthesize(Stream &wire,const char *answer){
    reset();
    // Bound speech cost and memory. The entire reply stays readable.
    char brief[360]={};
    append(brief,sizeof(brief),answer);
    cJSON *item=cJSON_CreateString(brief);
    if(!item)return false;
    char *escaped=cJSON_PrintUnformatted(item);
    cJSON_Delete(item);
    if(!escaped)return false;
    state=Synthesize;
    int n=snprintf(chunk,sizeof(chunk),"{\"type\":\"req\",\"id\":\"speak\",\"method\":\"talk.speak\","
      "\"params\":{\"text\":%s}}",escaped);
    cJSON_free(escaped);
    return n>0 && size_t(n)<sizeof(chunk) && wire.send(chunk);
  }
  template<class Stream> bool next(Stream &wire){
    if(!ready || waiting || state!=Upload)return true;
    if(!clip || offset>clip->used)return false;
    if(offset==clip->used){
      state=Drain;
      snprintf(chunk,sizeof(chunk),"{\"type\":\"req\",\"id\":\"close\",\"method\":\"talk.session.close\","
        "\"params\":{\"sessionId\":\"%s\"}}",sid);
      return wire.send(chunk);
    }
    const size_t n=clip->used-offset<slice?clip->used-offset:slice;
    size_t header=snprintf(chunk,sizeof(chunk),"{\"type\":\"req\",\"id\":\"mic-%u\","
      "\"method\":\"talk.session.appendAudio\",\"params\":{\"sessionId\":\"%s\",\"audioBase64\":\"",++sequence,sid);
    if(header+5>=sizeof(chunk) || !sodium_bin2base64(chunk+header,sizeof(chunk)-header-4,
       clip->audio+offset,n,sodium_base64_VARIANT_ORIGINAL))return false;
    strcat(chunk+header,"\"}}");
    offset+=n;waiting=true;
    const bool ok=wire.send(chunk);
    sodium_memzero(chunk,sizeof(chunk));
    return ok;
  }
  template<class Stream> SpeechResult event(Stream &wire,const cJSON *msg){
    const auto *p=field(msg,"payload");
    if(is(msg,"type","res")){
      const bool ok=cJSON_IsTrue(field(msg,"ok"));
      if(state==Create && is(msg,"id","dictate")){
        const char *session=value(p,"sessionId"),*id=value(p,"transcriptionSessionId");
        if(!*session)session=id;
        if(!*id)id=session;
        const auto *format=field(p,"audio");
        if(!ok || !identifier(session,sizeof(sid)) || !identifier(id,sizeof(eventId)) || !is(format,"inputEncoding","g711_ulaw") ||
           number(format,"inputSampleRateHz")!=voiceRate)return SpeechResult::Failed;
        strcpy(sid,session);
        state=Upload;
        ready=!strcmp(eventId,id);
        strcpy(eventId,id);
      }else if(state==Upload && waiting){
        char ack[24];snprintf(ack,sizeof(ack),"mic-%u",sequence);
        if(is(msg,"id",ack)){
          if(!ok)return SpeechResult::Failed;
          waiting=false;
        }
      }else if(state==Drain && is(msg,"id","close") && !ok)return SpeechResult::Failed;
      else if(state==Synthesize && is(msg,"id","speak"))return ok?SpeechResult::Audio:SpeechResult::Failed;
    }else if(is(msg,"type","event") && is(msg,"event","talk.event")){
      const char *id=value(p,"transcriptionSessionId");
      if(!*id)id=value(p,"sessionId");
      if(state==Create && is(p,"type","ready") && identifier(id,sizeof(eventId)))strcpy(eventId,id);
      if(!*sid || strcmp(eventId,id))return SpeechResult::More;
      if(is(p,"type","ready"))ready=true;
      else if(is(p,"type","transcript") && cJSON_IsTrue(field(p,"final"))){
        const char *part=value(p,"text");
        if(strlen(text)+strlen(part)+1>=sizeof(text))return SpeechResult::Failed;
        append(text,sizeof(text),part);
      }else if(is(p,"type","error"))return SpeechResult::Failed;
      else if(is(p,"type","close")){
        if(state!=Drain || !is(p,"reason","completed"))return SpeechResult::Failed;
        return text[0]?SpeechResult::Text:SpeechResult::Empty;
      }
    }
    return next(wire)?SpeechResult::More:SpeechResult::Failed;
  }
};
} // namespace Mica::Node
