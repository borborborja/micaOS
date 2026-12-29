// Android's GATT traffic enters the production callback via watch.h. The side
// channel models screen taps and inspects synthetic cards. Never echo user data.
#define MICA_NODE_TEST 1
#include "watch.h"
#ifdef MICA_LAN_TEST
#include "lan_peer.h"
#endif
#include <iostream>
#include <chrono>
#include <cctype>

using Clock=std::chrono::steady_clock;
static auto epoch=Clock::now();
static unsigned notices=0,batches=0,questions=0,finished=0,playerFrames=0,audioPackets=0;
static unsigned beforeRevoke;
static Mica::Card chat,other;
namespace AW=Mica::WristAlerts;
static std::vector<int16_t> microphone;
static Mica::Chrono chronoWatch;
static int reminder=-1;
// Exercise the real BLE write/notification path of the Android paste dialog.
// The full node and its on-screen actions run separately in the Xtensa guest.
static bool offered=false;
static uint32_t nodeEpoch;
namespace Mica::Node {
Status status(){return {};}
bool receive(const void *p,size_t n,uint32_t epoch){
  if(n<3 || static_cast<const uint8_t*>(p)[1]!=128)return false;
  std::string payload(static_cast<const char*>(p)+2,n-2);
  nodeEpoch=epoch;
  if(payload.find("\"op\":\"info\"")!=std::string::npos)return true;
  if(payload.find("\"op\":\"pair\"")==std::string::npos ||
     payload.find("temporary_fixture_123456789")==std::string::npos || offered)return false;
  offered=true;return true;
}
}
static bool nodeReply(const char *text){
  Bytes packet={'#',128};
  packet.insert(packet.end(),text,text+strlen(text));
  return Phone::nodeSend(packet.data(),packet.size(),nodeEpoch);
}
static void alarms(){
  Mica::Wake::shared.tick(chronoWatch,reminder,Mica::settings,Mica::reminders,time(nullptr),hostms,hostms);
}
static int beginTurn(const std::string &name) {
  if(Phone::snapshot().streaming||!Phone::linked())return 40;
  microphone.clear();
  // A quiet but nonzero turn reaches Pocket's permission check. Digital
  // silence stops on the watch with Xvoice before a question is submitted.
  if(name=="blocked")microphone.resize(12000,1);
  else if(name=="nosignal")microphone.resize(12000);
  else if(name=="silent"||name=="original"){
    Mica::settings.speech=name=="silent"?1:0;
    microphone.resize(12000,289);
    playerFrames=audioPackets=0;
  }
  else{
    const char *root=getenv("MICA_TEST_POCKET");
    if(!root || (name!="battery"&&name!="sum"))return 41;
    std::ifstream pcm(std::string(root)+"/"+name+".pcm",std::ios::binary);
    Bytes samples((std::istreambuf_iterator<char>(pcm)),std::istreambuf_iterator<char>());
    assert(samples.size()>=24000&&samples.size()<15*48000&&samples.size()%2==0);
    for(size_t i=0;i<samples.size();i+=2)
      microphone.push_back(int16_t(samples[i]|(samples[i+1]<<8)));
    microphone.resize((microphone.size()+479)/480*480);
  }
  Phone::talk(true);
  return 0;
}
static bool same(const char *a,const char *b){return !strcmp(a,b);}

