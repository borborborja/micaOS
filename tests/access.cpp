#include <cassert>
#include <cstdio>
#include "pin_kdf.h"
namespace Mica::Screen {
Entry nv;
Read result=Absent;
uint32_t clockNow=10;
bool fault;
Read load(Entry &entry){if(result==Loaded)entry=nv;return result;}
bool persist(const Entry *item){
  if(fault)return false;
  result=item?Loaded:Absent;
  nv=item?*item:Entry{};
  return true;
}
void randomSalt(Salt &salt){uint8_t i=0;for(auto &v:salt)v=i++;}
bool derive(const Digits &pin,const Salt &salt,Digest &data) {return kdf(pin,salt,data);}
uint32_t clockMs(){return clockNow;}
}
int main() {
  using namespace Mica::Screen;
  const Digits right={2,0,3,7,9,1}, wrong={2,0,3,7,9,2}, bad={0,0,0,0,0,10};
  const Digest vector={0x36,0xb3,0x74,0xd4,0x3,0xba,0xd0,0x6f,0xfa,0x8c,0x3e,0x8d,0xfc,0x58,0x0,0xeb,0xf2,0xc2,0x6a,0x3,0xd2,0x30,0x84,0x95,0x70,0x36,0x38,0xd7,0xe9,0xf0,0x80,0x88};
  auto request=[](Gate &g,Job task,const Digits &d){
    Result r;
    assert(g.submit(task,d) && !g.submit(task,d) && !g.collect(r));
    g.process();
    assert(g.collect(r) && !g.collect(r));
    return r;
  };
  Gate first;
  first.begin();
  assert(!first.enabled() && !first.submit(Verify,right) && !first.submit(Set,bad));
  fault=true;
  assert(request(first,Set,right)==Error && !first.enabled());
  fault=false;
  assert(request(first,Set,right)==OK && first.enabled() && !first.submit(Set,right));
  assert(match(nv.verifier,vector,sizeof(vector)));
  Gate second;
  second.begin();
  assert(second.enabled() && !second.submit(Set,right));
  assert(request(second,Verify,right)==OK);
  clockNow=0xfffff000u;
  for (int i=0;i<4;i++)assert(request(second,Remove,wrong)==Incorrect && second.enabled());
  assert(second.remaining()>=30 && !second.submit(Verify,right));
  clockNow+=31000;
  assert(!second.remaining());
  assert(request(second,Verify,wrong)==Incorrect);
  clockNow=0;
  Gate third;
  third.begin();
  assert(third.remaining()>=60 && !third.submit(Verify,right));
  clockNow+=62000;
  assert(request(third,Verify,right)==OK && !nv.failures);
  fault=true;
  assert(request(third,Remove,right)==Error && third.enabled());
  fault=false;
  assert(request(third,Remove,right)==OK && !third.enabled() && result==Absent);
  Trace path;
  Digits pattern,alternative;
  path.append(1);path.append(3);path.append(1);path.append(10);
  assert(path.count==3 && path.nodes[1]==2 && !path.encode(pattern));
  path.append(9);path.append(7);
  assert(path.count==7 && path.nodes[3]==6 && path.nodes[5]==8 && path.encode(pattern));
  path.clear();
  path.append(9);path.append(1);path.append(4);
  assert(path.count==4 && path.nodes[1]==5 && path.encode(alternative));
  auto patternJob=[](Gate &g,Job task,const Digits &d){
    Result r;
    assert(g.submit(task,d,Pattern) && !g.submit(task,d,Pattern));
    g.process();
    assert(g.collect(r));
    return r;
  };
  assert(!third.submit(Set,pattern) && !third.submit(Set,right,Pattern));
  assert(patternJob(third,Set,pattern)==OK && nv.version==Pattern);
  assert(third.kind()==Pattern && !third.submit(Verify,right));
  for(int i=0;i<4;i++)assert(patternJob(third,Verify,alternative)==Incorrect);
  Gate restored;
  restored.begin();
  assert(restored.enabled() && restored.kind()==Pattern && restored.remaining()>=30 && restored.remaining()<=31);
  assert(!restored.submit(Remove,pattern,Pattern));
  clockNow+=31000;
  assert(patternJob(restored,Verify,pattern)==OK && nv.failures==0);
  assert(patternJob(restored,Remove,alternative)==Incorrect && restored.enabled());
  assert(patternJob(restored,Remove,pattern)==OK && !restored.enabled());
  nv.version=77; result=Loaded;
  Gate unknown;unknown.begin();
  assert(unknown.damaged() && unknown.enabled() && !unknown.submit(Verify,right));
  result=Damaged;
  Gate broken;
  broken.begin();
  assert(broken.enabled() && broken.damaged() && !broken.submit(Verify,right) && !broken.submit(Set,right));
  puts("PIN and pattern: legacy verifier, midpoint rules, rate limits across wrap and reboot, failed writes and removal OK");
}
