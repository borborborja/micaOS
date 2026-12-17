#include "wifi_join.h"
#include <cassert>
#include <cstdio>
#include <string>

using namespace Mica;
using namespace Mica::Wireless;

struct TestRadio {
  uint32_t clock=0, attempt=0;
  bool enabled=false, fail=false;
  unsigned active=0, scans=0, disconnected=0;
  unsigned visible=31, incompatible=0, succeeds=0, rejected=0, wrong=0;
  unsigned timeToJoin=1500;
  std::string tried;
  uint32_t now()const{return clock;}
  void wait(unsigned ms){clock+=ms;}
  bool enable(){enabled=true;return !fail;}
  void discover(const Table &t,Candidates &out){
    assert(enabled);
    scans++;
    wait(1800);
    for(unsigned i=t.count;i-->0;){
      const auto &row=t.rows[i];
      if((visible|incompatible)&(1u<<i))
        out.observe(t,row.ssid,!!row.password[0]!=!!(incompatible&(1u<<i)));
    }
  }
  void connect(const Wifi &row){
    assert(enabled && !active);
    tried+=row.ssid;
    attempt=now();active=1u<<(row.ssid[0]-'a');
    assert(row.ssid[0]=='e'?!row.password[0]:!strcmp(row.password,"fixture!"));
  }
  Phase phase(const Wifi &)const{
    if(wrong&active)return Phase::WrongNetwork;
    if(active&rejected)return Phase::Rejected;
    if((active&succeeds) && now()-attempt>=timeToJoin)return Phase::Ready;
    // Simulate a stale driver result on subsequent attempts.
    if(disconnected && now()-attempt<1400)return Phase::Rejected;
    return Phase::Connecting;
  }
  void disconnect(){assert(active);++disconnected;active=0;}
};
int main(){
  Table list;
  for(const Wifi &row:{Wifi{"e",""},Wifi{"d","fixture!"},Wifi{"c","fixture!"},Wifi{"b","fixture!"},Wifi{"a","fixture!"}})
    assert(list.prefer(row));
  assert(list.good() && list.count==5);
  auto run=[&](TestRadio &r,const char *only=nullptr,unsigned budget=15500){
    const auto start=r.now();
    const auto i=associate(list,r,[]{return false;},budget,only);
    assert(r.now()-start<=budget+165);
    return i;
  };
  TestRadio a;
  a.succeeds=31;
  assert(run(a)==1 && a.tried=="a" && a.scans==1);
  a={};a.visible=12;a.succeeds=31;
  assert(run(a)==3 && a.tried=="c");
  a={};a.visible=0;a.succeeds=2;
  assert(run(a)==2 && a.tried=="ab" && a.disconnected==1);
  a={};a.succeeds=16;
  assert(run(a)==5 && a.tried=="abcde");
  a={};a.succeeds=16;a.visible=0;a.clock=UINT32_MAX-3900;
  assert(run(a)==5 && a.tried=="abcde");
  a={};a.succeeds=2;a.incompatible=1;
  assert(run(a)==2 && a.tried=="b");
  a={};a.succeeds=4;a.wrong=1;a.rejected=2;
  assert(run(a)==3 && a.tried=="abc" && a.disconnected==2);
  a={};a.succeeds=31;a.fail=true;
  assert(!run(a) && !a.scans && a.tried.empty());
  a={};a.succeeds=31;list.enabled=0;assert(!run(a) && !a.enabled);list.enabled=1;
  a={};a.succeeds=31;
  assert(!associate(list,a,[]{return true;},16500) && !a.enabled);
  a={};a.succeeds=31;
  assert(!associate(list,a,[&]{return a.now()>=2150;},16500));
  assert(a.tried=="a" && a.disconnected==1 && a.now()==2150);
  a={};a.succeeds=30;a.rejected=1;
  assert(!run(a,"a") && a.tried=="a" && !a.scans);
  a={};a.succeeds=31;
  assert(!run(a,"b") && !a.enabled);
  assert(run(a,"a")==1 && a.tried=="a" && !a.scans);
  a={};a.succeeds=2;a.visible=1;a.rejected=1;
  assert(run(a)==2 && a.tried=="ab");
  a={};assert(!run(a) && a.disconnected==5);
  list={};a={};assert(!run(a) && !a.enabled);
  assert(list.prefer({"a","fixture!"}));
  a.succeeds=1;
  assert(run(a)==1 && !a.scans);
  puts("Wi-Fi driver policy: five candidates, hidden networks, security, deadlines, rollover, cancellation and HTTP isolation OK");
}
