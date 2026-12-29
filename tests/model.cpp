#include "orbit_keys.h"
#include "approval.h"
#include "reminders.h"
#include "answer.h"
#include "appearance.h"
#include "weather_wire.h"
#include "panel_radio.h"
#include <cassert>
#include <cstdio>
#include <random>

static int randomBytes(void *,unsigned char *dest,size_t len) {
  static std::mt19937 rng{318};
  for(size_t i=0;i<len;i++) dest[i]=rng()&255;
  return 0;
}
static void clocks() {
  using namespace Mica;
  auto put=[](const char *s){return answer.part((const uint8_t *)s,strlen(s));};
  Answer::Text text;
  assert(!put("-unbound")&&!put("+\xc0\x80")&&!put("=\xf5\x80\x80\x80")&&!put("=\xed\xa0\x80"));
  assert(put("+Torn")&&!answer.copy(text)&&put(". complet!"));
  assert(answer.copy(text)&&!strcmp(text.value,"Torn complet!"));
  assert(!put(". stale")&&!answer.ready()&&put("=Òrbita")&&answer.ready());
  std::string full(Answer::limit,'x');
  assert(put(("="+full).c_str())&&answer.copy(text)&&strlen(text.value)==Answer::limit);
  assert(!put(("="+full+"x").c_str())&&!answer.copy(text));
  assert(put(("+"+full).c_str())&&!put(".x"));
  answer.clear();
  assert(!answer.copy(text));
  assert(inflection("Ho sento!") == Tone::Gentle && inflection("Auguri!") == Tone::Excited);
  assert(inflection("What now?")==Tone::Question && inflection("Gracias.")==Tone::Joyful);
  assert(inflection("Ara són les cinc.")==Tone::Calm);
  { // Schema 2 padding may be arbitrary. Do not lose RC7 app targets.
    Options prev;
    prev.schema=2;prev.triple=Buttons::App;strcpy(prev.targets[1],"llanterna");
    prev.swipes=0xfd;prev.lightTone=0xfa;prev.lightLevel=0xfb;
    assert(migratePrefs(prev) && prev.valid() && prev.schema==5);
    assert(prev.swipes==QuickApps && !prev.lightTone && prev.lightLevel==3);
    assert(prev.triple==Buttons::App && !strcmp(prev.targets[1],"llanterna"));
    prev.swipes=QuickAlerts;assert(prev.valid());
    prev.swipes=AlertsApps;assert(prev.valid());
    prev.swipes=SwipeCount;assert(!prev.valid());prev.swipes=QuickApps;
    prev.lightTone=3;assert(!prev.valid());prev.lightTone=2;
    prev.lightLevel=0;assert(!prev.valid());prev.lightLevel=4;assert(!prev.valid());
  }
  {
    Options prev;
    prev.schema=3;prev.face=7;prev.lightTone=2;prev.lightLevel=1;prev.swipes=AlertsApps;
    strcpy(prev.name,"Llumeta");
    Options fresh;
    memcpy(&fresh,&prev,prefsV3);
    assert(migratePrefs(fresh) && fresh.valid() && !fresh.home.custom());
    assert(fresh.face==7 && fresh.swipes==AlertsApps && fresh.lightTone==2 && fresh.lightLevel==1 && !strcmp(fresh.name,"Llumeta"));
    prev.face=8;assert(!migratePrefs(prev));
    HomeOrder order;
    assert(!order.custom() && order.valid() && !strcmp(order.visible(0x35f,false).pages,"012346"));
    assert(order.append('1') && !order.append('1') && !order.append('X'));
    assert(order.insert('D',0) && !order.remove('1') && !order.remove('0'));
    assert(order.append('4') && order.move(2,0) && !strcmp(order.pages,"4D1"));
    assert(order.firstClock()==4 && order.adjacent('4',1)=='D' && order.adjacent('4',1,true)=='1');
    assert(order.adjacent('4',-1)=='1' && order.adjacent('1',1)=='4');
    assert(!strcmp(order.visible(0x30f,true).pages,"DH1"));
    assert(order.remove('1') && !strcmp(order.visible(0x30f,false).pages,"0D"));
    order.uninstall(4);assert(!strcmp(order.pages,"0D"));
    for(auto invalid:{"D","FR","1D1","HBH5","2x"}){
      strcpy(order.pages,invalid);assert(!order.valid());
    }
    order={};
    for(auto c:HomeOrder::codes)if(c)assert(order.append(c));
    assert(order.valid() && order.size()==20 && order.clocks()==10 && !order.append('5'));
    assert(order.move(0,19) && order.move(19,0) && !strcmp(order.pages,HomeOrder::codes));
    order.pages[HomeOrder::limit]='D';assert(!order.valid());
  }
  {
    Options old;
    old.schema=4; old.face=9;strcpy(old.home.pages,"0123456789DWALRBVH");
    old.home.pages[19]=char(0xff);
    Options converted;
    memcpy(&converted,&old,prefsV4);
    assert(migratePrefs(converted) && converted.face==9 && converted.home.append('P') && converted.home.append('T'));
    assert(!strcmp(converted.home.visible(1023,true,true,true).pages,HomeOrder::codes));
    assert(!strcmp(converted.home.visible(1023,true).pages,old.home.pages));
    old.home.pages[18]='T';assert(!migratePrefs(old));
  }
  { // NVS migration keeps the legacy gesture and all user choices.
    Options prev;
    prev.schema=1;prev.speech=255;prev.volume=15;prev.shortcut=3;
    strcpy(prev.name,"Prova");
    Options fresh;
    memcpy(&fresh,&prev,legacyPrefs);
    assert(migratePrefs(fresh) && fresh.shortcut==3 && !fresh.speech && fresh.volume==15);
    assert(!strcmp(fresh.name,"Prova") && fresh.triple==Buttons::Menu && fresh.hold==Buttons::Quiet);
    for(unsigned i=0;i<3;i++){
      fresh.action(i)=Buttons::App;
      assert(!fresh.valid());
      strcpy(fresh.targets[i],"../app");assert(!fresh.valid());
      strcpy(fresh.targets[i],"app_12345678");assert(fresh.valid());
      fresh.action(i)=Buttons::Voice;assert(!fresh.valid());
      fresh.targets[i][0]=0;assert(fresh.valid());
      fresh.action(i)=17;assert(!fresh.valid());fresh.action(i)=15;
    }
    prev.shortcut=4;assert(!migratePrefs(prev));
    using B=Buttons::Recognizer;
    using G=Buttons::Gesture;
    for(uint32_t t:{100u,UINT32_MAX-55,UINT32_MAX-650}){
      B key;
      assert(key.update(t,true,true)==G::Idle);
      assert(key.update(t+40,false,false)==G::Idle);
      assert(key.update(t+40+B::gap,false,false)==G::Idle);
      assert(key.update(t+41+B::gap,false,false)==G::Single);
      for(int n:{2,3}) {
        for(int i=0;i<n;++i) {
          t+=B::gap+30;
          assert(key.update(t,true,true)==G::Idle);
          assert(key.update(t+30,false,false)==(i==2 ? G::Triple:G::Idle));
        }
        assert(key.update(t+B::gap+31,false,false)==(n==2 ? G::Double:G::Idle));
      }
      t+=2000;
      assert(key.update(t,true,false)==G::Idle);
      assert(key.update(t+80,true,true)==G::Idle);
      assert(key.update(t+79+B::threshold,false,true)==G::Idle);
      assert(key.update(t+80+B::threshold,false,true)==G::Long);
      assert(key.update(t+7200,false,true)==G::Idle);
      assert(key.update(t+7300,false,false)==G::Idle);
      assert(key.update(t+8500,false,false)==G::Idle);
      key.update(t,true,true);key.reset();
      assert(key.update(t+3000,false,true)==G::Idle);
    }
  }
  Options o;
  assert(o.valid() && o.pixel==1);
  uint8_t language=0;
  const char preset[]="H1432:L·luna";
  assert(appearance(preset,sizeof(preset)-1,o,language));
  assert(o.pixel==1 && o.color==4 && o.face==3 && language==2);
  char encoded[31];packAppearance(encoded,o,language);
  assert(!strcmp(encoded,preset));
  for (const char *bad:{"H1432:","H2000:A","H1500:A","H00A2:A","H1014:A","H1432:Luna ",
    "H1432: ","H1111:abcdefghijklmnopqrstuvwxy","H1432:\xc3","H1432:\n","H1432:🎤"})
    assert(!appearance(bad,strlen(bad),o,language));
  assert(!appearance("H1432:ok\0bad",12,o,language));
  assert(!strcmp(o.name,"L·luna"));
  assert(appearance("H0082:A",7,o,language) && o.face==8);
  assert(appearance("H0092:A",7,o,language) && o.face==9);
  assert(appearance("H0001:abcdefghijklmnopqrstuvwx",30,o,language));
  assert(o.valid() && language==1);
  o.pixel=2;assert(!o.valid());o.pixel=1;
  for (int i=6;i<8;i++) {
    setenv("TZ",zones[i],1);tzset();
    time_t jan=1767225600;
    tm local{};localtime_r(&jan,&local);
    assert(!strcmp(zoneLabels[i],i==6?"Sydney":"Chicago"));
    assert(local.tm_hour==(i==6 ? 11:18));
  }
  o.face=9;assert(o.valid());o.face=10;assert(!o.valid());o.face=0;
  o.alarm=1440;assert(!o.valid());o.alarm=0;
  o.zone=8;assert(!o.valid());o.zone=0;
  o.name[24]='*';assert(!o.valid());o.name[24]=0;
  setenv("TZ",madrid,1);tzset();
  LocalClock wall;
  wall.year=2028;wall.day=31;wall.month=1;
  wall.adjust(LocalClock::Month,1);assert(wall.day==29);
  wall.adjust(LocalClock::Year,-1);assert(wall.day==28);
  wall.adjust(LocalClock::Day,1);assert(wall.day==1);
  wall.adjust(LocalClock::Minute,-1);assert(wall.minute==59);
  wall.year=2026;wall.month=3;wall.day=29;wall.hour=2;
  assert(!wall.epoch());
  wall.hour=3;
  auto stamp=wall.epoch();
  assert(validTime(stamp));
  LocalClock restored;
  restored.load(stamp,0);
  assert(restored.hour==3 && restored.minute==59 && restored.day==29 && restored.month==3);
  wall.minute=30;wall.hour=1;
  const auto spring=wall.epoch();
  assert(!nextAlarm(0,400) && !nextAlarm(spring,1440));
  assert(!nextAlarm(spring,150)); // 02:30 does not exist in Madrid
  assert(nextAlarm(spring,210)==spring+3600);
  wall.month=10;wall.day=25;
  const auto autumn=wall.epoch();
  assert(nextAlarm(autumn,150)==autumn+3600);
  assert(nextAlarm(autumn+3600,150)==autumn+7200);
  assert(nextAlarm(autumn+3601,150)==autumn+7200);
  assert(nextAlarm(autumn+7201,150)==autumn+7200+86400);
  assert(nextAlarm(autumn,90)==autumn+25*3600);
  setenv("TZ","UTC0",1);tzset();
  Chrono c;
  const int64_t t=5000000000;
  c.toggle(t);
  c.lapOrReset(t+112);
  c.toggle(t+235);
  assert(c.split==112 && c.elapsed(t+2000)==235);
  c.toggle(t+5000);
  assert(c.elapsed(t+5117)==352);
  c.toggle(t+5300);
  c.lapOrReset(t+5400);
  assert(!c.elapsed(t+6100) && !c.split);
  c.countdown(t);
  assert(c.wakeIn(t,60000)==60000 && c.wakeIn(t,0)==300000);
  c.countdown(t+5000);
  assert(!c.timer && c.left==295000);
  c.countdown(t+10000);
  assert(c.wakeIn(t+301000,60000)==4000);
  assert(c.wakeIn(t+305000,0)==1);
  c.tick(t+305000,o,nullptr);
  assert(c.bell==Chrono::Timer && !c.timer);
  c.tick(t+365000,o,nullptr);
  assert(c.bell==Chrono::None);
  tm first{}; first.tm_year=126; first.tm_yday=180;
  o.daily=true;
  c.tick(t+365001,o,&first);
  assert(c.bell==Chrono::Alarm);
  c.bell=Chrono::None;
  c.tick(t+375004,o,&first);
  assert(c.bell==Chrono::None);
  first.tm_yday++;
  c.tick(t+86500000,o,&first);
  assert(c.bell==Chrono::Alarm);
  assert(!validTime(0) && validTime(1797107600));
  assert(due(101,0xfffffff0) && !due(0xfffffff0,101));
  assert(syncDelay(true,false,0)==3600000 && syncDelay(false,false,0)==86400000);
  assert(syncDelay(false,false,1)==60000 && syncDelay(false,true,1)==300000);
  assert(syncDelay(false,true,7)==3600000 && syncDelay(true,false,253)==3600000);
  assert(weatherIcon(0)==1 && weatherIcon(1)==0 && weatherIcon(3)==2 && weatherIcon(61)==3);
}
static void spirit() {
  using namespace Mica;
  Spirit s;
  s.traits.seed=454;
  s.tick(0xfffffff0,10,80,0,true,false);
  assert(s.mood==Joy && s.traits.pats==1);
  s.tick(43,10,80,1,false,false);
  assert(s.mood==Joy && s.traits.motion==1);
  s.tick(3300,10,80,3,false,false);
  assert(s.mood==Curious);
  s.traits.nextDay(10);
  assert(s.traits.morning(7) && !s.traits.morning(10) && !s.traits.morning(14));
  s.traits.pats=50;
  s.traits.nextDay(11);
  const auto trust=s.traits.trust;
  assert(trust>.5f && s.traits.motion==0 && s.traits.pats==0);
  s.traits.nextDay(8); s.traits.nextDay(11);
  assert(s.traits.trust==trust);
  int sleeping=0;
  for(uint32_t i=0;i<1000;i++) {
    s.tick(13000+i*7000,0,10,3,false,false);
    sleeping+=s.mood==Drowsy;
  }
  assert(sleeping>900);
}
static void game() {
  using namespace Orbit;
  Match a,b;
  Key k(randomBytes),l(randomBytes);
  uint8_t x[16]{},y[16]{};
  uint32_t first=0,second=0;
  assert(k.begin() && l.begin());
  assert(!k.pair(k.hello,a,x,first));
  Hello fake;
  assert(!k.pair(fake,a,x,first));
  fake.key[0]=1;
  assert(!k.pair(fake,a,x,first));
  assert(k.pair(l.hello,a,x,first));
  assert(l.pair(k.hello,b,y,second));
  assert(!memcmp(x,y,16) && first==second && first<1000000 && a.host!=b.host);
  assert(!memcmp(a.ticket,b.ticket,8));
  auto &left=a.host?a:b;
  auto &right=a.host?b:a;
  left.accepted=true;
  auto f=left.outgoing("Eva");
  assert(f.name[0]==0);
  auto invalid=f; invalid.ticket[2]^=1;
  assert(!right.receive(invalid,10));
  invalid=f; invalid.paddle=-170;assert(!right.receive(invalid,10));
  assert(right.receive(f,10) && !right.receive(f,10));
  assert(!right.joined());
  right.accepted=true;
  assert(left.receive(right.outgoing("Nil"),20));
  assert(left.joined() && !strcmp(left.peer.name,"Nil"));
  assert(right.receive(left.outgoing("Eva"),30));
  assert(right.joined() && !strcmp(right.peer.name,"Eva"));
  left.greet(80);right.greet(100);
  assert(left.receive(right.outgoing("Nil"),110) && right.receive(left.outgoing("Eva"),111));
  assert(left.mutual && right.mutual);
  uint32_t time=120;
  for(int round=1;round<=3;round++) {
    left.invite(); right.invite();
    for (int i=0;i<1500;i++,time+=17) {
      left.tick(time,.017f,round==2?-81:81);
      right.tick(time,.017f,81);
      if (i%2 && i%5) left.receive(right.outgoing("Nil"),time);
      if (i%2 && i%7) right.receive(left.outgoing("Eva"),time);
      assert(fabsf(left.court.x)<=314 && fabsf(left.court.y)<=108.1f);
      if (right.round==round && right.court.finished()) break;
    }
    assert(right.round==round && left.court.finished() && right.court.finished());
    assert(!memcmp(left.court.score,right.court.score,2));
  }
  Court practice;
  for(int i=0;i<2500 && !practice.finished();i++) practice.step(.016f,true);
  assert(practice.finished());
}
static Mica::Reminder nv[Mica::Reminders::capacity];
static bool fault;
bool Mica::storeReminder(unsigned index,const Reminder &data) {
  if(fault)return false;
  nv[index]=data;return true;
}
static void alerts() {
  using namespace Mica;
  Reminders q(storeReminder);
  const time_t stamp=1800090000;
  assert(!q.count() && q.next()==-1 && q.find(0)==-1 && q.wakeIn(stamp,70000)==70000);
  assert(!q.add(stamp,0,"Error") && !q.add(stamp,1441,"Error") && !q.add(10000,1,"Error"));
  assert(!q.add(stamp,15,"  ") && !q.add(stamp,1,"🎤") && !q.add(stamp,1,"A\tB"));
  assert(!q.add(stamp,1,std::string(80,'a').c_str()) && !q.add(4102444799LL,1,"End"));
  fault=true;
  assert(!q.add(stamp,20,"No storage") && !q.count());
  fault=false;
  assert(q.add(stamp,120,"Pausa") && q.add(stamp,5,"Pèsols") && q.add(stamp,5,"Arròs"));
  assert(q.find(0)==1 && q.find(1)==2 && q.find(2)==0);
  assert(q.wakeIn(0,200000)==200000 && q.wakeIn(stamp+220,90000)==80000);
  assert(q.take(0)==-1 && q.take(stamp+299)==-1 && q.take(stamp+300)==1);
  assert(q.find(2)==1 && q.next()==2 && q.wakeIn(stamp+300,80000)==1);
  assert(q.take(stamp+301)==2 && q.take(stamp+301)==-1 && q.snooze(1,stamp+303));
  Reminders reboot(storeReminder);
  for(unsigned i=0;i<Reminders::capacity;i++)reboot.restore(i,nv[i]);
  assert(reboot.count()==3 && reboot.next()==1 && reboot.read(1).utc==stamp+603);
  assert(!strcmp(reboot.read(2).label,"Arròs") && reboot.read(2).notified);
  assert(!reboot.erase(-1) && !reboot.erase(6));
  fault=true;
  assert(!reboot.erase(2) && reboot.count()==3);
  fault=false;
  assert(reboot.erase(2) && !nv[2].utc && reboot.count()==2);
  for(int i=0;i<4;i++)assert(reboot.add(stamp,1440,"Demà"));
  assert(!reboot.add(stamp,60,"Sense espai"));
  for (int i=0;i<6;i++)assert(reboot.find(i)>=0);
  assert(reboot.find(6)==-1);
  Reminders wake(storeReminder);
  assert(!wake.at(stamp,stamp,"No",true) && !wake.at(stamp,stamp+99999,"No",true));
  assert(wake.at(stamp,stamp+3600,"Alarma",true) && wake.add(stamp,60,"Farina"));
  assert(wake.find(0)==0 && wake.find(1)==1 && wake.read(0).alarm() && !wake.read(0).past());
  assert(wake.take(stamp+3600)==0 && wake.next()==1 && wake.find(0)==1 && wake.find(1)==0);
  assert(wake.read(0).alarm() && wake.read(0).past());
  assert(wake.snooze(0,stamp+3600) && !wake.read(0).past() && wake.read(0).alarm());
  Reminders afterReboot(storeReminder);
  afterReboot.restore(0,nv[0]);
  assert(afterReboot.take(stamp+3899)==-1 && afterReboot.take(stamp+3900)==0 && afterReboot.read(0).alarm());
  puts("Local alerts: ordering, capacity, flash failures, same instant, snooze, restart and time loss OK");
}
static void transactions() {
  using namespace Mica;
  Forecast f;
  const char *packet="332,1797390000,-2,0,14,1,22,3,32,95";
  assert(decodeForecast(packet,332,1797393420,f));
  assert(f.icon[3]==3 && f.temperature[0]==-2 && f.times[3]==1797400800);
  assert(!decodeForecast(packet,331,1797393420,f));
  assert(!decodeForecast(packet,332,1797393800,f));
  assert(!decodeForecast("1,1797390000,13,9,13,3,30,4,91,9",1,1797390000,f));
  assert(!decodeForecast("1,1797390000,3,-1,1,2,2,4,23,2",1,1797390000,f));
  assert(!decodeForecast("1,1797390000,2,3",1,1797390000,f));
  assert(!decodeForecast("1,1797390000,1,1,1,1,1,1,1,1,",1,1797390000,f));
  Approval a;
  auto send=[&](const char *s){return a.receive(true,(const uint8_t *)s,strlen(s),0xfffffff0u);};
  char out[11];
  for (auto s:{"0","00000000T2","000a121bT-5","000a121bT181","12345678Xtemporal","00112233R\n","efefefefS   "})
    assert(!send(s));
  for(auto s:{"0af12345B5","0af12345B5 ","0af12345B0 prova","0af12345B-1 prova","0af12345B99999 prova","0af12345B1441 prova"})
    assert(!send(s));
  assert(send("0af12345B5 🔔") && !a.view().token);
  assert(a.response(true,410,out) && !strcmp(out,"J0af12345!"));
  assert(send("0af12345B5 Trucar a la Maria") && !strcmp(a.view().text,"Trucar a la Maria"));
  assert(a.view().minutes==5 && a.choose(0xaf12345,true,400) && a.response(true,410,out) && !strcmp(out,"J0af12345!"));
  assert(send("0af12345B1440 Passeig") && a.view().minutes==1440);
  assert(a.choose(0xaf12345,true,400,[](const Offer &o){return o.minutes==1440;}) && a.response(true,410,out) && !strcmp(out,"J0af12345+"));
  for(auto s:{"0af12345K23:60","0af12345K24:00","0af12345A02:05Z","0af12345K+7:12","0af12345A7:15","0af12345C!","0af12345C--"})
    assert(!send(s));
  assert(send("0af12345K23:59") && a.view().minutes==1439);
  assert(a.choose(0xaf12345,true,400) && a.response(true,410,out) && !strcmp(out,"J0af12345!"));
  assert(send("0af12345A00:00") && a.view().minutes==0 && !strcmp(a.view().text,"00:00"));
  assert(a.choose(0xaf12345,true,400,[](const Offer &o){return o.kind=='A';}) && a.response(true,410,out) && !strcmp(out,"J0af12345+"));
  assert(send("0af12345C-") && a.choose(0xaf12345,false,400) && a.response(true,410,out) && !strcmp(out,"J0af12345-"));
  assert(send("000a121bT15"));
  assert(!a.choose(0xa121b,true,10) && !a.choose(0xa121a,true,400));
  assert(a.view().minutes==15 && !send("00000fe2T12"));
  assert(a.choose(0xa121b,true,400) && !a.choose(0xa121b,true,401));
  assert(!a.response(false,410,out));
  assert(a.response(true,410,out) && !strcmp(out,"J000a121b+"));
  assert(!a.response(true,420,out));
  assert(send("12345678SLlet"));
  assert(!a.choose(0x12345678,true,45001));
  assert(a.response(true,45002,out) && !strcmp(out,"J12345678-"));
  puts("Local tool action approval, deadline, replay and four-hour forecast OK");
}
static void panel() {
  using namespace Mica;
  PanelRadio::List list;
  auto seen=[&](const char *name){return list.add(reinterpret_cast<const uint8_t *>(name),-63,true);};
  assert(seen("Montseny") && !seen("Montseny") && seen("Ordis · 2,4G"));
  assert(seen("12345678901234567890123456789012") && !seen("") && !seen("123456789012345678901234567890123"));
  assert(!seen("\xff") && !seen("a\tb") && list.count==3);
  assert(list.rows[0].password && list.rows[1].signal==-63 && !strcmp(list.rows[0].ssid,"Montseny"));
  for (unsigned i=list.count;i<PanelRadio::List::limit;++i) assert(seen(std::to_string(i).c_str()));
  assert(!seen("over limit"));
  auto fits=[](const char *s){return configShape(s,strlen(s));};
  assert(fits(R"({"bridge":{"ca":"\n\n","token":"[]{}\""},"name":"A\\u0000"})"));
  assert(!fits(R"({"name":"A\u0000B"})") && !fits(R"({"x":{"y":{"z":1}}})"));
  assert(!fits(R"({"n": [1]})") && !fits("}") && !fits("{") && !fits("\"") && !configShape("{}\0",3));
}
static void trust(){
  namespace Net=Mica::Wireless;
  Net::Table original,next;
  assert(original.prefer({"Oficina","test-abc"}) && original.prefer({"Casa","test-def"}));
  assert(original.prefer({"Oberta",""}));
  original.schema=Net::previousFormat;
  original.trust[1]=Net::Home;
  assert(original.migrate() && original.good() && original.trust[1]==Net::Internet);
  const int slots[]={0,1,2};
  uint8_t bytes[Net::maximum]{};
  auto edited=original.view();
  edited.names[1].trust=Net::Home;edited.names[2].trust=Net::Trusted;
  auto n=Net::encode(bytes,edited,slots,3,true,nullptr,true);
  assert(bytes[1]==2 && !Net::decode(bytes,n,original,next));
  assert(next.trust[0]==Net::Internet && next.trust[1]==Net::Home && next.trust[2]==Net::Trusted);
  auto state=next.view();state.last=2;assert(!state.trusted());
  state.state=Net::Link::Connected;assert(state.trusted());
  state.last=1;assert(!state.trusted());state.last=3;assert(state.trusted());
  state.enabled=false;assert(!state.trusted());
  auto saved=next;
  // No trust by merge, malformed flag or open network.
  bytes[2]=1;assert(Net::decode(bytes,n,original,next));bytes[2]=0;
  bytes[Net::header]|=64;assert(Net::decode(bytes,n,original,next));
  bytes[Net::header]|=128;assert(Net::decode(bytes,n,original,next));
  // An older Pocket may reorder existing entries. Labels follow the saved
  // credential, never its position or a new row using the same SSID.
  const int legacy[]={2,0,1};
  n=Net::encode(bytes,saved.view(),legacy,3,true);
  assert(bytes[1]==1 && !Net::decode(bytes,n,saved,next));
  assert(next.trust[0]==Net::Trusted && !next.trust[1] && next.trust[2]==Net::Home);
  auto live=saved.view();live.last=2;live.state=Net::Link::Connected;
  auto retained=next.view();next.retain(retained,saved,live);
  assert(retained.last==3 && retained.trusted());
  auto editedTable=next;editedTable.trust[2]=Net::Internet;
  retained=editedTable.view();editedTable.retain(retained,saved,live);
  assert(retained.state==Net::Link::Connected && !retained.trusted());
  assert(editedTable.prefer({"Casa","new-password"}));
  retained=editedTable.view();editedTable.retain(retained,saved,live);
  assert(retained.state==Net::Link::Idle && !retained.last);
  next.enabled=false;retained=next.view();next.retain(retained,saved,live);
  assert(retained.state==Net::Link::Idle && !retained.last);
  next.enabled=true;
  next.remove(1);
  assert(next.good() && next.trust[1]==Net::Home && !next.trust[2]);
  assert(next.prefer({"Casa","test-changed"}) && !next.trust[0] && next.trust[1]==Net::Trusted);
  next.remove(1);assert(next.prefer({"Oficina","test-abc"}) && !next.trust[0]);
  assert(original.prefer({"Casa","test-def"}) && !original.trust[0]);
  puts("Local access · opt-in only, legacy migration and reordering, no trust on open/replaced networks OK");
}
static void wireless(){
  using namespace Mica;
  using namespace Mica::Wireless;
  Table saved,next;
  assert(saved.good() && saved.prefer({"Casa","segur123"}) && saved.prefer({"Taller","segur456"}));
  assert(saved.prefer({"Mòbil","password"}) && saved.prefer({"Casa","nova clau"}));
  assert(saved.good() && saved.count==3 && !strcmp(saved.rows[0].ssid,"Casa"));
  assert(!saved.prefer({"","no empty"}) && !saved.prefer({"x","short"}));
  assert(saved.prefer({"Lliure",""}) && saved.prefer({"Escola","password"}));
  assert(!saved.prefer({"Sisena","password"}) && saved.good() && saved.count==limit);
  assert(saved.prefer({"Mòbil","new secret"}) && saved.count==limit);
  assert(!strcmp(saved.rows[0].ssid,"Mòbil") && !strcmp(saved.rows[0].password,"new secret"));
  assert(saved.prefer({}) && saved.count==4 && !saved.rows[4].ssid[0] && !saved.rows[4].password[0]);
  const auto visible=saved.view();
  assert(visible.names[0].secured && !visible.names[1].secured);
  int order[]={2,1,-1,0};
  uint8_t bytes[maximum]{};
  Wifi newWifi{"Telèfon","clau nova"};
  const auto len=encode(bytes,visible,order,4,false,&newWifi);
  assert(len && !decode(bytes,len,saved,next) && next.good() && !next.enabled);
  assert(!strcmp(next.rows[0].password,"nova clau") && !strcmp(next.rows[2].ssid,"Telèfon") && next.count==4);
  for(unsigned i=0;i<len;++i)assert(decode(bytes,i,saved,next));
  assert(decode(bytes,len+1,saved,next));
  saved.advance();assert(!strcmp(decode(bytes,len,saved,next),"!stale"));
  auto make=[&](unsigned n){return encode(bytes,saved.view(),order,n,true,&newWifi);};
  order[0]=order[1]=0;
  auto n=make(2);assert(n && decode(bytes,n,saved,next));
  order[0]=-1;
  n=make(1);bytes[2]=1;memset(bytes+5,0,4);
  assert(!decode(bytes,n,saved,next) && next.count==5 && next.good());
  assert(!strcmp(next.rows[0].ssid,"Telèfon") && !strcmp(next.rows[1].ssid,"Escola"));
  Table full=next;
  bytes[11]='A';assert(!strcmp(decode(bytes,n,full,next),"!netfull"));
  bytes[11]=0;assert(decode(bytes,n,saved,next));
  n=make(0);assert(!decode(bytes,n,saved,next) && next.count==0 && next.good());
  Candidates scan;
  scan.observe(full,"Casa",true);scan.observe(full,"Escola",false);scan.observe(full,"Telèfon",true);
  unsigned tried=0;
  assert(scan.take(full,tried)==0 && scan.take(full,tried)==3);
  assert(scan.take(full,tried)==2 && scan.take(full,tried)==4 && scan.take(full,tried)==-1);
  full.enabled=0;tried=0;assert(scan.take(full,tried)==-1);
  full.enabled=1;full.count=6;assert(!full.good());
  std::mt19937 rng{711};
  for(unsigned i=0;i<20000;i++){
    n=make(1);bytes[rng()%n]=uint8_t(rng());
    if(!decode(bytes,n,saved,next))assert(next.good());
  }
  puts("Five Wi-Fi networks, priority and fallback, no credential echo, stale edits, migration and damaged frames OK");
}
int main() {
  trust();wireless();panel();clocks();spirit();game();alerts();transactions();
  puts("Time, alarm, countdown, stopwatch, settings, mood, sync retry, X25519, consent, loss and rematch OK");
}
