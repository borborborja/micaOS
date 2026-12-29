#pragma once
#include "node.h"
#include "node_protocol.h"

namespace Mica::Node {
using Save=bool (*)(const Record &);
inline bool elapsed(uint32_t now,uint32_t start,uint32_t span){return uint32_t(now-start)>=span;}
inline uint32_t newTicket(){
  uint32_t id;
  do randombytes_buf(&id,sizeof(id));while(!id);
  return id;
}

// Single owner (the node task). The BLE callback can queue an offer, never
// approve one. The UI confirms exactly the reviewed offer and bond epoch.
class Binding {
  Record candidate;
  char code[MaxToken]={};
  uint32_t offered=0,lifetime=0,source=0,attempt=0,at=0;
  bool allowed=false;
  Channel signing=Channel::Node;
  Save save;
 public:
  Record current;
  Identity device;
  uint32_t ticket=0,review=0;
  bool nodeUp=false,chatUp=false;
  explicit Binding(Save writer):save(writer){}
  ~Binding(){drop();current.clear();}
  bool waiting() const {return review!=0 && !allowed;}
  bool enrolling() const {return review!=0 && allowed;}
  bool needsChat() const {return enrolling() && candidate.node[0] && !candidate.chat[0];}
  bool samePeer(const uint8_t peer[7]) const {return !memcmp(selected().peer,peer,7);}
  const Record &selected() const {return enrolling()?candidate:current;}
  const Record &shown() const {return review?candidate:current;}
  // A review holds the unlocked display awake. Bound that window separately
  // from the time the owner gets to approve an accepted request on the VPS.
  bool expired(uint32_t now) const {
    return review && (elapsed(now,offered,lifetime) || (waiting() && elapsed(now,offered,90000)));
  }
  bool lost(uint32_t epoch) const {return review && epoch!=source;}
  void resetLink(){
    ticket=attempt=0;
    nodeUp=chatUp=false;
  }
  void drop(){
    resetLink();
    review=source=0;allowed=false;
    candidate.clear();
    sodium_memzero(code,sizeof(code));
  }
  bool load(const Record &record){
    drop();
    if(record.version!=1 || (record.node[0] && !record.paired()))return false;
    current=record;
    return sodium_is_zero(current.seed,32) || device.load(current);
  }
  bool offer(const char *url,const char *oneUse,uint32_t ttl,const uint8_t peer[7],uint32_t epoch,uint32_t now){
    Endpoint endpoint;
    if(review || !epoch || !identifier(oneUse) || strlen(oneUse)<16 || !endpoint.parse(url) ||
       ttl<5000 || ttl>600000 || sodium_is_zero(peer,7))return false;
    drop();
    candidate.version=1;
    strcpy(candidate.url,url);
    strcpy(code,oneUse);
    memcpy(candidate.peer,peer,7);
    source=epoch;review=newTicket();
    offered=now;lifetime=ttl;
    return true;
  }
  bool approve(uint32_t number,uint32_t epoch,uint32_t now){
    if(!waiting() || number!=review || lost(epoch) || expired(now))return false;
    // Save an initial seed before requesting any server-side approvals, so
    // retrying after a power loss does not register a second identity.
    if(sodium_is_zero(current.seed,32)){
      Record first{};
      randombytes_buf(first.seed,32);
      bool ok=save(first);
      if(ok)current=first;
      first.clear();
      if(!ok)return false;
    }
    memcpy(candidate.seed,current.seed,32);
    if(!device.load(candidate))return false;
    candidate.enabled=allowed=true;
    ticket=newTicket();
    return true;
  }
  bool enable(bool on){
    if(review || !current.paired())return false;
    if(on==current.enabled)return true;
    current.enabled=on;
    if(!save(current)){current.enabled=!on;return false;}
    resetLink();
    return true;
  }
  bool refresh(Channel ch,const cJSON *auth){
    if(review || !current.enabled)return false;
    Record next=current;
    const bool ok=accept(next,ch,auth,false) && (!memcmp(&next,&current,sizeof(next)) || save(next));
    if(ok)current=next;
    next.clear();
    return ok;
  }
  bool forget(){
    drop();
    Record empty{};
    if(!save(empty))return false;
    current.clear();current.version=1;device={};
    return true;
  }
  bool open(const uint8_t peer[7],uint32_t epoch,const char *url){
    if(!epoch || lost(epoch) || waiting() || !selected().enabled || !samePeer(peer) ||
       strcmp(url,selected().url))return false;
    resetLink();
    ticket=newTicket();
    return true;
  }
  // With --limited, some gateways issue both roles at once. Others redeem
  // each role explicitly using the *same* time-limited, device-bound code.
  bool sign(char *out,size_t cap,Channel ch,uint32_t request,const char *nonce,uint64_t ts,uint32_t now){
    if(!ticket || !request || waiting() || expired(now) || (ch==Channel::Chat && !nodeUp) ||
       (attempt && !elapsed(now,at,15000)))return false;
    const auto &r=selected();
    const bool bootstrap=enrolling() && !(ch==Channel::Chat?r.chat[0]:r.node[0]);
    if(!device.connect(out,cap,r,ch,bootstrap?code:nullptr,nonce,ts))return false;
    attempt=request;at=now;signing=ch;
    return true;
  }
  bool grant(Channel ch,uint32_t request,const cJSON *auth,uint32_t now,Phase &error){
    error=Phase::Refused;
    if(!ticket || !request || request!=attempt || signing!=ch || elapsed(now,at,15000) || expired(now))return false;
    attempt=0;
    Record next=selected();
    const bool bootstrap=enrolling() && !(ch==Channel::Chat?next.chat[0]:next.node[0]);
    const bool ok=accept(next,ch,auth,bootstrap);
    if(!ok){next.clear();return false;}
    if(memcmp(&current,&next,sizeof(next)) && !save(next)){
      next.clear();error=Phase::Storage;return false;
    }
    current=next;
    next.clear();
    if(ch==Channel::Node){nodeUp=true;chatUp=false;}
    else chatUp=true;
    if(enrolling()){
      candidate=current;
      if(!needsChat()){
        review=source=0;allowed=false;
        candidate.clear();
        sodium_memzero(code,sizeof(code));
      }
    }
    return true;
  }
  void failed(Channel ch){
    attempt=0;
    chatUp=false;
    if(ch==Channel::Node)nodeUp=false;
  }
};
} // namespace Mica::Node
