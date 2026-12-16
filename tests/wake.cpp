#include "wake.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <sstream>
using namespace Mica;
namespace Mica {
Options settings;
Wake::Memory stored;
bool fault=false;
std::atomic<bool> locked;
Options options(){return settings;}
bool setDaily(unsigned m,bool e){if(fault || locked)return false;settings.alarm=m;settings.daily=e;return true;}
bool storeReminder(unsigned,const Reminder &){return !fault;}
bool Wake::save(const Wake::Memory &v){if(fault)return false;stored=v;return true;}
}
using std::string;
using std::to_string;
static time_t stamp(int month,int day,int hour,int minute) {
  tm local{};local.tm_year=126;local.tm_mon=month-1;local.tm_mday=day;
  local.tm_hour=hour;local.tm_min=minute;local.tm_isdst=-1;
  return mktime(&local);
}
static void dates(){
  setenv("TZ",madrid,1);tzset();
  const auto spring=stamp(3,29,1,30);
  const auto autumn=stamp(10,25,1,30);
  assert(Wake::following(spring,150,0)==stamp(3,30,2,30));
  assert(Wake::following(spring-86400+60*90,150,0)==stamp(3,30,2,30));
  assert(Wake::following(autumn,150,0)==autumn+3600);
  assert(Wake::following(autumn+3600,150,0)==autumn+3600);
  assert(Wake::following(autumn+3603,150,autumn+3600)==stamp(10,26,2,30));
  assert(Wake::following(autumn+3680,150,autumn+3600)==stamp(10,26,2,30));
  assert(Wake::following(autumn+3659,150,0)==autumn+3600);
  assert(Wake::following(autumn+3660,150,0)==autumn+7200);
  for(unsigned z=0;z<timezoneCount;z++) {
    setenv("TZ",zones[z],1);tzset();
    for(time_t t=stamp(1,1,0,0); t<stamp(12,31,23,59); t+=23*3600+37){
      for(auto minute:{0,1,31,90,120,150,210,312,951,1439}) {
        time_t alarm=Wake::following(t,minute,0);
        tm l{};
        assert(alarm>=t-t%60 && alarm<t+50*3600 && localtime_r(&alarm,&l));
        assert(l.tm_hour*60+l.tm_min==minute && l.tm_sec==0);
        assert(Wake::following(alarm,minute,0)==alarm);
        assert(Wake::localDay(Wake::following(alarm,minute,alarm))>Wake::localDay(alarm));
      }
    }
  }
  puts("Wake · 8 zones, spring gap, autumn fold, midnight, restart and next 12 months OK");
}
static void parser(){
  for(const char *s:{"?","?0000000000000000","?abc","?000000000000000z","=1,0,2","=1,1440,1","=0,120,1",
    "%0,1","%1,3","%1770000000,5","%1770000000,0","=4294967296,1,0","+1,99999999999","-1","!","~7,4","+1,-1","S-1,1770000000","S7,1770000000,",
    "A0,0","x88,0,1770000000","x1,8,1770000000","Z1,1770000000,0","S08,1770000000","Z7,1770000000,18446744073709551617"})
    assert(!Wake::Request{}.parse(s,strlen(s)));
  for(const char *s:{"?0123456789abcdef","=4294967295,1439,0","+1,0","-0000000000000001","~7,0","x1,7,1770000000",
    "S0,1770000000","Z7,1770000000,1770000300","A0,1770000000"})
    assert(Wake::Request{}.parse(s,strlen(s)));
  assert(!Wake::Request{}.parse("S1,1770000000\0",14));
}
int main(){
  dates();parser();
  setenv("TZ","UTC0",1);tzset();
  auto now=stamp(7,2,6,56);
  auto dueTime=now+4*60;
  uint32_t ms=0xfffffe00;
  int64_t uptime=0;
  Chrono clock;int active=-1;
  Wake::Sync link;
  settings.zone=1;
  auto step=[&](unsigned delta=17){
    ms+=delta;uptime+=delta;link.tick(clock,active,settings,reminders,now,uptime,ms);
  };
  auto send=[&](string line){assert(link.input(line.data(),line.size()));step();};
  auto reply=[&](bool urgent=false){
    bool can=false;char out[Wake::replySize];
    if(!link.response(out,ms,can))return string();
    assert(can==urgent);
    return string(out);
  };
  std::vector<uint32_t> plan;
  auto read=[&](){
    auto line=reply();
    if(line.rfind("U=",0)!=0)fprintf(stderr,"Unexpected snapshot %s\n",line.c_str());
    assert(line.rfind("U=",0)==0 && line.size()<Wake::replySize);
    plan.clear();
    std::istringstream input(line.substr(2));string token;
    while(getline(input,token,','))plan.push_back(std::stoul(token));
    assert(plan.size()==13 && plan[1]==1);
    return to_string(plan[0]);
  };
  const string key="?1234567890abcdef";
  const uint64_t client=0x1234567890abcdef;
  send("+1,420");assert(reply()=="U!pair");
  send(key);assert(reply()=="U!confirm");
  assert(link.pending()==client && !link.decide(client,true,ms));
  step(501);
  assert(!link.decide(1,true,ms));
  assert(link.decide(client,false,ms) && reply()=="U!no" && !link.shared());
  send(key);step(451);assert(link.decide(client,true,ms));
  auto rev=read();
  assert(link.shared() && plan[3]==0 && plan[5]==0 && stored.client==client);
  send("="+rev+",420,1");
  auto old=rev;rev=read();
  assert(rev!=old && plan[2]==420 && plan[3]==1 && plan[5]==dueTime);
  send("="+old+",17,0");assert(reply()=="U!changed" && rev==read() && settings.daily);
  fault=true;send("~"+rev+",1");assert(reply()=="U!save" && rev==read());
  fault=false;send("~"+rev+",2");rev=read();assert(plan[4]==2);
  assert(reminders.add(now,30,"Private"));
  send("+"+rev+",425");rev=read();
  assert(plan[6]==0 && plan[7]==dueTime+300);
  send("+"+rev+",425");assert(reply()=="U!duplicate" && read()==rev);
  send("x"+rev+",1,"+to_string(now+1800));assert(reply()=="U!changed" && read()==rev);
  assert(reminders.count()==2);
  send("x"+rev+",2,"+to_string(dueTime+300));rev=read();
  assert(plan[7]==0 && reminders.count()==1);
  assert(reply().empty());
  puts("Wake · consent, revision checks, 32-bit rollover, sound, one-offs, private reminders OK");
  locked=true;assert(!link.input(key.data(),key.size()) && !link.input("+1,999",6));
  now=dueTime;step();assert(link.firing()&&clock.bell==Chrono::Alarm && stored.last==now);
  const string occurrence="0,"+to_string(now);
  send("S0,"+to_string(now-1));assert(link.firing());
  assert(link.dismiss(clock,active,reminders,true,now,ms));
  auto urgent="UZ"+occurrence+","+to_string(now+300);
  assert(!link.firing() && reply(true)==urgent && reply().empty());
  step(762);assert(reply(true)==urgent);
  send("A"+occurrence);step(780);assert(reply().empty());
  assert(link.wakeIn(now,600000)==300000 && stored.later==now+300);
  locked=false;assert(reply()=="U!late");
  rev=read();assert(plan[5]==now+86400 && plan[12]==now+300);
  Wake::Sync fresh;fresh.restore(stored);Chrono other;int slot=-1;
  fresh.tick(other,slot,settings,reminders,now,0,10);
  assert(!fresh.firing() && fresh.shared() && fresh.snoozed()==now+300);
  now+=300;step();assert(link.firing());
  locked=true;send("S"+occurrence);assert(link.firing());
  auto again="7,"+to_string(now);
  send("S"+again);assert(!link.firing() && !stored.later && reply(true)=="US"+again+",0");
  send("A"+again);locked=false;assert(reply()=="U!late");rev=read();
  send("+"+rev+",427");rev=read();
  assert(plan[7]==now+120);
  link.disconnect();now+=120;step();assert(link.firing());
  assert(link.dismiss(clock,active,reminders,false,now,ms) && !link.firing() && reply().empty());
  send(key);assert(reply(true)=="US2,"+to_string(now)+",0");rev=read();assert(!plan[7]);
  send("A2,"+to_string(now));assert(reply().empty());
  send("%"+to_string(now+300)+",1");
  assert(link.mobile().state==Wake::Handset::Scheduled && !link.firing());
  send("%"+to_string(now+300)+",3");
  assert(clock.bell==Chrono::None); // impossible future active alarm
  locked=true;send("%"+to_string(now)+",2");
  assert(clock.bell==Chrono::Handset && link.stopMobile(ms));
  step();assert(clock.bell==Chrono::None && reply().empty());
  send("%0,0");send("%"+to_string(now)+",3");
  assert(clock.bell==Chrono::Handset && !link.stopMobile(ms));
  assert(reply(true)=="U%"+to_string(now)+",5" && !link.stopMobile(ms));
  step(4300);assert(link.mobile().state==Wake::Handset::Failed && reply().empty());
  send("%0,0");assert(clock.bell==Chrono::None && !link.mobile().when);
  locked=false;read();
  assert(link.revoke() && reply()=="U!off" && !stored.client);
  assert(!link.input("%1770000000,3",13));
  puts("Wake · external Android clock, missing action, single-use stop receipt and timeout OK");
  send(":1234567890abcdef");assert(reply()=="U!off" && !link.pending());
  send(key);step(45000);assert(reply()=="U!no" && !link.pending());
  puts("Wake · watch Snooze, phone Stop, ACK, replay, locked mode, persistence and reconnect OK");
  now+=86400-420;clock.timer=uptime+5;step();
  assert(link.firing() && clock.bell==Chrono::Alarm);
  assert(link.dismiss(clock,active,reminders,false,now,ms));
  step();assert(clock.bell==Chrono::Timer);clock.bell=Chrono::None;
  step();assert(!link.firing() && clock.bell==Chrono::Timed);
  puts("Wake · late private reminder and overlapping timer preserved OK");
}