static bool four(const std::string &answer){
  std::string word;
  auto correct=[&](){return word=="4"||word=="quatre";};
  for(unsigned char c:answer){
    if(std::isalnum(c))word+=char(std::tolower(c));
    else if(correct())return true;
    else word.clear();
  }
  return correct();
}
static int commandLine(const std::string &message){
  if(message=="connect")event(BLE_GAP_EVENT_CONNECT);
  else if(message=="disconnect")event(BLE_GAP_EVENT_DISCONNECT);
  else if(message=="secure")event(BLE_GAP_EVENT_ENC_CHANGE);
  else if(message=="notify"||message=="unsubscribe"){
    ble_gap_event ev{};
    ev.type=BLE_GAP_EVENT_SUBSCRIBE;
    ev.subscribe.cur_notify=message=="notify";
    Phone::event(&ev,nullptr);
  } else if(message.rfind("mtu ",0)==0)negotiated=std::stoi(message.substr(4));
  else if(message.rfind("data ",0)==0){
    assert(message.size()%2==1 && message.size()>=7 && message.size()<=349);
    Bytes bytes;
    for(unsigned b=5;b+1<message.size();b+=2)bytes.push_back(std::stoi(message.substr(b,2),nullptr,16));
    int status=push(bytes);
    if(!status && bytes.size()>2 && (bytes[0]=='N' || (bytes[0]==':' && bytes[1]=='N')))++notices;
    if(bytes[0]=='K' && !status)++questions;
    if(bytes[0]=='D' && !status)++finished;
    if(bytes[0]=='P' && !status)++audioPackets;
    if(bytes[0]=='C' && bytes.size()>1 && bytes[1]=='=' && !status)++batches;
    if(bytes[0]=='E'){
      const auto &s=value(bytes);
      assert(s.find("NO_")==std::string::npos); // private, too late or description
    }
    return status;
  }else if(message=="poll"){}
#ifdef MICA_LAN_TEST
  else if(message=="plug"){
    auto &list=Mica::Wireless::laboratory;
    assert(list.prefer({"Prova","test-only-secret"}));
    auto &station=Mica::Wireless::fixtureStatus;
    station=list.view();station.last=1;station.state=Mica::Wireless::Link::Connected;
    Mica::Connections::associated=true;
    Mica::Connections::order=Mica::Connections::Order::Wifi;
    issueOnly=false;
    Mica::Connections::dock.sample(true,true,true,50);
  }
  else if(message=="home")Mica::Wireless::laboratory.trust[0]=Mica::Wireless::Home;
  else if(message=="untrust")Mica::Wireless::laboratory.trust[0]=Mica::Wireless::Internet;
  else if(message=="full"){powerSample.percent=100;Mica::Connections::dock.sample(true,true,true,100);}
  else if(message=="unplug"){powerSample.usb=false;Mica::Connections::dock.sample(true,false,true,100);}
  else if(message=="ble-first")Mica::Connections::order=Mica::Connections::Order::Bluetooth;
  else if(message=="wifi-first")Mica::Connections::order=Mica::Connections::Order::Wifi;
  else if(message=="check-local")return !Phone::snapshot().local;
  else if(message=="check-ble")return Phone::snapshot().local || Phone::snapshot().mode!=Phone::Connected;
  else if(message=="check-grant")return !Mica::Connections::dock.authorized;
  else if(message=="check-private")return Mica::Connections::dock.ready || Phone::Lan::runtime.load()->ch.run;
#endif
  else if(message=="check-offer")return !offered;
  else if(message=="node-show")return !offered||!nodeReply(R"({"op":"state","phase":"review","setup":true,"url":"wss://server.example.test/"})");
  else if(message=="node-decline"){
    if(!offered)return 1;
    offered=false;
    return !nodeReply(R"({"op":"cancelled"})")||!nodeReply(R"({"op":"state","phase":"empty"})");
  }
  else if(message=="lock")Mica::locked=true;
  else if(message=="unlock")Mica::locked=false;
  else if(message=="diagnostics"){
    MDiag::log.set(true);
    uint8_t s[MDiag::snapshotBytes]={7,2,4,0,0,0,1,3};
    s[17]=71;s[10]=55;s[13]=1;
    MDiag::log.update(s);
    MDiag::record(MDiag::Mark);
  }
  else if(message=="diag-marker")MDiag::record(MDiag::Mark);
  else if(message=="diag-off")MDiag::log.set(false);
  else if(message=="always-on"){Mica::Screen::sensorReady=true;Phone::permanent(true,Phone::snapshot().session);}
  else if(message=="check-pocket")return !Mica::locked || !Phone::pocket() ||
    Mica::options().aod || Mica::options().idle!=2 || Mica::options().volume!=31 || Mica::Screen::raiseToWake;
  else if(message=="permit-notes")Phone::allowNotes(true);
#ifdef MICA_BACKUP_TEST
  else if(message=="handover")return !Mica::locked || !VoiceBackup::background() ||
    !Phone::backupSend("^W",2,Phone::backupEpoch());
  else if(message=="check-copies"){
    const auto state=VoiceBackup::view();
    return state.targets!=1||state.active||state.pending[0]||!fixturePresent||Phone::snapshot().access;
  }
#endif
  else if(message=="check-nextclock")return Mica::Wake::shared.mobile().state!=Mica::Wake::Handset::Scheduled;
  else if(message=="check-clockringing")return chronoWatch.bell!=Mica::Chrono::Handset ||
         Mica::Wake::shared.mobile().state!=Mica::Wake::Handset::Action;
  else if(message=="clock-stop")return chronoWatch.bell!=Mica::Chrono::Handset ||
         Mica::Wake::shared.stopMobile(hostms);
  else if(message=="check-clockstopped")return chronoWatch.bell==Mica::Chrono::Handset ||
         Mica::Wake::shared.mobile().when!=0;
  else if(message=="check-consent")return !Mica::Wake::shared.pending();
  else if(message=="wake-permit")return !Mica::Wake::shared.decide(Mica::Wake::shared.pending(),true,hostms);
  else if(message=="wake-add") {
    const auto now=time(nullptr);
    return !Mica::reminders.at(now,now+5,"Alarm",true);
  }
  else if(message=="wake-stop")return !Mica::Wake::shared.dismiss(chronoWatch,reminder,Mica::reminders,false,time(nullptr),hostms);
  else if(message=="wake-hold")return !Mica::Wake::shared.dismiss(chronoWatch,reminder,Mica::reminders,true,time(nullptr),hostms);
  else if(message=="check-snooze")return Mica::Wake::shared.firing()||Mica::reminders.read(0).utc<time(nullptr)+276;
  else if(message=="check-firing")return !Mica::Wake::shared.firing();
  else if(message=="check-cleared")return Mica::Wake::shared.firing()||Mica::reminders.count();
  else if(message=="check-unlink")return Mica::Wake::shared.shared();
  else if(message=="check-wake")return !Mica::Wake::shared.shared()||!Mica::settings.daily||
         Mica::Wake::shared.sound()!=2||Mica::settings.alarm>=1440;
  else if(message.rfind("speak-",0)==0)return beginTurn(message.substr(6));
  else if(message=="check-nosignal"){
    const auto s=Phone::snapshot();
    return s.streaming||finished!=1||questions||audioPackets||playerFrames||
           !strstr(s.status,"sense senyal");
  }
  else if(message=="check-blocked"){
    const auto s=Phone::snapshot();
    Mica::Answer::Text full;
    return s.streaming||finished!=1||questions!=0||audioPackets||playerFrames||
           !same(s.status,"Falta permís de veu")||!Mica::answer.copy(full)||
           !strstr(full.value,"Assistent i veu")||!strstr(full.value,"Activa la veu en aquesta Mica");
  }
  else if(message=="check-web-blocked"){
    const auto s=Phone::snapshot();
    return s.streaming||finished!=1||questions!=0||!same(s.status,"Activa la veu a Mica Web");
  }
  else if(message=="check-silent"||message=="check-original"){
    Mica::Answer::Text full;
    if(Phone::snapshot().streaming||questions||!Mica::answer.copy(full)||!same(full.value,"Hola, Mica!"))return 1;
    return message=="check-silent" ? finished!=2 || audioPackets || playerFrames :
                                    finished!=3 || audioPackets!=4 || playerFrames!=1920;
  }
  else if(message=="check-battery"||message=="check-sum"){
    Mica::Answer::Text full;
    if(Phone::snapshot().streaming || questions!=1 || !Mica::answer.copy(full))return 1;
    if(message=="check-battery")return finished!=2||!same(full.value,"Bateria al 71 per cent.");
    return finished!=3||!four(full.value);
  }
  else if(message=="yes"||message=="no"){
    Studio::Ticket offer;
    if(!Studio::pending(offer)||!Studio::decide(offer.token,message=="yes"))return 50;
  }else if(message=="check-casa" || message=="check-edited") {
    const bool fresh=message=="check-casa";
    Casa::View view;Casa::Profile p;
    assert(Studio::homeSlot()==0 && Studio::homeSlot(true)==(fresh?0:-1) && Studio::openHome(0,view));
    assert(view.count==3 && !strcmp(view.host,"ha.example.test") && view.tls && view.port==8123);
    assert(view.tiles[0].control && !view.tiles[1].control && !strcmp(view.tiles[1].label,"Cuina"));
    assert(view.tiles[2].camera() && view.tiles[2].still==fresh && !view.tiles[2].control);
    assert(!strcmp(view.tiles[2].entity,"camera.entrada") && !strcmp(view.tiles[2].label,fresh?"Entrada":"Estudi"));
    assert(Studio::readHome(p) && !strcmp(p.token,"eyJhbGciOi.IsolatedTestOnly.abcdefgh1234567890"));
    Studio::close();
  }else if(message=="check-removed")return Studio::homeSlot()!=-1;
  else if(message=="check-wifi"){
    const auto &list=Mica::Wireless::laboratory;
    return list.count!=1 || !list.enabled || strcmp(list.rows[0].ssid,"Mobile") ||
      strcmp(list.rows[0].password,"fixture!") || list.revision!=2;
  }
  else if(message=="check-layout")return Mica::settings.face!=8 || strcmp(Mica::settings.home.pages,"80123D");
  else if(message=="glass") {
    assert(Studio::open(0));
    Studio::Screen panel;
    assert(Studio::show(panel) && same(panel.title,"Gots d’aigua"));
    assert(Studio::show(panel,0) && same(panel.value,"1 / 8"));
    Studio::close();
    assert(Studio::flush());
  }else if(message=="check-time")return !(Mica::clockSet && Phone::linked() && negotiated>=177);
  else if(message=="check-drop")return Phone::linked()||Mica::size||Mica::calendarStore.info(0).count||Mica::last.utc||Phone::snapshot().access;
  else if(message=="check-clean")return Mica::size||Mica::last.utc;
  else if(message=="check-quiet")return notices!=0;
  else if(message=="check-redacted")return !(notices==1 && Mica::last.android==AW::mirrored &&
    same(Mica::last.title,Mica::last.action) && !same(Mica::last.title,"MicaTest") && same(Mica::last.body,"Notificació nova"));
  else if(message=="check-alert")return !(notices==2 && same(Mica::last.title,"MicaTest") && same(Mica::last.body,"Poma"));
  else if(message=="check-rich")return !(Mica::last.android==(AW::mirrored|AW::dismiss|AW::reply|AW::image) &&
    same(Mica::last.title,"Laia") && same(Mica::last.body,"Missatge sintètic") && Mica::last.uid!=chat.uid);
  else if(message=="rememberchat")chat=Mica::last;
  else if(message=="check-restoredchat")return !(Mica::last.android==(AW::mirrored|AW::dismiss|AW::reply|AW::image|Mica::Card::recovered) &&
    same(Mica::last.title,"Laia") && Mica::last.uid!=chat.uid);
  else if(message=="check-other")return !(Mica::last.android==(AW::mirrored|AW::dismiss) && same(Mica::last.title,"Pau"));
  else if(message=="rememberother")other=Mica::last;
  else if(message=="check-fixed")return !(Mica::last.android==AW::mirrored && same(Mica::last.title,"Despertador"));
  else if(message=="check-passive")return !(Mica::last.android==AW::mirrored && !Mica::last.call && same(Mica::last.title,"Trucada"));
  else if(message=="check-unposted")return Mica::last.utc!=0;
  else if(message=="picture")return !AW::channel.view(chat);
  else if(message=="check-photo"){
    unsigned progress;
    AW::Picture photo{};
    if(AW::channel.read(progress,&photo)!=AW::Ready || progress!=100 || photo.w!=128 || photo.h!=64)return 1;
    for(unsigned i=0;i<photo.w*photo.h;i++)if(photo.data[i]!=0x00f8)return 1;
  }else if(message=="answer")return !AW::channel.answer(chat,"Gràcies!");
  else if(message=="dismissold")return !AW::channel.clear(&chat.uid,1);
  else if(message=="dismissboth"){
    const uint32_t ids[]={chat.uid,other.uid};
    return !AW::channel.clear(ids,2);
  }else if(message=="check-ack" || message=="check-gone"){
    unsigned progress;
    return AW::channel.read(progress)!=(message=="check-ack"?AW::Ok:AW::Gone);
  }else if(message=="snapshotcount")beforeRevoke=notices;
  else if(message=="check-revoked")return notices!=beforeRevoke||Mica::last.utc||Mica::size||Mica::calendarStore.info(0).count;
  else if(message=="check-calendar"){
    auto *diary=Mica::calendarStore.book;
    return !(diary && diary->span.count==2 && !diary->span.partial && same(diary->events[1].title,"Cap de setmana") &&
      !diary->events[1].place[0] && Mica::size==1 && same(Mica::agenda.title,"Reunió de prova") && !Mica::agenda.body[0]);
  }else if(message=="check-extended"){
    auto *diary=Mica::calendarStore.book;
    return !(diary && diary->span.count==96 && diary->span.partial && same(diary->events[95].title,"Activitat 93") &&
      same(diary->events[95].place,"Parc") && Mica::size==1);
  }
  else if(message=="check-update")return !(Mica::size==1 && same(Mica::agenda.title,"Reunió moguda") && !Mica::agenda.body[0]);
  else if(message=="check-place")return !(Mica::size==1 && same(Mica::agenda.body,"Parc") && Mica::agenda.lead==15);
  else if(message=="check-empty")return !(batches>=4 && !Mica::size && Mica::calendarStore.info(0).count==1);
  else if(message=="check-reconnect")return !(batches>=6 && Mica::size==1 && same(Mica::agenda.title,"Segona cita") && !Mica::last.utc);
  else return 51;
  return 0;
}
static std::string ashex(const Bytes &packet){
  static const char digits[]="0123456789abcdef";
  std::string out;
  for(uint8_t n:packet){out+=digits[n>>4];out+=digits[n&15];}
  return out;
}
static void respond(int status){
  std::cout<<status;
  for(auto &x:writes)std::cout<<" n"<<ashex(x);
  writes.clear();
  Studio::Ticket offer;
  if(Studio::pending(offer))std::cout<<" t"<<offer.token<<"="<<unsigned(offer.kind)<<"="<<offer.crc<<"="<<offer.bytes;
  if(Phone::snapshot().streaming)std::cout<<" v";
  std::cout<<std::endl;
}
static void tickClock(){
  hostms=200+std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-epoch).count();
}
// Yield at frame boundaries so GATT replies can reach the real blocking
// capture worker. There is only one thread touching the host FreeRTOS stubs.
static void radioFrame(){
  respond(0);
  std::string request;
  while(std::getline(std::cin,request)){
    tickClock();
    if(request=="poll")return;
    if(request.rfind("speak-",0)==0){respond(40);continue;}
    respond(commandLine(request));
  }
  std::exit(0);
}
static int sample(int16_t *stereo,size_t frames){
  assert(frames==480 && micFrames+frames<=microphone.size());
  radioFrame();
  for(size_t i=0;i<frames;i++)stereo[2*i]=stereo[2*i+1]=microphone[micFrames+i];
  micFrames+=frames;
  if(micFrames>=microphone.size())Phone::talk(false);
  return int(frames);
}
int main(){
#ifdef MICA_LAN_TEST
  signal(SIGPIPE,SIG_IGN);
  Phone::Lan::Socket socket;
  assert(socket.open(0x7f000001,SOCK_STREAM,Phone::Lan::port));
  LocalFixture::PeerServer server;
#endif
  assert(four("Són quatre.")&&four("4")&&!four("14")&&!four("quadre"));
  setenv("TZ","UTC0",1);tzset();Mica::settings.zone=1;
  inputFixture=sample;
  watch_set_language(WatchLanguage::Catalan);
  onTick=[](int n){
    if(n==20 && Phone::snapshot().answering){
      radioFrame();
      if(fill && Phone::snapshot().speaking){
        int16_t block[480];int count=fill(block,480);
        assert(count>=0&&count<=480);
        playerFrames+=count;
      }
    }
  };
  std::ifstream ogg("build/test.ogg",std::ios::binary);
  recordingData.assign(std::istreambuf_iterator<char>(ogg),std::istreambuf_iterator<char>());
  assert(!recordingData.empty());
  if(const char *hash=getenv("MICA_LAB_IMAGE")){
    assert(strlen(hash)==64 && strspn(hash,"0123456789abcdef")==64);
    // Only the standalone browser voice fixture uses a native BLE host.
    // The full profile path and image digest are tested on Xtensa in QEMU.
    Studio::bindProfile({[](char *line,size_t n){
      return snprintf(line,n,"I|1|%s|1|0|1|71|%s",Mica::version,getenv("MICA_LAB_IMAGE"))<int(n);
    },nullptr,nullptr});
  }else{
    // Disposable pairing tests. Only one literal settings change is valid,
    // with an independent CRC checked by the Android instrumentation.
    static const std::string choice=R"({"shortcut":16,"doubleApp":"llanterna","triple":11,"tripleApp":"","hold":13,"holdApp":"","swipes":1})";
    Studio::bindProfile({
      [](char *line,size_t n){
        return snprintf(line,n,"I|1|%s|0|0|1|75|%s",Mica::version,std::string(64,'a').c_str())<int(n);
      },
      [](const char *bytes,size_t n,Studio::Ticket &ticket){
        ticket.parts=Studio::Preferences;return std::string(bytes,n)==choice;
      },
      [](const char *bytes,size_t n){
        if(std::string(bytes,n)!=choice)return false;
        auto o=Mica::options();o.shortcut=Mica::Buttons::App;o.swipes=Mica::QuickAlerts;
        strcpy(o.targets[0],"llanterna");assert(o.valid());Mica::change(o);
        return true;
      }
    });
  }
#ifdef MICA_BACKUP_TEST
  VoiceBackup::mount();
#endif
  Phone::enable(true);Phone::poll();
  assert(Phone::snapshot().mode==Phone::Advertising);
  assert(Studio::begin());Studio::poll();
  std::string message;
  while(std::getline(std::cin,message)){
    tickClock();
    int status=commandLine(message);
    alarms();Studio::poll();Phone::poll();VoiceBackup::poll();
#ifdef MICA_LAN_TEST
    if(auto *r=Phone::Lan::runtime.load()){
      if(!r->ch.run)server.stop();
      else if(!server.worker.joinable() && r->job==Phone::Lan::Serving)server.start(socket,true);
    }
#endif
    if(scheduled)runJob();
    respond(status);
  }
  return 0;
}
