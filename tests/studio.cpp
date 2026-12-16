#include <Arduino.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include "device.h"
#include "recordings.h"
#include "studio.h"

namespace Mica {
std::atomic<bool> locked,closing,otaPending;
Options prefs;
Options options(){return prefs;}
void change(const Options &v){prefs=v;}
}
static RecordingState state=RecordingState::Idle;
RecordingState recordings_state(){return state;}
using namespace Studio;
using std::string;
static Link linkType=Link::Phone;
static bool send(const string &s){return input(linkType,s.data(),s.size());}
static string next(){
  poll();
  char row[replySize];
  if(!response(linkType,row))return "";
  assert(!strncmp(row,"@deadbeef",9));return row+9;
}
static string hex(unsigned n,int width=8) {
  char text[16];snprintf(text,sizeof(text),"%0*x",width,n);return text;
}
static string readApp(const string &name) {
  std::ifstream file("apps/"+name+".micaapp",std::ios::binary);
  assert(file);
  return string(std::istreambuf_iterator<char>(file),{});
}
static string announce(const string &data,char kind='A') {
  return string("@+deadbeef")+kind+hex(unsigned(data.size()),4)+hex(checksum(data.data(),data.size()));
}
static void transfer(const string &data,char kind='A',bool altered=false) {
  assert(send(announce(data,kind)));
  assert(!send("@?deadbeef") && !send("@=deadbeef") && !send("@:deadbeef0001x"));
  for(unsigned i=0;i<data.size();i+=chunkSize) {
    auto packet="@:deadbeef"+hex(i,4)+data.substr(i,chunkSize);
    if(altered && !i)packet.back()^=4;
    assert(send(packet) && !send(packet));
    assert(next().empty());
    hostms+=23;
  }
  assert(send("@=deadbeef") && !send("@=deadbeef"));
}
static Ticket request() {
  assert(next()=="?");
  Ticket ticket;assert(pending(ticket) && busy());
  assert(!decide(ticket.token,true));
  hostms+=500;assert(!decide(2,true));
  return ticket;
}
static void approve(const string &expected="+",bool yes=true) {
  auto ticket=request();
  assert(decide(ticket.token,yes));
  assert(!pending(ticket));
  assert(next()==expected && !busy());
}
static Catalog all(){Catalog c;catalog(c);return c;}
static string drop(int slot,uint32_t crc){return "@-deadbeef"+std::to_string(slot)+hex(crc);}
int main() {
  assert(begin());poll();
  assert(checksum("123456789",9)==0xcbf43926);
  assert(all().available);
  assert(send("@?deadbeef"));
  assert(next().find("H|0|")==0 && next()=="=" && next().empty());
  auto a=readApp("aigua");
  assert(!send("@?00000000") && !send("@+deadbeefA100000123456") && !send("@?no!bueno"));
  assert(!send("@Mdeadbeef200") && !send("@Mdeadbeef020") && !send("@Mdeadbeef040"));
  assert(!send("@-deadbeef900000000"));
  assert(send("@Mdeadbeef19f"));assert(next()=="+" && all().hidden==Mini::hideable);
  Fixture::reboot();assert(all().hidden==Mini::hideable);
  const auto initial=Fixture::bytes();
  transfer(a,'A',true);assert(next()=="!crc");
  transfer("broken");assert(next()=="!format");
  Fixture::full(true);transfer(a);assert(next()=="!space");Fixture::full(false);
  state=RecordingState::Recording;transfer(a);assert(next()=="!busy");state=RecordingState::Idle;
  Mica::otaPending=true;transfer(a);assert(next()=="!busy");Mica::otaPending=false;
  assert(send(announce(a)) && send("@:deadbeef0000abc"));
  hostms+=15000;assert(!send("@:deadbeef0003abc") && next()=="!timeout");
  assert(send(announce(a)));cancel(linkType);assert(next().empty());
  transfer(a);auto ticket=request();
  hostms+=45000;assert(!decide(ticket.token,true) && next()=="!timeout");
  transfer(a);approve("!declined",false);
  transfer(a);ticket=request();
  Mica::locked=true;assert(!decide(ticket.token,true) && !send("@?deadbeef") && next().empty());Mica::locked=false;
  transfer(a);ticket=request();
  cancel(Link::Panel);assert(pending(ticket));cancel(Link::Phone);
  assert(!decide(ticket.token,true) && next().empty());
  transfer(a);ticket=request();
  assert(send("@Xdeadbeef") && !decide(ticket.token,true) && next().empty());
  assert(Fixture::bytes()==initial);
  transfer(a);approve();
  const auto written=Fixture::bytes();assert(written==initial+24+a.size());
  auto idx=all();assert(!strcmp(idx.apps[0].id,"aigua") && !idx.apps[1].bytes);
  const auto crc=idx.apps[0].crc;
  transfer(a);assert(next()=="!version");
  assert(open(0) && !open(1));
  assert(send(drop(0,crc)));assert(next()=="!active");
  Screen view;
  assert(show(view) && !strcmp(view.value,"0 / 8"));
  for(int n=0;n<6;n++)assert(show(view,0));
  assert(!strcmp(view.value,"6 / 8") && !strcmp(view.detail,"1500 ml"));
  close();poll();Fixture::reboot();
  assert(open(0) && show(view) && !strcmp(view.detail,"1500 ml"));
  Fixture::writeFailure(true);assert(show(view,0) && !flush() && show(view) && view.storageError);
  close();Fixture::reboot();
  assert(open(0) && show(view) && !strcmp(view.detail,"1500 ml"));close();
  auto newer=a;newer.replace(newer.find("|1|"),3,"|2|");
  transfer(newer);approve("!storage");
  assert(all().apps[0].revision==1 && Fixture::bytes()==written);
  Fixture::writeFailure(false);transfer(newer);approve();
  assert(all().apps[0].revision==2 && open(0) && show(view) && !strcmp(view.value,"0 / 8"));close();
  assert(send(drop(0,crc)) && next()=="!stale");
  assert(send(drop(0,all().apps[0].crc)));approve();
  assert(!open(0) && Fixture::bytes()==initial);
  linkType=Link::Panel;
  for(auto id:{"aigua","punts","daus","respira","compta","llengua","repartim","series"}) {
    transfer(readApp(id));approve();
  }
  auto extra=a;extra.replace(extra.find("aigua"),5,"nova");transfer(extra);assert(next()=="!slots");
  assert(open(3) && show(view,0) && !strcmp(view.value,"Inspira"));
  hostms+=4000;assert(show(view) && !strcmp(view.value,"Expira"));
  hostms+=6000;assert(show(view) && !strcmp(view.value,"Molt bé"));close();poll();
  string atlas(Pet::maxBytes,'\0');
  atlas.replace(0,4,"MPX1");atlas[4]=73;atlas[6]=3;atlas.replace(8,3,"Gat");
  transfer(atlas,'P');assert(next()=="!format");
  for(int n=0;n<73;n++)memset(atlas.data()+80+Pet::stride*n,0x21,15);
  transfer(atlas,'P');ticket=request();
  Pet::Pose out;
  assert(pose(out,Mica::Idle,Mica::Tone::Calm,500,0,true));
  assert(!pose(out,Mica::Idle,Mica::Tone::Calm,500,0));
  assert(decide(ticket.token,true) && next()=="+");
  auto petCRC=all().pet.crc;
  assert(!strcmp(Mica::prefs.name,"Gat") && Mica::prefs.pixel && !Mica::prefs.face);
  const auto installed=Fixture::bytes();
  Fixture::readFailure(petSlot);Fixture::reboot();
  assert(!all().available && !all().damaged && !open(0) && !all().apps[0].bytes);
  assert(send(drop(0,0)) && next()=="!storage" && Fixture::bytes()==installed);
  Fixture::readFailure(-1);hostms+=4900;poll();assert(!all().available);
  hostms+=100;poll();assert(all().available && !all().damaged && Fixture::bytes()==installed);
  assert(pose(out,Mica::Idle,Mica::Tone::Calm,500,0) && out.pixels[0]==0x21 && out.key==(petCRC^57));
  transfer(atlas,'P');assert(next()=="!same");
  assert(send("@?deadbeef") && next().find("H|415|")==0);
  for(unsigned i=0;i<8;i++)assert(next().find("A|"+std::to_string(i)+"|")==0);
  assert(next().find("P|51326|")==0 && next()=="=");
  assert(send(drop(petSlot,petCRC)));approve();assert(!strcmp(Mica::prefs.name,"Mica") && !all().pet.bytes);
  Fixture::damage(4);Fixture::reboot();
  assert(!open(4) && (all().damaged==16));
  for(unsigned i=0;i<8;i++) {assert(send(drop(i,all().apps[i].crc)));approve();}
  Fixture::reboot();assert(Fixture::bytes()==initial && all().damaged==0 && !all().pet.bytes);
  std::cout<<"Workshop BLE and web, cancellation, timeouts, storage failures, slots, app state, pet, corruption and deletion OK\n";
}
