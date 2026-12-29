// Real phone dispatcher, mbedTLS handshake, local session state and framing.
// The only synthetic interfaces are NimBLE, clock/PMU, radio and NVS.
#define MICA_LAN_TEST
#include "ble/watch.h"
#include "ble/lan_peer.h"
#include <unistd.h>
#include <fcntl.h>

using namespace Phone::Lan;
using namespace Mica::Connections;
using Clock=LocalFixture::Timer;

void pair(){
  Phone::enable(true);Phone::poll();
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);
  assert(command("&?")!=0);
  event(BLE_GAP_EVENT_ENC_CHANGE);Phone::poll();
  auto s=Phone::snapshot();
  assert(s.mode==Phone::Connected && !s.local && !s.permanent);
  Phone::permanent(true,s.session);Phone::poll();
  assert(Phone::alwaysOn());
  assert(command("&?")==0);
  Phone::poll();
  assert(writes.back().size()==10 && writes.back()[1]=='S' && writes.back()[2]==50);
  assert(!dock.enabled() && !dock.authorized && !dock.ready);
}
void provision(const uint8_t *der,unsigned n){
  assert(n && n<=512);
  for(unsigned at=0;at<n;at+=165){
    Bytes piece={'&','+',50,uint8_t(n),uint8_t(n>>8),uint8_t(at),uint8_t(at>>8)};
    piece.insert(piece.end(),der+at,der+std::min(n,at+165));
    Mica::locked=true;assert(push(piece)!=0);Mica::locked=false;
    assert(push(piece)==0);Phone::poll();
  }
  Phone::poll();
}
Channel &start(const uint8_t *der,unsigned n){
  pair();
  provision(der,n);
  assert(dock.enabled() && dock.authorized && !dock.failed && !dock.ready);
  auto &r=*runtime.load();
  assert(r.saved.id.valid());
  assert(Preferences::stored==r.saved.bytes());
  uint8_t pins[64];
  assert(r.saved.id.pins(pins));
  bool received=false;
  for(const auto &b:writes)if(b.size()==98 && b[0]=='&' && b[1]=='K'){
    received=true;assert(!memcmp(b.data()+2,pins,64));
  }
  assert(received);
  // Restore after a restart. Another bonded handset cannot inherit the grant.
  Phone::Peer other=Phone::allowedPeer;
  other.address[0]^=1;
  dock.authorized=false;
  restore(other);assert(!dock.authorized);
  restore(Phone::allowedPeer);assert(dock.authorized && r.saved.id.valid());
  issueOnly=false;
  associated=true;order=Order::Wifi;
  auto &table=Mica::Wireless::laboratory;
  auto &station=Mica::Wireless::fixtureStatus;
  assert(table.prefer({"Prova","test-only-secret"}));
  station=table.view();station.last=1;station.state=Mica::Wireless::Link::Connected;
  assert(!dock.sample(true,true,true,49));Phone::poll();assert(!r.ch.run);
  assert(dock.sample(true,true,true,50));Phone::poll();assert(!r.ch.run && !dock.ready);
  table.trust[0]=Mica::Wireless::Home;
  Phone::poll();assert(r.ch.run);
  r.ch.listening=true;
  Phone::poll();assert(dock.ready && r.ch.state==Channel::Idle);
  return r.ch;
}
void wire(){
  Enrollment f;
  const uint8_t first[]={'&','+',99,3,0,0,0,1,2};
  const uint8_t final[]={'&','+',99,3,0,2,0,3};
  assert(!f.append(first,sizeof(first),0));
  assert(f.append(first,sizeof(first),1));
  assert(!f.append(final,sizeof(final),2));
  assert(f.append(final,sizeof(final),1) && f.pending);
  assert(!f.append(first,sizeof(first),1));
  uint8_t bad[]={'&','+',101,1,0,0,0,1};
  f.pending=false;
  assert(!f.append(bad,sizeof(bad),2));
  bad[2]=50;bad[4]=3;
  assert(!f.append(bad,sizeof(bad),2));
  uint8_t firstPacket[49],second[49],key[32]={};
  assert(beacon(firstPacket,key,0xc0000201,entropy) && beacon(second,key,0xc0000201,entropy));
  assert(!memcmp(firstPacket,"Mica!",5) && memcmp(firstPacket+17,second+17,32));
  assert(nearby(0xc0000201,0xffffff00,0xc00002fe));
  for(unsigned ip:{0xc0000201u,0xc00002ffu,0xc0000200u,0xc0000301u,0xe0000001u})
    assert(!nearby(0xc0000201,0xffffff00,ip));
  Frame d;d.kind='W';d.size=248;assert(!d.valid());
  d.size=247;assert(d.valid());d.kind='G';assert(!d.valid());
  Channel c;
  c.run=true;c.state=Channel::Active;c.epoch=42;
  assert(!c.post("a",1,41,false));
  assert(c.post("a",1,42,false) && c.post("b",1,42,true));
  assert(c.pop(d,true) && d.data[0]=='b' && !c.pop(d,false));
  for(unsigned i=1;i<c.slots;i++)assert(c.post("k",1,42,false));
  assert(!c.post("k",1,42,false));
  assert(c.reset() && !c.pop(d,false));
}
void exercise(){
  wire();
  Identity client{};
  assert(issue(client,entropy,nullptr));
  auto &ch=start(client.cert,client.certSize);
  assert(push({'&','=',255})!=0);
  assert(!push({'&','=',uint8_t(128+75)}));
  Phone::poll();assert(dock.threshold()==75);
  Preferences::failDock=true;
  assert(!push({'&','=',uint8_t(128+33)}));Phone::poll();
  assert(dock.threshold()==75 && dock.failed);
  Preferences::failDock=false;
  assert(!push({'&','=',uint8_t(128+50)}));Phone::poll();
  assert(!dock.failed && dock.threshold()==50);
  ch.state=Channel::Offered;
  Phone::poll();
  assert(!Phone::snapshot().local && ch.state==Channel::Offered);
  event(BLE_GAP_EVENT_DISCONNECT);Phone::poll();
  const auto epoch=Phone::snapshot().session;
  assert(Phone::snapshot().local && ch.active() && epoch==ch.epoch && !preferWifi());
  assert(command("T1780000000")!=0);
  auto send=[&](std::string value){
    assert(value.size()<=247);
    ch.request.kind='W';ch.request.size=value.size();
    memcpy(ch.request.data,value.c_str(),value.size()+1);
    ch.pending=true;Phone::poll();
    assert(!ch.pending);
    return ch.result;
  };
  assert(send("T1780000000")==0 && Mica::clockSet==1780000000);
  assert(send("H1432:L·luna")==0 && send("H?")==0);
  assert(send("&+00")!=0 && send("Y0")!=0);
  assert(send("v1")==0 && Phone::snapshot().voiceGate==Phone::VoiceGate::Ready);
  uint8_t bond[7];assert(Phone::nodePeer(bond)==epoch);
  Mica::locked=true;
  assert(send("^P")==0 && send("S?")==0 && send("H?")==0);
  assert(send("T1780001000")!=0 && send("G1")!=0 && send("&-")!=0);
  assert(send("~x")!=0 && send("#x")!=0 && send("@x")!=0 && send("v2")!=0);
  assert(Phone::snapshot().local && Mica::clockSet==1780000000);
  // 100% still attached, then unplug under lock with an old write queued.
  assert(dock.sample(true,true,true,100));Phone::poll();assert(ch.active());
  const auto old=ch.epoch.load();
  ch.pending=true;
  assert(!dock.sample(true,false,true,100));Phone::poll();
  assert(!Phone::snapshot().local && !ch.active() && preferWifi() && !ch.post("X",1,old,true));
  runtime.load()->job=Exited;
  Phone::poll();
  assert(!ch.pending && Phone::snapshot().session!=epoch);
  Mica::locked=false;
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);event(BLE_GAP_EVENT_ENC_CHANGE);Phone::poll();
  assert(!Phone::snapshot().local && !command("T1780002000"));
  assert(!command("&-"));Phone::poll();
  assert(!dock.authorized && !dock.enabled() && !Preferences::stored && Phone::alwaysOn());
  issueOnly=true;
  provision(client.cert,client.certSize);assert(dock.authorized);
  Phone::eraseBonds();Phone::poll();
  assert(!dock.authorized && !Preferences::stored && !ch.run);
  puts("LAN · BLE enrollment, peer scope, threshold, lock, single channel, full charge, unplug, revoke and forget OK");
}

