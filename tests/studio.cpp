#include <Arduino.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include "device.h"
#include "recordings.h"
#include "studio.h"
#include "../HaloWatch/src/catalogue.h"
#include "studio_usb.h"
#include "host/fixture_wifi.h"

namespace Mica {
std::atomic<bool> locked,closing,otaPending;
Wifi homeNetwork{"Prova",""};
Wifi network(){return homeNetwork;}
Options prefs;
Options options(){return prefs;}
void change(const Options &v){prefs=v;}
bool refuseHome=false;
bool setHome(const HomeOrder &order,unsigned face){
  if(refuseHome)return false;
  prefs.home=order;prefs.face=face;return true;
}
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
  return string("@+deadbeef")+kind+hex(unsigned(data.size()),data.size()>65535?6:4)+hex(checksum(data.data(),data.size()));
}
static void transfer(const string &data,char kind='A',bool altered=false) {
  assert(send(announce(data,kind)));
  assert(!send("@?deadbeef") && !send("@=deadbeef") && !send("@:deadbeef0001x"));
  const unsigned digits=data.size()>65535?6:4,chunk=chunkSize+4-digits;
  for(unsigned i=0;i<data.size();i+=chunk) {
    auto packet="@:deadbeef"+hex(i,digits)+data.substr(i,chunk);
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
static string drop(int slot,uint32_t crc){return "@-deadbeef"+hex(slot,1)+hex(crc);}
static string smoothAtlas(unsigned frames,unsigned unit){
  string atlas(Pet::detailHeader+2*frames,'\0');
  atlas.replace(0,4,"MPX2");atlas[4]=char(frames);atlas[6]=3;atlas[7]=char(unit);
  atlas.replace(8,3,"Sol");atlas[35]=char(255);atlas[39]=char(255);
  for(unsigned f=0;f<frames;++f){
    // Opaque red, three lower coverages, overlapping repeats, transparent
    // background. Deliberately exceed 64 KiB with literal colour blocks.
    string cell("\x03\xc1\x81\x41\x01\xc1\x04\x00",8);
    for(unsigned i=0;i<10;++i){
      cell+=char(127);cell+=string(128,char(193+((f+i)&1)));
    }
    unsigned left=156*unit*unit-1288;
    while(left){
      unsigned count=std::min(66u,left);
      if(count<3)cell+=char(count-1),cell+=string(count,0);
      else cell+=char(128+count-3),cell+=char(0);
      left-=count;
    }
    atlas[Pet::detailHeader+2*f]=char(cell.size());
    atlas[Pet::detailHeader+2*f+1]=char(cell.size()>>8);
    atlas+=cell;
  }
  return atlas;
}
static void checkSmooth(uint32_t old){
  for(unsigned unit:{8u,12u}){
    auto data=smoothAtlas(unit==8?57:73,unit);
    assert(data.size()>65535 && data.size()<Pet::maxBytes);
    const unsigned start=Pet::detailHeader+2*data[4];
    Pet::Scratch scratch;
    Pet::Info info;
    auto valid=[&](const string &s){
      return Pet::read(reinterpret_cast<const uint8_t *>(s.data()),s.size(),1,info,&scratch);
    };
    assert(valid(data) && !valid(data+"x") && !valid(data.substr(0,data.size()-1)));
    for(unsigned off:{7u,Pet::detailHeader+1,start+6}){
      auto corrupt=data;
      corrupt[off]=0;
      assert(!valid(corrupt));
    }
    auto corrupt=data;corrupt[start+1]=64;assert(!valid(corrupt));
    assert(!send("@+deadbeefP0c000100000000") && !send("@+deadbeefA01000000000000"));
    assert(send(announce(data,'P')));
    assert(!send("@:deadbeef0000X") && send("@:deadbeef000000X"));
    hostms+=15001;assert(next()=="!timeout" && all().pet.crc==old);
    transfer(data,'P',true);assert(next()=="!crc" && all().pet.crc==old);
    transfer(corrupt,'P');assert(next()=="!format" && all().pet.crc==old);
    transfer(data,'P');approve("!declined",false);assert(all().pet.crc==old);
    transfer(data,'P');auto ticket=request();
    assert(ticket.bytes==data.size() && all().pet.crc==old);
    Pet::Pose out;
    assert(pose(out,Mica::Thinking,Mica::Tone::Calm,0,-1,true) && out.detail);
    auto *plane=out.detail.get();
    assert(plane->width==12*unit && plane->height==13*unit && plane->index==45);
    assert(plane->rgb[0]==0xf8 && plane->alpha[0]==0xfb && plane->alpha[1]==0x84 &&
           plane->rgb[4]==0xf8 && plane->bounds[0]==0 && plane->bounds[1]==plane->width-1 &&
           plane->bounds[plane->height*2-2]>plane->bounds[plane->height*2-1]);
    assert(decide(ticket.token,true) && next()=="+");Fixture::reboot();
    assert(all().pet.bytes==data.size() && all().pet.crc==ticket.crc && !all().damaged);
    assert(pose(out,Mica::Idle,Mica::Tone::Calm,0,15) && out.detail.get()==plane &&
           plane->index==(unit==8?0:72) && plane->rgb[8]==0xf8);
    assert(pose(out,Mica::Idle,Mica::Tone::Calm,245,-1) && plane->index==1 && plane->rgb[8]==0xe007);
    old=ticket.crc;
  }
  assert(send(drop(petSlot,old)));approve();
  std::cout<<"MPX2 57/73 poses, alpha, six-digit BLE offsets, timeout, CRC, consent and MW3 persistence OK\n";
}
static string layout() {
  assert(send("@Kdeadbeef4") && !busy() && !send("@?deadbeef"));
  const string line=next();
  const auto pos=line.rfind('|');
  assert(line.rfind("K|4|",0)==0 && next()=="=" && pos!=string::npos);
  assert(line.substr(pos+1)==hex(checksum(line.data(),pos)));
  return line;
}
static string layoutData(const string &base,const string &body){
  return "L1|"+base.substr(base.rfind('|')+1)+"|"+body;
}
static void arrange() {
  const auto saved=Mica::prefs;
  Mica::prefs={};
  auto base=layout();
  assert(base.rfind("K|4|0||0|-,-,-,-|",0)==0);
  assert(!send(announce(string(14,'X'),'L')) && !send(announce(string(35,'X'),'L')));
  for(const string &bad:std::vector<string>{"0|0D0","0|DW","1|00","8|0A","0|0a","9|9@","X|0",string("0|0\0D",5)}){
    transfer(layoutData(base,bad),'L');assert(next()=="!format");
  }
  for(const auto body:{"4|4B","0|0D5","0|0H","0|0P","0|0T"}){
    transfer(layoutData(base,body),'L');assert(next()=="!stale");
  }
  const auto payload=layoutData(base,"8|8D0BA9");
  transfer(payload,'L',true);assert(next()=="!crc");
  transfer(payload,'L');approve("!declined",false);
  assert(layout()==base);
  transfer(payload,'L');
  auto offer=request();
  assert(offer.kind==Kind::Layout && offer.slot==8 && string(offer.title)=="8D0BA9");
  Mica::prefs.face=2;
  assert(decide(offer.token,true) && next()=="!stale" && !Mica::prefs.home.custom());
  transfer(payload,'L');assert(next()=="!stale");
  Mica::prefs.face=0;
  transfer(payload,'L');offer=request();
  state=RecordingState::Recording;
  assert(decide(offer.token,true) && next()=="!busy");state=RecordingState::Idle;
  Mica::prefs.alarm=555;
  transfer(payload,'L');approve();
  assert(layout().rfind("K|4|8|8D0BA9|0|-,-,-,-|",0)==0 && Mica::prefs.alarm==555);
  transfer(payload,'L');assert(next()=="!stale");
  for(auto channel:{Link::Panel,Link::Usb,Link::Demo,Link::Phone}){
    linkType=channel;
    const auto body=Mica::prefs.face?"0|0AL":"9|9W";
    transfer(layoutData(layout(),body),'L');
    if(channel==Link::Demo)assert(next()=="+");
    else approve();
    assert(layout().rfind(string("K|4|")+body+"|",0)==0);
  }
  Mica::prefs=saved;
  std::cout<<"Home arrangements: snapshot, consent, format, stale drafts, lock and cross-link readback OK\n";
}
static string design(const string &name);
static void home() {
  const auto initial=Fixture::bytes();
  const string key="eyJhbGciOi.IsolatedTestOnly.abcdefgh1234567890\n";
  const string config="MHA1\n1\n1\nhome.test\n8123\n4\nlight.llum\nLlum\n1\nsensor.cuina\nCuina\n0\n"
                      "camera.entrada\nEntrada\n0\ncamera.pati\nPati\n2\n";
  const string pem="-----BEGIN CERTIFICATE-----\n"+string(168,'A')+"\n-----END CERTIFICATE-----\n";
  const string raw=config+key+pem;
  const auto hash=hex(checksum(raw.data(),raw.size()));
  assert(send("@Ddeadbeef") && next()=="!stale");
  transfer(raw,'H');assert(next()=="!stale");
  transfer(raw,'A');assert(next()=="!format");
  auto app=readApp("casa");
  transfer(app+" ");assert(next()=="!format");
  transfer(app);approve();
  const auto id=all().apps[0].crc;
  Casa::View view;Casa::Profile credentials;
  assert(homeSlot()==0 && homeSlot(true)==-1 && !open(0) && openHome(0,view));
  assert(!readHome(credentials) && !pinHome(true) && !view.count);
  transfer(raw,'H');assert(next()=="!active");close();
  assert(send("@Ddeadbeef") && next()=="D|00000000|0|1|0|0|0|0|" && next()=="=");
  for(const auto &pair:std::vector<std::pair<string,string>>{
      {"light.llum","script.anything"},{"light.llum","light.llum/../../x"},{"sensor.cuina","light.llum"},
      {"home.test","a.example#b"},{"Cuina","Llum"},{"Llum","My|Fake"},{"cuina\nCuina\n0","cuina\nCuina\n1"},
      {"pati\nPati\n2","pati\nPati\n1"},{"pati\nPati\n2","pati\nPati\n3"},{"camera.pati","sensor.pati"},
      {"camera.entrada","camera.entrada?q=x"},{"camera.pati","camera.foo/bar"},{"light.llum","camera.llum"},
      {"8123","65536"},{"8123","08"},{"Isolated","bad\nthing"},{"BEGIN CERTIFICATE","BEGIN PRIVATE KEY"}}) {
    auto broken=raw;broken.replace(broken.find(pair.first),pair.first.size(),pair.second);
    transfer(broken,'H');assert(next()=="!format");
  }
  transfer(raw,'H');approve("!declined",false);
  assert(homeSlot(true)==-1);
  transfer(raw,'H');
  auto offer=request();
  assert(offer.kind==Kind::Home && offer.entities==4 && offer.controls==1 && offer.tls && !strcmp(offer.host,"home.test"));
  assert(decide(offer.token,true) && next()=="+");
  Fixture::reboot();
  assert(homeSlot(true)==0 && openHome(0,view) && view.custom && view.pinned && view.count==4);
  assert(readHome(credentials) && string(credentials.token)+"\n"==key && credentials.ca==pem);
  assert(send(drop(0,id)) && next()=="!active");
  assert(send("@Ddeadbeef") && next()=="D|"+hash+"|"+std::to_string(raw.size())+"|1|1|4|1|8123|home.test");
  assert(next()=="E|light.llum|Llum|1" && next()=="E|sensor.cuina|Cuina|0" &&
      next()=="E|camera.entrada|Entrada|0" && next()=="E|camera.pati|Pati|2" && next()=="=" && next().empty());
  assert(send("@?deadbeef") && next().rfind("H|",0)==0);
  assert(next()=="A|0|casa|1|"+std::to_string(raw.size())+"|"+hex(id)+"|Casa|2" && next()=="=");
  assert(view.tiles[2].camera() && !view.tiles[2].still && !view.tiles[2].control);
  assert(view.tiles[3].camera() && view.tiles[3].still && !view.tiles[3].control);
  Fixture::writeFailure(true);assert(!pinHome(false) && homeSlot(true)==0);
  Fixture::writeFailure(false);assert(pinHome(false) && homeSlot(true)<0);
  close();Fixture::reboot();assert(openHome(0,view) && !view.pinned && view.count==4);
  assert(pinHome(true));close();
  const auto saved=Mica::prefs;
  const auto pinned=layout();
  assert(pinned.rfind("K|4|0||2|-,-,-,-|",0)==0);
  // Longest valid 34-byte payload and K4 reply, all 10 widgets and four extra dials.
  transfer(readApp("pomodoro"));approve();
  transfer(readApp("tasques"));approve();
  for(const char *name:{"marea","meridia","radar","refugi"}){
    transfer(design(string("face-")+name),'F');approve();
  }
  const auto maximum=layoutData(layout(),"7|H7654321098DWALRBVPT");
  assert(maximum.size()==34);
  transfer(maximum,'L');approve();Fixture::reboot();
  const auto every=layout();
  assert(every.rfind("K|4|7|H7654321098DWALRBVPT|2|",0)==0);
  assert(every.find("home.test")==string::npos && every.find("eyJ")==string::npos);
  for(unsigned i=1;i<=2;++i){
    assert(send(drop(i,all().apps[i].crc)));
    approve();
  }
  for(unsigned i=0;i<4;i++){
    assert(send("@-deadbeef"+hex(i+10,1)+hex(all().faces[i].crc)));
    approve();
  }
  Mica::prefs=saved;Fixture::reboot();
  assert(layout()==pinned);
  const auto hide=layoutData(pinned,"1|10W");
  Fixture::writeFailure(true);transfer(hide,'L');approve("!storage");Fixture::writeFailure(false);
  assert(layout()==pinned);
  Mica::refuseHome=true;transfer(hide,'L');approve("!storage");Mica::refuseHome=false;
  Fixture::reboot();assert(layout()==pinned);
  transfer(hide,'L');approve();
  assert(homeSlot(true)==-1 && layout().rfind("K|4|1|10W|1|",0)==0);
  transfer(layoutData(layout(),"0|0WHB"),'L');approve();
  assert(homeSlot(true)==0 && layout().rfind("K|4|0|0WHB|2|",0)==0);
  assert(openHome(0,view) && readHome(credentials) && string(credentials.token)+"\n"==key && credentials.ca==pem);
  close();
  Mica::prefs=saved;
  const auto keep=config+"="+hash+"\n";
  for(const auto &field:std::vector<string>{"home.test","8123",hash}) {
    auto changed=keep;changed[changed.find(field)]=field==hash?(hash[0]=='0'?'1':'0'):field=="8123"?'7':'x';
    transfer(changed,'H');assert(next()=="!origin");
  }
  auto nextRoom=keep;nextRoom.replace(nextRoom.find("Cuina"),5,"Office");
  transfer(nextRoom,'H');approve();
  Fixture::reboot();assert(openHome(0,view) && !strcmp(view.tiles[1].label,"Office"));
  assert(readHome(credentials) && credentials.ca==pem && string(credentials.token)+"\n"==key);close();
  Mica::locked=true;assert(!send("@Ddeadbeef") && !openHome(0,view) && !readHome(credentials));Mica::locked=false;
  auto local=config+key;
  local[7]='0';transfer(local,'H');assert(next()=="!format");
  for(string ip:{"1.2.3.4","192.168.03.1","172.32.0.1","127.0.0.1","169.254.169.254","192.168.1.1:20","10.0.0.256"}) {
    auto s=local;s.replace(s.find("home.test"),9,ip);transfer(s,'H');assert(next()=="!format");
  }
  local.replace(local.find("home.test"),9,"192.168.1.26");
  Mica::homeNetwork={};transfer(local,'H');assert(next()=="!wifi");
  Mica::homeNetwork={"Prova",""};transfer(local,'H');approve();
  assert(openHome(0,view) && !view.tls && readHome(credentials) && credentials.wifi);close();
  Mica::homeNetwork={"Different",""};
  transfer(local.substr(0,local.size()-key.size())+"="+hex(checksum(local.data(),local.size()))+"\n",'H');
  assert(next()=="!origin");
  assert(send(drop(0,id)));approve();
  assert(homeSlot()==-1 && homeSlot(true)==-1 && Fixture::bytes()==initial);
  transfer(app);approve();
  assert(openHome(0,view) && !view.count && !view.pinned && !readHome(credentials));close();
  transfer(raw,'H');approve();
  Fixture::damage(0);Fixture::reboot();
  assert(homeSlot()==-1 && (all().damaged&1) && send(drop(0,0)));approve();
  assert(Fixture::bytes()==initial);
  std::cout<<"Casa origin binding, private IP, credential reuse, widget persistence and atomic uninstall OK\n";
}
static void webTransfer() {
  using Usb::Result;
  linkType=Link::Usb;Usb::Packet packet;
  const auto app=readApp("aigua");
  // With the mobile radio up, USB is only a catalogue transport.
  for(auto frame:{"@Ndeadbeef","@Jdeadbeef","@Qdeadbeef","@+deadbeefW","@+deadbeefB","@+deadbeefH"})
    assert(packet.append(0,true,reinterpret_cast<const uint8_t *>(frame),strlen(frame),true)==Result::Invalid);
  for(auto frame:{"@?deadbeef","@Ddeadbeef","@Kdeadbeef","@+deadbeefA","@+deadbeefP","@+deadbeefF"})
    assert(packet.content(reinterpret_cast<const uint8_t *>(frame),strlen(frame)));
  auto feed=[&](const string &frame) {
    for(unsigned i=0;i<frame.size();i+=36) {
      auto length=std::min<unsigned>(36,frame.size()-i);
      bool last=i+length==frame.size();
      auto r=packet.append(i/36,last,(const uint8_t *)frame.data()+i,length);
      assert(r==(last?Result::Received:Result::More));
    }
    for(auto byte:packet.bytes)assert(!byte);
  };
  auto *data=(const uint8_t *)app.data();
  assert(packet.append(0,false,data,36)==Result::More);
  assert(packet.append(2,true,data,11)==Result::Invalid);
  assert(packet.append(0,false,data,36)==Result::More);hostms+=2501;
  assert(packet.append(1,true,data,11)==Result::Invalid);
  assert(packet.append(0,false,data,36)==Result::More);packet.expire(true);
  assert(!packet.index && !packet.used);
  for(unsigned i=0;i<4;i++)assert(packet.append(i,false,data,36)==Result::More);
  assert(packet.append(4,true,data,29)==Result::Invalid);
  Mica::locked=true;assert(packet.append(0,true,(const uint8_t *)"@?deadbeef",10)==Result::Invalid);
  Mica::locked=false;
  feed(announce(app));assert(!input(Link::Panel,"@:deadbeef0000X",15));
  for(unsigned i=0;i<app.size();i+=chunkSize)feed("@:deadbeef"+hex(i,4)+app.substr(i,chunkSize));
  feed("@=deadbeef");poll();char row[replySize];
  assert(!response(Link::Phone,row));approve();
  feed("@?deadbeef");assert(next().find("H|")==0 && next().find("A|0|aigua|")==0 && next()=="=");
  feed(drop(0,all().apps[0].crc));approve();
  assert(!all().apps[0].bytes);
  linkType=Link::Phone;
  std::cout<<"Mica Web USB blocks, expiry, ownership, approval and inventory OK\n";
}
static void webBluetooth(){
  static int writes=0;
  const string value="profile";
  assert(!send("@Ideadbeef") && !send(announce(value,'B')));
  bindProfile({
    [](char *out,size_t size){return snprintf(out,size,"I|1|test")<int(size);},
    [](const char *bytes,size_t n,Ticket &ticket){
      if(string(bytes,n)!="profile")return false;
      ticket.parts=Network|Assistant;
      return true;
    },
    [](const char *bytes,size_t n){assert(string(bytes,n)=="profile");++writes;return true;}
  });
  for(auto channel:{Link::Demo,Link::Usb,Link::Panel}){
    linkType=channel;
    assert(!send("@Ideadbeef") && !send(announce(value,'B')));
  }
  linkType=Link::Phone;
  assert(send("@Ideadbeef") && next()=="I|1|test" && next()=="=");
  const auto saved=Mica::prefs;
  Mica::prefs={};Mica::prefs.swipes=Mica::AlertsApps;
  assert(!send("@Kdeadbeef1") && !send("@Kdeadbeef22"));
  assert(send("@Kdeadbeef2") && next()=="K|2|0||11||13||0|2" && next()=="=");
  assert(send("@Kdeadbeef") && next()=="K|1|0||11||13||0" && next()=="=");
  assert(send("@Kdeadbeef3") && next()=="K|3|0||11||13||0|2|" && next()=="=");
  strcpy(Mica::prefs.home.pages,"8D0BA9");
  assert(useFace(Mica::prefs,8) && !useFace(Mica::prefs,4));
  assert(nextFace(8,1)==0 && nextFace(0,-1)==8 && nextFace(8,-1)==9);
  assert(send("@Kdeadbeef3") && next()=="K|3|0||11||13||8|2|8D0BA9" && next()=="=");
  assert(!send("@Kdeadbeef5"));
  Mica::prefs=saved;
  assert(!send(announce(string(4097,'x'),'B')));
  Mica::locked=true;assert(!send("@Ideadbeef") && !send(announce(value,'B')));Mica::locked=false;
  transfer(value,'B',true);assert(next()=="!crc");
  transfer("broken",'B');assert(next()=="!format");
  transfer(value,'B');approve("!declined",false);
  transfer(value,'B');auto ticket=request();
  assert(ticket.kind==Kind::Profile && ticket.parts==(Network|Assistant));
  cancel(Link::Phone);assert(!decide(ticket.token,true) && next().empty());
  transfer(value,'B');ticket=request();
  hostms+=45000;assert(!decide(ticket.token,true) && next()=="!timeout");
  transfer(value,'B');ticket=request();
  Mica::locked=true;assert(!decide(ticket.token,true) && next().empty());Mica::locked=false;
  transfer(value,'B');ticket=request();assert(writes==0);
  assert(decide(ticket.token,true) && !decide(ticket.token,true));
  assert(next()=="+" && writes==1);
  bindProfile({});
  std::cout<<"Mica Web Bluetooth profile channel, approval, lock, bad CRC, replay and disconnect OK\n";
}
static string design(const string &name) {
  std::ifstream file("build/designs/"+name+".mic2",std::ios::binary);
  assert(file);
  return string(std::istreambuf_iterator<char>(file),{});
}
static void designs() {
  const auto initial=Fixture::bytes();
  const auto map=design("face-marea"),pot=design("app-pot");
  transfer(map,'A');assert(next()=="!format");
  transfer(pot,'F');assert(next()=="!format");
  transfer(map,'F');approve("!declined",false);
  assert(!all().faces[0].bytes && !Mica::prefs.face);
  for(auto id:{"marea","meridia","radar","refugi"}){
    auto face=design(string("face-")+id);
    transfer(face,'F');approve();
  }
  assert(Mica::prefs.face==7 && all().faces[0].bytes==map.size() && all().faces[1].seconds);
  const auto saved=Mica::prefs;
  const auto full=layout();
  assert(full.find("|"+hex(all().faces[0].crc)+","+hex(all().faces[1].crc))!=string::npos);
  transfer(layoutData(full,"5|0123456789DWALRBV"),'L');approve();
  assert(layout().find("|5|0123456789DWALRBV|0|")!=string::npos);
  Mica::prefs=saved;
  assert(nextFace(7,1)==0 && nextFace(0,-1)==7 && nextFace(4,1)==5);
  auto fifth=map;fifth.replace(fifth.find("marea"),5,"white");
  transfer(fifth,'F');assert(next()=="!faces");
  transfer(map,'F');assert(next()=="!version");
  assert(!send("@Sdeadbeef900000000") && !send("@-deadbeefgffffffff"));
  assert(send("@Sdeadbeefa00000000") && next()=="!stale");
  auto id=all().faces[0].crc;
  assert(send("@Sdeadbeefa"+hex(id)));approve();
  assert(Mica::prefs.face==4);
  auto newer=map;newer[6]=2;
  transfer(newer,'F');Fixture::writeFailure(true);approve("!storage");
  Fixture::writeFailure(false);Fixture::reboot();
  assert(all().faces[0].crc==id && all().faces[0].revision==1);
  transfer(newer,'F');approve();
  assert(send("@-deadbeefa"+hex(id)) && next()=="!stale");
  Mini::Info info;
  uint8_t bytes[Scene::maxBytes];
  assert(faceInfo(4,info) && copyFace(4,info,bytes) && info.revision==2 &&
    !memcmp(bytes,newer.data(),newer.size()));
  transfer(pot);approve();
  transfer(design("app-ritme"));approve();
  assert(all().apps[0].graphic && all().apps[0].bytes==pot.size() && findApp("pot")==0);
  assert(send("@?deadbeef") && next().find("H|")==0);
  assert(next().find("A|0|pot|")==0 && next().find("A|1|ritme|")==0);
  for(unsigned i=0;i<4;i++)assert(next().find("F|"+std::to_string(i+10)+"|")==0);
  assert(next()=="=");
  Scene::Data d;
  Scene::Route route;
  Scene::Session run;
  assert(open(0) && graphic(run) && run.state.reg[0]==36 && run.state.reg[1]==3);
  assert(action(run,d,364,197,route) && run.state.reg[0]==37);
  assert(action(run,d,233,399,route) && run.state.reg[3]==37 && run.state.reg[4]==1 && run.state.page==1);
  assert(send(drop(0,all().apps[0].crc)) && next()=="!active");
  close();poll();Fixture::reboot();
  assert(open(0) && graphic(run) && run.state.reg[3]==37 && run.state.reg[4]==1 && run.state.page==1);
  assert(action(run,d,233,395,route) && route.effect==Scene::Exit);
  close();
  assert(open(1) && graphic(run));
  assert(action(run,d,233,327,route) && run.state.page==1);
  hostms+=19999;
  assert(!action(run,d,-1,-1,route) && run.state.page==1);
  hostms+=1;
  assert(action(run,d,233,306,route) && run.state.page==2 && !run.state.reg[0]);
  assert(action(run,d,233,306,route) && run.state.reg[0]==1 && !run.state.page);
  assert(action(run,d,233,327,route) && run.state.page==1);
  close();poll();Fixture::reboot();
  assert(open(1) && graphic(run) && run.state.reg[0]==1 && run.state.page==0);
  close();
  for(unsigned i=0;i<2;i++){assert(send(drop(i,all().apps[i].crc)));approve();}
  Fixture::damage(11);Fixture::reboot();
  assert(all().damaged==1<<11 && nextFace(4,1)==6);
  for(unsigned i=0;i<4;i++){
    assert(send("@-deadbeef"+hex(i+10,1)+hex(all().faces[i].crc)));
    approve();
  }
  Fixture::reboot();
  assert(!Mica::prefs.face && !all().damaged && Fixture::bytes()==initial && nextFace(3,1)==0);
  std::cout<<"MICA2: four faces, activation, atomic upgrades, app state, timed transitions and removal OK\n";
}
static void networks(){
  namespace Wifi=Mica::Wireless;
  auto &table=Wifi::laboratory;
  assert(table.prefer({"Casa","never share"}));
  assert(send("@Ndeadbeef"));approve("!declined",false);
  assert(send("@Ndeadbeef"));
  auto req=request();
  assert(req.kind==Kind::NetworkNames && req.crc==0xdeadbeef && decide(req.token,true));
  assert(next()=="N|1|00000001|1|0|0|1" && next()=="W|1|43617361" && next()=="=");
  const int order[]={-1,0};
  uint8_t bytes[Wifi::maximum];
  Mica::Wifi cell{"Mòbil","my new pass"};
  auto len=Wifi::encode(bytes,table.view(),order,2,true,&cell);
  const string body((char*)bytes,len);
  transfer(body,'W',true);assert(next()=="!crc");
  transfer(body,'W');
  req=request();assert(req.kind==Kind::NetworkEdit && req.entities==2 && !req.controls && !strcmp(req.host,"Mòbil"));
  assert(decide(req.token,false) && next()=="!declined" && table.count==1);
  linkType=Link::Usb;transfer(body,'W');
  req=request();assert(decide(req.token,true));
  assert(next()=="N|1|00000002|1|0|0|2" && next()=="W|1|4dc3b262696c" && next()=="W|1|43617361" && next()=="=");
  assert(!strcmp(table.rows[1].password,"never share"));
  transfer(body,'W');assert(next()=="!stale");
  assert(send("@Ndeadbeef"));
  req=request();assert(decide(req.token,true));
  Mica::locked=true;assert(next().empty());Mica::locked=false;
  linkType=Link::Panel;
  assert(send("@Ndeadbeef"));
  assert(next()=="N|1|00000002|1|0|0|2" && next()=="W|1|4dc3b262696c" && next()=="W|1|43617361" && next()=="=");
  len=Wifi::encode(bytes,table.view(),order+1,1,false);
  transfer(string((char*)bytes,len),'W');
  assert(next()=="N|1|00000003|0|0|0|1" && next()=="W|1|4dc3b262696c" && next()=="=");
  assert(!table.enabled && table.count==1 && !table.rows[1].password[0]);
  linkType=Link::Phone;
  assert(!send("@Ndeadbeef3") && send("@Ndeadbeef2"));
  req=request();assert(req.kind==Kind::NetworkNames && decide(req.token,true));
  assert(next()=="N|2|00000003|0|0|0|1" && next()=="W|1|4dc3b262696c|0" && next()=="=");
  auto edit=table.view();edit.names[0].trust=Wifi::Home;
  len=Wifi::encode(bytes,edit,order+1,1,true,nullptr,true);
  transfer(string((char*)bytes,len),'W');
  req=request();assert(req.trustedNetworks==1 && decide(req.token,true));
  assert(next()=="N|2|00000004|1|0|0|1" && next()=="W|1|4dc3b262696c|2" && next()=="=");
  assert(table.trust[0]==Wifi::Home && table.enabled);
  puts("Wi-Fi read consent, USB edit, no keys in replies, cancel, stale, lock, AP pause and forget OK");
}
static void productivity(){
  using namespace Productivity;
  const auto prefs=Mica::prefs;
  const auto initial=Fixture::bytes();
  Mica::prefs={};
  auto base=layout();
  assert(send("@Jdeadbeef") && next()=="!stale");
  transfer(readApp("pomodoro"));approve();
  transfer(readApp("tasques"));approve();
  transfer(layoutData(base,"0|0PT1"),'L');approve();
  assert(widgetAvailable('P') && widgetAvailable('T') && strstr(Mica::prefs.home.pages,"PT"));
  Timer timer;
  constexpr time_t utc=1766100000;
  constexpr uint64_t boot=0xffffffffLL-480;
  assert(readTimer(timer,boot,utc) && timer.duration()==1500000);
  assert(timer.toggle(boot) && timer.toggle(boot+5000) && timer.remaining==1495000);
  assert(timer.toggle(boot+7000) && writeTimer(timer,boot+7000,utc));
  Fixture::reboot();
  assert(readTimer(timer,123,utc+100) && timer.left(123)==1395000 && timer.state==Timer::Running);
  assert(!timer.tick(1395122,20261217) && timer.tick(1395123,20261217));
  assert(timer.phase==Timer::Short && timer.count(20261217)==1 && !timer.count(20261218));
  for(int i=1;i<=3;++i){
    assert(timer.state==Timer::Ready && !timer.tick(20000000,20261217));
    timer.advance(false,20261217);
    assert(timer.phase==Timer::Work && timer.toggle(400));
    assert(timer.tick(1500400,20261217) && timer.valid());
  }
  assert(timer.phase==Timer::Long && timer.total==4 && timer.round==4);
  timer.advance(true,20261217);
  assert(timer.round==0 && timer.phase==Timer::Work && timer.total==4);
  assert(timer.toggle(123) && writeTimer(timer,123,utc));
  Fixture::reboot();
  assert(readTimer(timer,0,utc+1800) && timer.tick(0,20261218) && !timer.tick(1,20261218));
  assert(timer.today==1 && timer.total==5);
  assert(timer.toggle(0) && writeTimer(timer,0,0));
  Fixture::reboot();
  assert(readTimer(timer,1,utc) && timer.state==Timer::Paused);
  timer.every=0;assert(!writeTimer(timer,0,utc));
  List list;
  uint32_t version;
  assert(readTasks(list,version) && !version && !list.count);
  assert(send("@Jdeadbeef"));approve("!declined",false);
  assert(send("@Jdeadbeef"));approve("J|00000000|0000000000000000|0");assert(next()=="=");
  for(unsigned i=0;i<limit;++i){
    auto &task=list.rows[list.count++];
    snprintf(task.id,17,"%016u",i+1);
    strcpy(task.title,("Cita "+std::to_string(i)+" · Cafè | Te").c_str());
    task.done=i%2;
  }
  auto &item=list.rows[2];
  item.due=20240229;item.priority=1;
  uint8_t order[limit];
  assert(list.pending()==12 && list.ordered(order,false)==12 && order[0]==2);
  assert(list.ordered(order,true)==12 && order[0]==1);
  uint8_t raw[maxBytes]{};
  const auto n=list.pack(raw);assert(n);
  item.due=20230229;assert(!list.valid());item.due=20240229;
  strcpy(item.base,"1111111111111111");assert(!list.valid());
  strcpy(list.source,"1234567890abcdef");assert(list.valid());
  char id[17];strcpy(id,item.id);strcpy(item.id,list.rows[0].id);
  assert(!list.valid());strcpy(item.id,id);
  assert(!list.parse(raw,n-1));
  assert(list.parse(raw,n) && list.count==limit);
  string body((char *)raw,n);
  transfer(hex(0)+body+"invalid\n",'T');assert(next()=="!format");
  transfer(hex(0)+body,'T',true);assert(next()=="!crc");
  transfer(hex(0)+body,'T');approve("!declined",false);
  linkType=Link::Usb;
  transfer(hex(0)+body,'T');
  assert(request().kind==Kind::TaskEdit && decide(0xdeadbeef,true));
  auto readback=[&]{
    assert(next()=="J|"+hex(checksum(raw,n))+"|0000000000000000|24");
    for(unsigned i=0;i<limit;++i){
      auto line=next();Task check;
      assert(line.find("T|")==0 && check.parse(line.data()+2,line.size()-2));
      assert(!strcmp(check.title,list.rows[i].title));
    }
    assert(next()=="=");
  };
  readback();
  transfer(hex(0)+body,'T');assert(next()=="!stale");
  Fixture::reboot();
  linkType=Link::Panel;
  assert(send("@Jdeadbeef"));readback();
  linkType=Link::Phone;
  assert(readTasks(list,version) && list.count==limit);
  const auto old=version;
  assert(list.remove(0));
  Fixture::writeFailure(true);assert(!writeTasks(list,version));Fixture::writeFailure(false);
  assert(writeTasks(list,version) && !writeTasks(list,old));
  Fixture::reboot();
  assert(readTasks(list,version) && list.count==limit-1 && version!=old);
  assert(send("@?deadbeef") && next()[0]=='H');
  for(int i=0;i<2;++i)assert(next().find("Cita")==string::npos);
  assert(next()=="=");
  for(int i=1;i>=0;--i){
    assert(open(unsigned(i)));
    assert(send(drop(i,all().apps[i].crc)) && next()=="!active");close();
    assert(send(drop(i,all().apps[i].crc)));approve();
  }
  assert(!strcmp(Mica::prefs.home.pages,"01") && !widgetAvailable('P') && !widgetAvailable('T'));
  assert(!readTasks(list,version) && !readTimer(timer,1,utc));
  transfer(readApp("tasques"));approve();
  assert(readTasks(list,version) && !list.count && !version);
  assert(send(drop(0,all().apps[0].crc)));approve();
  Fixture::reboot();assert(Fixture::bytes()==initial);
  Mica::prefs=prefs;
  puts("Pomodoro phases, RTC, tasks x24, stale edits, consent, failures, uninstall and widget cleanup OK");
}
#include "catalogue.h"
int main() {
  assert(begin());poll();
  RepositoryTests::run();
  networks();
  webTransfer();webBluetooth();arrange();
  home();
  designs();
  productivity();
  assert(checksum("123456789",9)==0xcbf43926);
  assert(all().available);
  assert(send("@?deadbeef"));
  assert(next().find("H|0|")==0 && next()=="=" && next().empty());
  auto a=readApp("aigua");
  assert(!send("@?00000000") && !send("@+deadbeefA300100123456") && !send("@?no!bueno"));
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
  string atlas(Pet::pixelBytes,'\0');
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
  // Three independent profile portraits, including a large smooth atlas.
  auto second=atlas;
  second.replace(8,3,"Llu");
  const auto third=smoothAtlas(73,12);
  auto addPortrait=[&](char code,const string &body,unsigned index){
    transfer(body,code);
    auto review=request();
    assert(review.kind==Kind::Adopt && review.slot==petAt(index));
    assert(decide(review.token,true) && next()=="+");
    assert(all().mascot(petAt(index)).crc==checksum(body.data(),body.size()));
  };
  addPortrait('U',second,1);addPortrait('V',third,2);
  assert(!isFace(14) && isPet(15) && !isPet(16) && !isPet(9));
  assert(!send("@Sdeadbeefe00000000") && !send("@-deadbeef900000000"));
  Fixture::reboot();
  assert(!strcmp(Mica::prefs.name,"Gat") && all().pet.crc==petCRC);
  assert(pose(out,Mica::Idle,Mica::Tone::Calm,500,0,false,1));
  assert(pose(out,Mica::Idle,Mica::Tone::Calm,500,0,false,2) && out.detail);
  assert(!pose(out,Mica::Idle,Mica::Tone::Calm,500,0,false,3));
  assert(send("@?deadbeef3"));auto header=next();
  assert(header.substr(header.size()-2)=="|3");
  for(unsigned i=0;i<8;i++)assert(next().find("A|"+std::to_string(i)+"|")==0);
  assert(next().find("|Gat|8")!=string::npos && next().find("|Llu|14")!=string::npos &&
         next().find("|Sol|15")!=string::npos && next()=="=");
  assert(send("@?deadbeef"));next();
  for(unsigned i=0;i<8;i++)next();
  assert(next().find("|Gat")!=string::npos && next()=="=");
  assert(send(drop(14,petCRC)) && next()=="!stale");
  assert(send(drop(14,all().mascot(14).crc)));approve();
  assert(!all().mascot(14).bytes && all().mascot(15).bytes && all().pet.crc==petCRC);
  Fixture::damage(15);Fixture::reboot();
  assert(all().damaged==32768 && !all().mascot(15).bytes && all().pet.crc==petCRC);
  assert(send(drop(15,0)));approve();
  assert(all().damaged==0 && !strcmp(Mica::prefs.name,"Gat"));
  checkSmooth(petCRC);assert(!strcmp(Mica::prefs.name,"Mica") && !all().pet.bytes);
  Fixture::damage(4);Fixture::reboot();
  assert(!open(4) && (all().damaged==16));
  for(unsigned i=0;i<8;i++) {assert(send(drop(i,all().apps[i].crc)));approve();}
  Fixture::reboot();assert(Fixture::bytes()==initial && all().damaged==0 && !all().pet.bytes);
  std::cout<<"Workshop BLE and web, cancellation, timeouts, storage failures, slots, app state, pet, corruption and deletion OK\n";
}
