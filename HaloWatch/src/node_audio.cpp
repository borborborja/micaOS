#if defined(ARDUINO_ARCH_ESP32)
#include "node_audio.h"
#include "node_protocol.h"
#include "watch_audio.h"
#include "device.h"
#include <Arduino.h>
#include <atomic>
#include <new>
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DR_MP3_NO_SIMD
#include <dr_mp3.h>

namespace Mica::Node::Speaker {
namespace {
constexpr unsigned limit=WATCH_AUDIO_RATE*24;
struct Samples {
  int16_t mono[limit];
  unsigned used=0,phase=0;
  int previous=0;
  bool append(const int16_t *pcm,size_t n,unsigned rate,unsigned channels){
    if(rate<8000 || rate>48000 || (channels!=1 && channels!=2))return false;
    for(size_t i=0;i<n;i++,pcm+=channels){
      const int sample=channels==1?*pcm:(int(pcm[0])+int(pcm[1]))/2;
      if(!used)previous=sample;
      // Preserve timing across MP3 frame and sample-rate boundaries.
      while(phase<WATCH_AUDIO_RATE){
        if(used==limit)return true;
        mono[used++]=int16_t(previous+(sample-previous)*int(phase)/int(WATCH_AUDIO_RATE));
        phase+=rate;
      }
      phase-=WATCH_AUDIO_RATE;
      previous=sample;
    }
    return true;
  }
};
struct Decoder {
  drmp3dec decoder{};
  int16_t pcm[DRMP3_MAX_SAMPLES_PER_FRAME]{};
  bool decode(const uint8_t *input,int bytes,Samples &samples){
    drmp3dec_init(&decoder);
    unsigned count=0;
    while(bytes>4 && samples.used<limit && ++count<1400){
      if(Mica::locked || Mica::closing)return false;
      drmp3dec_frame_info info{};
      int frames=drmp3dec_decode_frame(&decoder,input,bytes,pcm,&info);
      if(info.frame_bytes<=0 || info.frame_bytes>bytes)break;
      input+=info.frame_bytes;
      bytes-=info.frame_bytes;
      if(frames>0 && (frames>1152 || !samples.append(pcm,frames,info.sample_rate,info.channels)))return false;
      if(!(count%24))delay(1);
    }
    return samples.used>0;
  }
};
Samples *samples=nullptr;
std::atomic<unsigned> pos;
bool playing=false;
int fill(int16_t *out,int requested){
  if(!samples || requested<=0 || Mica::locked || Mica::closing)return 0;
  const unsigned start=pos;
  const unsigned count=min(unsigned(requested),samples->used-start);
  memcpy(out,samples->mono+start,count*2);
  pos=start+count;
  return count;
}
uint16_t u16(const uint8_t *p){return p[0]|unsigned(p[1])<<8;}
uint32_t u32(const uint8_t *p){return u16(p)|uint32_t(u16(p+2))<<16;}
bool wav(const uint8_t *p,size_t n){
  if(n<44 || memcmp(p,"RIFF",4) || memcmp(p+8,"WAVE",4))return false;
  unsigned hz=0,channels=0;
  for(size_t off=12;off+8<=n;){
    const auto *header=p+off;
    size_t bytes=u32(header+4);
    off+=8;
    if(bytes>n-off)return false;
    if(!memcmp(header,"fmt ",4)){
      if(bytes<16 || u16(p+off)!=1 || u16(p+off+14)!=16)return false;
      channels=u16(p+off+2);
      hz=u32(p+off+4);
    }else if(!memcmp(header,"data",4) && channels && channels<=2)
      return samples->append(reinterpret_cast<const int16_t *>(p+off),bytes/(2*channels),hz,channels);
    off+=bytes+(bytes&1);
  }
  return false;
}
}
void stop(){
  if(playing)watch_audio_release(fill);
  playing=false;
  if(samples){
    sodium_memzero(samples->mono,samples->used*2);
    free(samples);samples=nullptr;
  }
  pos=0;
}
bool prepare(const cJSON *audio){
  stop();
  const char *encoded=value(audio,"audioBase64");
  const size_t n=strlen(encoded);
  if(!n || n>512*1024 || Mica::locked)return false;
  size_t bytes=0;
  auto *data=static_cast<uint8_t *>(ps_malloc(n));
  if(!data)return false;
  bool ok=false;
  if(!sodium_base642bin(data,n,encoded,n,nullptr,&bytes,nullptr,sodium_base64_VARIANT_ORIGINAL) && bytes>4){
    void *space=ps_malloc(sizeof(Samples));
    if(space){
      samples=new(space) Samples;
      const char *format=value(audio,"outputFormat");
      if(!memcmp(data,"RIFF",4))ok=wav(data,bytes);
      else if(!strcmp(format,"pcm_24000") || !strcmp(format,"pcm_16000"))
        ok=samples->append(reinterpret_cast<int16_t *>(data),bytes/2,!strcmp(format,"pcm_24000")?24000:16000,1);
      else if(is(audio,"mimeType","audio/mpeg") || is(audio,"fileExtension",".mp3") ||
              is(audio,"fileExtension","mp3") || !strncmp(format,"mp3",3)){
        void *block=ps_malloc(sizeof(Decoder));
        if(block){
          auto *decoder=new(block) Decoder;
          ok=decoder->decode(data,bytes,*samples);
          sodium_memzero(block,sizeof(Decoder));
          free(block);
        }
      }
    }
  }
  sodium_memzero(data,bytes);free(data);
  if(!ok || !samples || !samples->used){stop();return false;}
  return true;
}
bool live(const char *pcm){
  if(playing || Mica::locked || Mica::closing)return false;
  const size_t n=strnlen(pcm,64001);
  if(!n || n>64000 || n%4)return false;
  if(!samples){
    void *block=ps_malloc(sizeof(Samples));
    if(!block)return false;
    samples=new(block) Samples;
  }
  // Truncate playback at the same limit as TTS, retaining the text.
  const size_t available=2*(limit-samples->used);
  if(available<2)return true;
  const size_t encoded=min(n,available/6*8);
  if(!encoded)return true;
  size_t bytes=0;
  auto *dst=reinterpret_cast<unsigned char *>(samples->mono+samples->used);
  if(sodium_base642bin(dst,available,pcm,encoded,nullptr,&bytes,nullptr,sodium_base64_VARIANT_ORIGINAL) ||
     !bytes || bytes%2){sodium_memzero(dst,min(available,encoded));return false;}
  samples->used+=bytes/2;
  return true;
}
bool prepared(){return samples && samples->used;}
bool play(){
  playing=samples && !Mica::locked && !Mica::closing && watch_audio_claim(fill);
  if(!playing)stop();
  return playing;
}
bool busy(){return playing && samples && pos.load()<samples->used;}
} // namespace Mica::Node::Speaker
#endif
