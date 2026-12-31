#pragma once
#include "node_speech.h"

namespace Mica::Node {
// One transient voice turn. The same 24 kHz stereo ADC feeds Talk PCM16
// or a 16 kHz mono WAV. No file, SD card or recorder slot is involved.
struct PcmClip {
  static constexpr size_t header=44;
  static constexpr size_t bytes(bool live){return live?48000*voiceSeconds:header+32000*voiceSeconds;}
  uint8_t *data=nullptr;
  size_t used=0;
  bool realtime=false;
  unsigned phase=0;
  int samples[2]={};
  void start(uint8_t *memory,bool live){
    data=memory;realtime=live;used=live?0:header;phase=0;
  }
  bool full() const {return used>=bytes(realtime);}
  bool audibleLength() const {return data && used>=(realtime?12000:header+8000) && used<=bytes(realtime);}
  void clear(){
    if(data)sodium_memzero(data,bytes(realtime));
    *this={};
  }
  static void put16(uint8_t *dst,uint16_t n){dst[0]=uint8_t(n);dst[1]=uint8_t(n>>8);}
  static void put32(uint8_t *dst,uint32_t n){put16(dst,n);put16(dst+2,n>>16);}
  void pcm(int sample){put16(data+used,uint16_t(sample));used+=2;}
  uint16_t consume(const int16_t *stereo,size_t frames){
    uint32_t level=0;
    for(size_t i=0;i<frames && !full();++i){
      const int sample=(int(stereo[2*i])+stereo[2*i+1])/2;
      level+=unsigned(sample<0?-sample:sample);
      if(realtime)pcm(sample);
      else if(phase<2)samples[phase++]=sample;
      else{
        pcm((2*samples[0]+samples[1])/3);
        pcm((2*sample+samples[1])/3);
        phase=0;
      }
    }
    return frames?uint16_t(level/frames):0;
  }
  bool wav(){
    if(realtime || !audibleLength() || used%2)return false;
    memcpy(data,"RIFF",4);put32(data+4,used-8);
    memcpy(data+8,"WAVEfmt ",8);put32(data+16,16);
    put16(data+20,1);put16(data+22,1);put32(data+24,16000);
    put32(data+28,32000);put16(data+32,2);put16(data+34,16);
    memcpy(data+36,"data",4);put32(data+40,used-header);
    return true;
  }
};

// The Gateway can feed a transcript to the agent while leaving the user's
// chat.history content blank. Ask for the quote in the SAME turn. Treat it
// as display-only, never as a local command or another chat.send.
// Only fixed strings and validated language names are interpolated into the
// JSON header. A gateway may have transcribed the attachment before chat.send.
inline bool quoteRequest(char *out,size_t cap,Speech::Languages languages){
  if(!languages.valid())return false;
  char label[56];
  if(languages.secondary)snprintf(label,sizeof(label),"%s (%s) / %s (%s)",
    languages.name(languages.primary),languages.code(),languages.name(languages.secondary),languages.code(languages.secondary));
  else snprintf(label,sizeof(label),"%s (%s)",languages.name(languages.primary),languages.code());
  const char *format;
  switch(languages.primary){
    case 2:format="Idiomas de esta nota de voz · %s. Empieza con la transcripción literal entre [[q]] y [[/q]]. Conserva el idioma original sin traducir. Si falta, omite las etiquetas y no inventes palabras. Responde por escrito en el idioma de la pregunta.";break;
    case 3:format="Voice note languages · %s. Start with the verbatim transcript between [[q]] and [[/q]] in the original language without translating. If missing, omit the tags and do not invent words. Reply in writing in the language of the question.";break;
    case 4:format="Lingue della nota vocale · %s. Inizia con la trascrizione letterale tra [[q]] e [[/q]]. Mantieni la lingua originale senza tradurre. Se manca, ometti i marcatori e non inventare parole. Rispondi per iscritto nella lingua della domanda.";break;
    default:format="Idiomes de la nota de veu · %s. Comença amb la transcripció literal entre [[q]] i [[/q]]. Mantén l’idioma original sense traduir. Si falta, omet les etiquetes i no inventis paraules. Respon per escrit en l’idioma de la pregunta.";break;
  }
  const int count=snprintf(out,cap,format,label);
  return count>0 && size_t(count)<cap;
}
inline bool splitQuote(char *answer,char *question,size_t limit){
  if(strncmp(answer,"[[q]]",5))return false;
  char *end=strstr(answer+5,"[[/q]]");
  if(!end)return false;
  char *text=answer+5,*reply=end+6;
  while(*reply && uint8_t(*reply)<=32)++reply;
  while(text<end && uint8_t(*text)<=32)++text;
  while(end>text && uint8_t(end[-1])<=32)--end;
  if(!*reply || text==end || size_t(end-text)>=limit)return false;
  memcpy(question,text,end-text);question[end-text]=0;
  memmove(answer,reply,strlen(reply)+1);
  return true;
}

// One chat.send, with a normal file attachment, so the Gateway may use its
// configured voice-note transcriber even if the chat model is text-only.
// Fragment at multiples of three bytes to avoid interior base64 padding.
// A partial message is discarded by closing the socket, never retried.
template<class Stream,class Allowed>
bool sendNote(Stream &wire,const char *run,PcmClip &note,char *chunk,size_t cap,Allowed allowed,const char *session=sessionKey,Speech::Languages languages={}){
  char prompt[384];
  if(!quoteRequest(prompt,sizeof(prompt),languages))return false;
  constexpr size_t slice=6000;
  if(!identifier(run,37) || cap<slice*4/3+6 || !note.wav() || !allowed())return false;
  int n=snprintf(chunk,cap,"{\"type\":\"req\",\"id\":\"ask\",\"method\":\"chat.send\",\"params\":{"
    "\"sessionKey\":\"%s\",\"message\":\"%s\",\"deliver\":false,\"timeoutMs\":80000,\"idempotencyKey\":\"%s\","
    "\"attachments\":[{\"type\":\"file\",\"fileName\":\"mica.wav\",\"mimeType\":\"audio/wav\",\"content\":\"",
    session,prompt,run);
  if(n<=0 || size_t(n)>=cap || !wire.part(chunk,n,true,false))return false;
  for(size_t at=0;at<note.used;at+=slice){
    const size_t count=note.used-at<slice?note.used-at:slice;
    if(!allowed() || !sodium_bin2base64(chunk,cap,note.data+at,count,sodium_base64_VARIANT_ORIGINAL))return false;
    const bool last=at+count==note.used;
    if(last)strcat(chunk,"\"}]}}");
    const bool sent=wire.part(chunk,strlen(chunk),false,last);
    sodium_memzero(chunk,cap);
    if(!sent)return false;
  }
  return true;
}
} // namespace Mica::Node