// For integration only. stdin emulates physical provisioning and the PMU.
// The test peer only accepts loopback sockets and has no access to hardware.
void fixture(int number){
  uint8_t bytes[maxCertificate],header[2];
  assert(fread(header,1,2,stdin)==2);
  const unsigned n=unsigned(header[0])*256+header[1];
  assert(n && n<=sizeof(bytes) && fread(bytes,1,n,stdin)==n);
  auto &ch=start(bytes,n);
  event(BLE_GAP_EVENT_DISCONNECT);Phone::poll();
  auto &r=*runtime.load();
  Socket socket;
  assert(socket.open(0x7f000001,SOCK_STREAM,number));
  sockaddr_in local{};socklen_t size=sizeof(local);
  assert(getsockname(socket.fd,reinterpret_cast<sockaddr *>(&local),&size)==0);
  assert(fwrite(&local.sin_port,1,2,stdout)==2);
  const uint16_t length=htons(r.saved.id.certSize);
  assert(fwrite(&length,1,2,stdout)==2);
  assert(fwrite(r.saved.id.cert,1,r.saved.id.certSize,stdout)==r.saved.id.certSize);
  fflush(stdout);
  LocalFixture::PeerServer server;
  server.start(socket);
  assert(fcntl(STDIN_FILENO,F_SETFL,O_NONBLOCK)==0);
  const auto since=Clock::now();
  while(ch.run && Clock::now()-since<180000){
    uint8_t key;
    ssize_t got=read(STDIN_FILENO,&key,1);
    if(!got)break;
    if(got==1){
      if(key=='x')break;
      if(key=='l')Mica::locked=true;
      if(key=='u')Mica::locked=false;
      if(key=='f')powerSample.percent=100;
      if(key=='b')order=Order::Bluetooth;
      if(key=='r')Mica::Wireless::laboratory.trust[0]=Mica::Wireless::Internet;
      if(key=='-')powerSample.usb=false;
      dock.sample(true,powerSample.usb,true,powerSample.percent);
    }
    hostms=200+Clock::now()-since;
    Phone::poll();
    Clock::wait(2);
  }
  server.stop();
}

int main(int argc,char **argv){
  signal(SIGPIPE,SIG_IGN);
  if(argc==3 && !strcmp(argv[1],"--fixture")){fixture(atoi(argv[2]));return 0;}
  assert(argc==1);
  exercise();
}
