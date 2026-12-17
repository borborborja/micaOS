#pragma once
#include <freertos/stream_buffer.h>
namespace VoiceBackup::Platform {
inline bool chargingFixture=true,policyWritten=false,ledgerWritten=false,rejectWrite=false;
inline unsigned uploads=0;
inline Issue simulated=Issue::Ok;
inline Policy kept;
inline Ledger records;
inline bool power(const Policy &p){return chargingFixture||!(p.flags&charging);}
inline void random(char (&out)[33]){
  static unsigned nonce=0;
  snprintf(out,sizeof(out),"%032x",++nonce);
}
inline bool load(Policy &out){if(policyWritten)out=kept;return true;}
inline bool save(const Policy &p){if(rejectWrite)return false;kept=p;return policyWritten=true;}
inline bool load(Ledger &out){if(ledgerWritten)out=records;return ledgerWritten;}
inline bool save(const Ledger &value){if(rejectWrite)return false;records=value;return ledgerWritten=true;}
inline void clear(){ledgerWritten=false;}
template<class Source>Issue upload(const Policy &,const VoiceClip &clip,Source &source,bool (*stop)(),Digest &result){
  ++uploads;
  if(stop())return Issue::Interrupted;
  if(simulated!=Issue::Ok)return simulated;
  FileProof doc;
  if(!doc.measure(clip,source))return Issue::Local;
  result=doc.content;
  return Issue::Ok;
}
inline void leave(){}
}
