#include <host/ble_hs.h>
#include "ancs.h"
#include "ancs_wire.h"
#include "device.h"
using Bytes=std::vector<uint8_t>;
std::vector<std::string> events;
std::map<uint32_t,Mica::Card> cards;
namespace Mica {
std::atomic<bool> locked;
Options prefs;
Options options() {return prefs;}
void pushCard(const Card &card,bool agenda) {assert(!agenda && card.apple);cards[card.uid]=card;}
void clearCards(bool agenda) {assert(!agenda);cards.clear();}
void removeAppleCard(uint32_t key) {cards.erase(key);}
}
static void tick(uint32_t action=0) {hostms+=90;Ancs::poll(action);}
static void incoming(uint8_t kind,uint8_t id,uint8_t flags=0,uint8_t category=0) {
  os_mbuf signal{{kind,flags,category,1,id,0,0,0}};
  Ancs::receive(22,14,&signal);
  tick();
}
static void details(uint8_t id,std::initializer_list<std::pair<uint8_t,std::string>> attrs) {
  Bytes reply{0,id,0,0,0};
  for (const auto &[attr,s]:attrs) {
    reply.insert(reply.end(),{attr,uint8_t(s.size()),0});
    reply.insert(reply.end(),s.begin(),s.end());
  }
  for (auto v:reply) {
    os_mbuf m{{v}};
    Ancs::receive(22,20,&m);
  }
  tick();
}
int main() {
  using namespace Ancs;
  begin([](const char *s){events.emplace_back(s);return true;});
  refuse=true;assert(command(22,"1"));assert(events.back()=="Y!");
  refuse=false;
  assert(command(22,"0"));
  assert(!command(22,"+com.fake\tbad"));
  assert(command(22,"+com.apple.mobilephone") && command(22,"7"));
  assert(writes==std::vector<Bytes>({{22,1,0},{16,1,0}}) && events.back()=="Y=");
  incoming(0,1,4);
  assert(writes.size()==2);
  incoming(0,2);
  assert(writes.back()==Bytes({11,0,2,0,0,0,0}));
  details(2,{{0,"org.example.other"}});
  assert(cards.empty() && events.back()=="Y+org.example.other" && writes.size()==3);
  incoming(0,7,16,1);
  details(7,{{0,"com.apple.mobilephone"}});
  assert(writes.back()==Bytes({11,0,7,0,0,0,1,59,0,3,181,0,7}));
  details(7,{{1,"Joana"},{3,"Trucada entrant"},{7,"Rebutja"}});
  assert(cards.size()==1 && !strcmp(cards[7].title,"Joana") && !strcmp(cards[7].action,"Rebutja"));
  const auto code=cards[7].call;
  assert(code>>31);
  tick(code-1);assert(cards.size()==1);
  tick(code);
  assert(cards.empty() && writes.back()==Bytes({11,2,7,0,0,0,1}));
  auto n=writes.size();tick(code);assert(n==writes.size());
  incoming(0,6,16,1);details(6,{{0,"com.apple.mobilephone"}});
  incoming(2,6);details(6,{{1,"Hidden"},{3,""},{7,"Reject"}});
  assert(cards.empty());
  incoming(0,8,16,1);details(8,{{0,"com.apple.mobilephone"}});
  details(8,{{1,"Call"},{3,""},{7,"Reject"}});
  n=writes.size();hostms+=60000;tick(cards[8].call);assert(writes.size()==n);
  incoming(2,8);assert(cards.empty());
  Mica::locked=true;incoming(0,10);Mica::locked=false;
  Mica::prefs.dnd=true;incoming(0,11);Mica::prefs.dnd=false;
  assert(n==writes.size());
  command(22,"0");command(22,"+org.a");command(22,"1");
  incoming(0,12);details(12,{{0,"org.a"}});
  assert(cards.size()==1 && !strcmp(cards[12].title,"org.a") && !cards[12].call);
  incoming(1,12);assert(cards.empty());
  details(42,{{0,"org.a"}});assert(cards.empty());
  incoming(0,14);hostms+=4700;tick();details(14,{{0,"org.a"}});assert(cards.empty());
  incoming(0,15);command(22,"-");details(15,{{0,"org.a"}});
  assert(cards.empty() && writes.back()==Bytes({22,0,0}));
  end();
  puts("ANCS GATT discovery, denial, allowlists, fragmented attributes, privacy, expiry, cancellation and call actions OK");
}
