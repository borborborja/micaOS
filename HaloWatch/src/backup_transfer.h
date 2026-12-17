#pragma once
#include "backup_policy.h"
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <stdio.h>

namespace VoiceBackup {
struct Hash {
  mbedtls_sha256_context ctx;
  bool good;
  Hash(){mbedtls_sha256_init(&ctx);good=mbedtls_sha256_starts(&ctx,0)==0;}
  Hash(const Hash &)=delete;
  ~Hash(){mbedtls_sha256_free(&ctx);}
  bool add(const uint8_t *p,size_t n){return good=good && mbedtls_sha256_update(&ctx,p,n)==0;}
  bool finish(Digest &out){return good && mbedtls_sha256_finish(&ctx,out.data)==0;}
};
inline bool challenge(const char *key,const char *nonce,Digest &proof){
  auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  return md && strlen(key)==32 && strlen(nonce)==32 &&
    !mbedtls_md_hmac(md,reinterpret_cast<const uint8_t *>(key),32,
      reinterpret_cast<const uint8_t *>(nonce),32,proof.data);
}
struct Part {
  ClipFormat format;
  uint32_t size=0;
  Digest hash;
  const char *suffix()const{return format==ClipFormat::Marks?"marks.txt":format==ClipFormat::Ogg?"ogg":"wav";}
  const char *mime()const{return format==ClipFormat::Marks?"text/plain":format==ClipFormat::Ogg?"audio/ogg":"audio/wav";}
};
struct FileProof {
  Part parts[2]{{ClipFormat::Marks,0,{}},{ClipFormat::Ogg,0,{}}};
  Digest content;
  template<class Source,class Sink>
  bool measure(const VoiceClip &clip,Source &source,Sink &sink){
    parts[1].format=clip.compact()?ClipFormat::Ogg:ClipFormat::Wav;
    Hash total;
    for(auto &part:parts){
      const bool marks=part.format==ClipFormat::Marks;
      Hash hash;
      part.size=0;
      auto write=[&](const uint8_t *data,size_t bytes){
        if(!bytes || bytes>20000000u-part.size || !hash.add(data,bytes))return false;
        part.size+=uint32_t(bytes);
        return sink(marks,data,bytes);
      };
      if((!marks || clip.compact()) && !source(clip.id,part.format,write))return false;
      if(!hash.finish(part.hash) || !total.add(part.hash.data,32))return false;
    }
    return parts[1].size && total.finish(content);
  }
  template<class Source>bool measure(const VoiceClip &clip,Source &source){
    auto discard=[](bool,const uint8_t *,size_t){return true;};
    return measure(clip,source,discard);
  }
};
// Pipe the same Ogg/WAV and optional marker stream to Pocket without
// sharing the manual download permission or imposing a per-note RAM cost.
template<class Source,class Radio>
Issue sendPhone(const VoiceClip &clip,Source &source,Radio &radio,const char *nonce,Digest &confirmed){
  char line[116];
  snprintf(line,sizeof(line),"^B%s,%lu,%lu,%s",nonce,(unsigned long)clip.id,
           (unsigned long)clip.utc,clip.compact()?"ogg":"wav");
  if(!radio.line(line))return Issue::Interrupted;
  uint16_t seq=0;
  auto write=[&](bool marks,const uint8_t *data,size_t bytes){
    while(bytes){
      uint8_t packet[174]={'^',uint8_t(marks?'M':'O'),uint8_t(seq),uint8_t(seq>>8)};
      const auto n=bytes>170?170:bytes;
      memcpy(packet+4,data,n);
      if(!radio.chunk(packet,n+4))return false;
      data+=n;bytes-=n;++seq;
    }
    return true;
  };
  FileProof document;
  if(!document.measure(clip,source,write))return Issue::Interrupted;
  char hex[65];document.content.print(hex);
  snprintf(line,sizeof(line),"^F%s,%lu,%s",nonce,(unsigned long)document.parts[1].size,hex);
  if(!radio.line(line))return Issue::Interrupted;
  // This is the expected digest only. The scheduler requires the matching
  // receipt for this nonce, on this authenticated connection, before commit.
  confirmed=document.content;
  return Issue::Ok;
}

inline Issue failure(int http){
  return http==401 || http==403?Issue::Login:http==404 || http==409?Issue::Directory:
         http<100?Issue::Connect:Issue::Rejected;
}
// Read the actual server representation. A response code, a length, and
// even a strong ETag alone cannot establish that the receiver has our bytes.
template<class Http>
Issue verify(Http &http,const char *url,const Part &part,bool &missing){
  missing=false;
  const int status=http.get(url);
  if(status!=200){missing=status==404;return failure(status);}
  uint8_t block[1024];
  Hash hash;
  uint32_t count=0;
  for(;;){
    const int n=http.read(block,sizeof(block));
    if(n<0)return Issue::Connect;
    if(!n)break;
    if(size_t(n)>sizeof(block) || uint32_t(n)>part.size-count || !hash.add(block,n))return Issue::Mismatch;
    count+=n;
  }
  Digest result;
  return http.complete() && count==part.size && hash.finish(result) &&
         result.same(part.hash)?Issue::Ok:Issue::Mismatch;
}
template<class Source,class Http>
Issue toDav(const Policy &p,const VoiceClip &clip,Source &source,Http &http,Digest &confirmed){
  FileProof doc;
  if(!doc.measure(clip,source))return Issue::Local;
  char hex[65];doc.content.print(hex);
  for(auto &part:doc.parts){
    if(!part.size)continue;
    char url[390];
    int length=snprintf(url,sizeof(url),"%sMica-%lu-R%03lu-%s.%s",p.folder,
                         (unsigned long)clip.utc,(unsigned long)clip.id,hex,part.suffix());
    if(length<=0 || size_t(length)>=sizeof(url))return Issue::Directory;
    bool missing=false;
    const auto previous=verify(http,url,part,missing);
    if(previous==Issue::Ok)continue;
    if(!missing)return previous;
    if(!http.create(url,part.mime(),part.size))return Issue::Connect;
    auto stream=[&](const uint8_t *data,size_t n){return http.write(data,n);};
    if(!source(clip.id,part.format,stream))return Issue::Interrupted;
    const int result=http.finish();
    if(result!=200 && result!=201 && result!=204 && result!=412)return failure(result);
    auto check=verify(http,url,part,missing);
    if(check!=Issue::Ok)return check;
  }
  confirmed=doc.content;
  return Issue::Ok;
}
} // namespace VoiceBackup
