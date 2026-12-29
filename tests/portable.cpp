#include "portable_wire.h"
#include "portable_media.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <algorithm>
using namespace Mica::Portable;
struct Store {
  struct Upgrade {
    int pieces=0,staged=0,restarts=0;
    unsigned version(uint8_t *p){put(p,900015);put(p+4,8);p[8]=1;return 9;}
    Code offer(const uint8_t *p,Request &owner){
      if(p[0]!='S')return Signature;
      owner.revision=900015;owner.beta=9;return Ok;
    }
    Code append(const uint8_t *,unsigned){++pieces;return Ok;}
    Code finish(){++staged;return Ok;}
    Code commit(){++restarts;return Ok;}
  } upgrade;
  bool on=false;
  unsigned starts=0,stops=0,len=0,writes=0,done=0,reads=0;
  Code open(const Request &){on=true;++starts;return Ok;}
  Code next(Item &i){assert(on);i.size=701;strcpy(i.name,"settings.json");len=0;return Ok;}
  bool read(uint8_t *p,unsigned n){++reads;memset(p,88,n);len+=n;return true;}
  Code create(const Item &i,uint32_t){assert(on);len=0;return strcmp(i.name,"settings.json")?Invalid:Ok;}
  bool append(const uint8_t *,unsigned n){len+=n;++writes;return true;}
  Code finish(uint32_t){++done;return Ok;}
  Code complete(){return Ok;}
  void close(){on=false;++stops;}
};
static void check(bool cable){
  Session<Store> s;
  uint8_t in[usb]{'~'},out[usb]{};
  const unsigned epoch=cable?0:32;
  uint32_t t=0xffffff00;
  put(in+2,888);
  auto run=[&](char op,unsigned seq,unsigned n,Code status){
    in[1]=op;put(in+6,seq);
    auto used=s.process(in,n+header,cable,epoch,t+=80,out);
    if(used<prefix || out[header]!=status)fprintf(stderr,"%c seq=%u status=%u expected=%u\n",op,seq,out[header],status);
    assert(used>=prefix && !memcmp(in,out,header) && out[header]==status);
    return used-prefix;
  };
  auto open=[&](char op){
    in[header]=1;run(op,0,1,Wait);
    assert(!s.approved && s.pending && s.active());
  };
  open('G');
  s.decide(887,true,t);
  assert(!s.approved);
  run('I',1,0,Wait);
  assert(s.store.reads==0);
  s.decide(888,false,t);
  run('?',2,0,Denied);
  assert(!s.active());
  put(in+2,889);open('G');
  in[1]='?';put(in+6,1);
  assert(s.process(in,header,!cable,cable?90:0,t,out)==prefix && out[header]==Busy);
  if(!cable)assert(s.process(in,header,false,epoch+1,t,out)==prefix && out[header]==Busy);
  assert(s.process(in,header-1,cable,epoch,t,out)==0);
  assert(s.process(in,cable?usb+1:bluetooth+1,cable,epoch,t,out)==0);
  s.decide(889,true,t);run('?',1,0,Ok);
  assert(run('I',2,0,Ok)==17 && get(out+prefix)==701);
  unsigned seq=3;
  while(s.offset<701){
    auto n=run('R',seq,0,Ok);
    assert(n>0 && n<=(cable?1024u:160u));
    const auto offset=s.offset,reads=s.store.reads;
    assert(run('R',seq,0,Ok)==n && offset==s.offset && reads==s.store.reads);
    ++seq;
  }
  std::vector<uint8_t> v(701,88);
  assert(run('F',seq++,0,Ok)==4 && get(out+prefix)==update(0,v.data(),v.size()));
  run('E',seq,0,Ok);run('E',seq,0,Ok);
  assert(s.store.stops==2 && !s.active());
  put(in+2,890);open('P');
  s.decide(890,true,t);
  auto write=[&](bool corrupt){
    put(in+header,12);put(in+header+4,update(0,v.data(),12)+corrupt);
    memcpy(in+header+8,"settings.json",13);
    run('W',1,21,Ok);
    memset(in+header,88,12);
    run('D',3,12,Expired);
    run('D',2,12,Ok);run('D',2,12,Ok);
    assert(s.store.len==12);
  };
  write(true);
  run('F',3,0,Damaged);
  assert(s.store.done==1 && !s.active());
  put(in+2,891);open('P');
  s.decide(891,true,t);write(false);run('F',3,0,Ok);run('F',3,0,Ok);
  assert(s.store.done==2 && s.store.writes==2);
  s.tick(t,false);
  assert(!s.active() && !s.store.on);
  run('D',4,1,Expired);
  open('P');s.tick(t+idleMs,true);assert(!s.active());
  open('P');s.decide(891,true,t+reviewMs);assert(!s.approved);
  run('X',1,0,Ok);assert(!s.active());
  put(in+2,892);open('P');s.decide(892,true,t);write(false);run('X',3,0,Ok);
  assert(!s.active() && s.store.done==2);
  assert(run('V',0,0,Ok)==9 && get(out+prefix+4)==8 && !s.active());
  put(in+2,894);memset(in+header,0,proofBytes);
  run('U',0,proofBytes,Signature);
  assert(!s.active());
  auto offer=[&](uint32_t id){
    put(in+2,id);in[header]='S';put(in+header+12,160);
    run('U',0,proofBytes,Wait);
    run('D',1,160,Wait);assert(!s.approved && s.pending);
    s.decide(id,true,t);run('?',2,0,Ok);
  };
  offer(895);run('W',3,20,Invalid);assert(!s.active() && !s.store.upgrade.pieces);
  offer(896);run('F',3,0,Invalid);assert(!s.active() && !s.store.upgrade.staged);
  offer(897);auto approved=s.owner;
  run('D',3,160,Ok);run('D',3,160,Ok);
  assert(s.store.upgrade.pieces==1 && s.owner.percent==100);
  assert(approved.samePrompt(s.owner));
  auto other=s.owner;
  ++other.epoch;assert(!other.samePrompt(approved));
  other=s.owner;++other.stamp;assert(!other.samePrompt(approved));
  run('F',4,0,Wait);run('F',4,0,Wait);run('?',5,0,Wait);
  assert(!approved.samePrompt(s.owner));
  assert(s.store.upgrade.staged==1 && s.owner.staged && !s.approved);
  s.decide(897,false,t);run('?',6,0,Denied);
  assert(!s.active() && !s.store.upgrade.restarts);
  offer(898);run('D',3,160,Ok);run('F',4,0,Wait);s.tick(t+10,false);
  assert(!s.active() && !s.store.upgrade.restarts);
  offer(899);run('D',3,160,Ok);run('F',4,0,Wait);s.decide(899,true,t);run('?',5,0,Ok);run('?',5,0,Ok);
  assert(!s.active() && s.store.upgrade.restarts==1);
}
int main(){
  check(false);check(true);
  Console c;
  uint8_t part[36]{};
  assert(c.append(0,false,part,36,0) && !c.append(2,true,part,10,1));
  assert(!c.append(0,false,part,3,7));
  for(unsigned i=0;i<28;++i)assert(c.append(i,false,part,36,1));
  assert(!c.append(28,true,part,35,3) && !c.used);
  assert(c.append(0,false,part,36,200));c.expire(2701);assert(!c.used);
  uint32_t id;bool compact;
  assert(recordingName("R001.mca",id,compact) && id==1 && compact);
  assert(recordingName("R1001.pcm",id,compact) && id==1001 && !compact);
  for(auto p:{"../R001.mca","R002.pcm/","R000.mca","R01.mca","R4294967295.mca","R1.hwm","R-02.pcm"})
    assert(!recordingName(p,id,compact));
  uint8_t head[Library::headerBytes]={'H','W','M','1',1,0,1,0,0x22,0x56,0,0,0,1,249,1};
  put(head+16,65536);put(head+20,256);put(head+24,505);
  Library lib;
  assert(lib.parse(head,sizeof(head),0x700000) && lib.size==65792);
  uint8_t b[400];
  assert(lib.read([](uint32_t at,uint8_t *dst,unsigned n){
    assert(at==65536 && n==256);memset(dst,77,n);return true;
  },lib.size-400,b,sizeof(b)));
  assert(b[0]==255 && b[143]==255 && b[144]==77);
  head[16]=1;assert(!lib.parse(head,sizeof(head),0x700000));
  puts("Portable settings and files: consent, USB and BLE, sequence/replay, lock, bad CRC, cancel, expiry, voice and library bounds OK");
}
