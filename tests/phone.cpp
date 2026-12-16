// Real peripheral callbacks, code paths and tasks, with deterministic radio,
// time and I2S. The separate ANCS test exercises the GATT client.
#include "../HaloWatch/src/phone.cpp"
#include <fstream>
#include <iterator>
using Bytes=std::vector<uint8_t>;
std::vector<uint8_t> recordingData;
HaloAudioFill fill=nullptr;
uint32_t micFrames=0;
bool micOn=false;
extern "C" void ble_store_config_init(void) {}
namespace Ancs {
void begin(Notify){}
void end(){}
void disconnect(){}
bool command(uint16_t,const char*){return true;}
void receive(uint16_t,uint16_t,const os_mbuf*){}
void poll(uint32_t){}
}
namespace Mica {
Options settings;
Card agenda,last;
Card synced[cardCapacity];
unsigned size=0;
bool replaceAgenda(const Card *list,unsigned count) {
  assert(count<=cardCapacity);
  if(locked)return false;
  std::copy(list,list+count,synced);
  size=count;
  agenda=count?list[0]:Card{};
  return true;
}
std::atomic<Radio> radio;
std::atomic<Sync> sync;
std::atomic<bool> locked,closing,otaPending;
Forecast recent;
time_t clockSet;
uint32_t withdrawn=0;
Options options(){return settings;}
int batteryPercent(){return 71;}
Forecast weather(){return recent;}
void change(const Options &o){settings=o;}
void clearCards(bool calendar){(calendar?agenda:last)={};}
void pushCard(const Card &card,bool calendar){(calendar?agenda:last)=card;}
void withdrawCall(uint32_t id){withdrawn=id;if(last.call==id)last={};}
bool setClock(time_t when){if(!validTime(when))return false;clockSet=when;return true;}
void publishWeather(const Forecast &value){recent=value;}
bool acquire(Radio r){if(radio!=Radio::Off)return false;radio=r;return true;}
void release(){radio=Radio::Off;}
}
RecordingState recordings_state(){return RecordingState::Idle;}
unsigned recordings_count(){return 1;}
VoiceClip recordings_clip(unsigned index){return index==0?VoiceClip{42,72000,1780000000,2}:VoiceClip{};}
VoiceClip recordings_find(uint32_t id){return recordings_clip(id!=42);}
bool recordings_export(uint32_t id,ClipFormat format,ClipWriter fn,void *arg){
  assert(id==42);
  if(format==ClipFormat::Marks)return fn(arg,reinterpret_cast<const uint8_t*>("250\n"),4);
  assert(format==ClipFormat::Ogg);
  for(unsigned i=0;i<recordingData.size();i+=457)
    if(!fn(arg,recordingData.data()+i,min<size_t>(457,recordingData.size()-i)))return false;
  return true;
}
bool watch_audio_claim(HaloAudioFill f){assert(!fill);fill=f;return true;}
void watch_audio_release(HaloAudioFill f){assert(fill==f);fill=nullptr;}
bool watch_mic_start(){micOn=true;micFrames=0;return true;}
void watch_mic_stop(){micOn=false;}
int command(std::string text,uint16_t handle=22);
int watch_mic_read(int16_t *out,size_t frames,uint32_t) {
  assert(micOn && fill && frames>0);
  uint32_t n=min<size_t>(frames,187);
  for(unsigned i=0;i<n;i++)out[2*i]=out[2*i+1]=int16_t((micFrames+i)*691);
  micFrames+=n;hostms+=n/24;
  if(micFrames==480*7) {
    assert(!command("QQuin temps") && !strcmp(Phone::snapshot().status,"Quin temps"));
    assert(!command("Q"+std::string(150,'x')+"à") && strlen(Phone::snapshot().status)==150);
  }
  if(micFrames>=480*25)Phone::talk(false);
  return n;
}
int push(const Bytes &packet,uint16_t handle=22){
  os_mbuf bytes{packet};
  ble_gatt_access_ctxt ctx{BLE_GATT_ACCESS_OP_WRITE_CHR,&bytes};
  return Phone::writeCommand(handle,1,&ctx,nullptr);
}
int command(std::string text,uint16_t handle){return push(Bytes(text.begin(),text.end()),handle);}
void event(int type){ble_gap_event ev;ev.type=type;assert(Phone::event(&ev,nullptr)==0);}
std::string value(const Bytes &buf){return std::string(buf.begin(),buf.end());}
void start(){
  using namespace Phone;
  enable(true);poll();
  assert(snapshot().mode==Advertising && ble_hs_cfg.sm_mitm && ble_hs_cfg.sm_sc);
  assert((chars[0].flags&(BLE_GATT_CHR_F_WRITE_AUTHEN|BLE_GATT_CHR_F_WRITE_ENC))==12);
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_PASSKEY_ACTION);
  assert(shown==snapshot().pin);
  event(BLE_GAP_EVENT_SUBSCRIBE);
  assert(command("T1780000000")==BLE_ATT_ERR_INSUFFICIENT_AUTHEN);
  event(BLE_GAP_EVENT_ENC_CHANGE);poll();
  assert(snapshot().mode==Connected && command("T1780000000",7));
  Mica::locked=true;allowNotes(true);
  assert(command("T1780000000") && !snapshot().access);
  Mica::locked=false;
  assert(command("T1780000000")==0 && Mica::clockSet==1780000000);
  assert(command("T+1780000000")&&command("T429496729610")&&command(std::string("T1700000000\0",12)));
  assert(command("H1432:L·luna")==0);
  poll();
  assert(value(writes.back())=="H1432:L·luna");
  assert(command("H?")==0);poll();assert(value(writes.back())=="H1432:L·luna");
  assert(command("H1531:Corall") && Mica::settings.color==4 && !strcmp(watch_language_code(),"ca"));
  puts("BLE · authenticated link, lock gate, clock, profile echo and invalid fields OK");
}
void modules() {
  using namespace Phone;
  assert(Studio::begin());Studio::poll();
  Mica::locked=true;assert(command("@?98124567"));
  Mica::locked=false;assert(!command("@?98124567"));
  Studio::poll();poll();assert(value(writes.back()).find("@98124567H|")==0);
  poll();assert(value(writes.back())=="@98124567=");
  std::ifstream file("apps/aigua.micaapp");
  std::string app(std::istreambuf_iterator<char>(file),{});
  char header[64];
  snprintf(header,sizeof(header),"@+98124567A%04x%08x",unsigned(app.size()),Studio::checksum(app.data(),app.size()));
  assert(!command(header) && command("@=98124567"));
  assert(!command("@:981245670000"+app.substr(0,128)));
  assert(!command("@:981245670080"+app.substr(128)));
  assert(!command("@=98124567"));
  Studio::poll();poll();assert(value(writes.back())=="@98124567?");
  Studio::Ticket offer;assert(Studio::pending(offer) && !strcmp(offer.title,"Gots d’aigua"));
  hostms+=500;assert(Studio::decide(offer.token,true));
  auto pos=writes.size();Studio::poll();poll();assert(value(writes[pos])=="@98124567+");
  assert(Studio::open(0));
  Studio::Screen screen;
  assert(Studio::show(screen,0) && !strcmp(screen.detail,"250 ml"));
  Studio::close();Studio::poll();
  puts("BLE · authenticated catalog, module transfer, on-wrist review and first interaction OK");
}
void cards(){
  using namespace Phone;
  assert(!command("E1780000000\tReunió\tParc"));
  assert(!strcmp(Mica::agenda.title,"Reunió"));
  assert(command("C5") && !command("C") && !Mica::agenda.title[0]);
  assert(!command("N1780000000\t"+std::string(58,'B')+"Ç\tMsg"));
  assert(strlen(Mica::last.title)==58 && !strcmp(Mica::last.body,"Msg"));
  assert(command("R1780000000#2147483648\tX\tText"));
  assert(!command("R1780000000#666\tMaria\tTrucada"));
  assert(Mica::last.call==666);
  assert(!command("R-545")&&Mica::last.call==666);
  decline(666);poll();assert(value(writes.back())=="R666" && Mica::withdrawn==666);
  Mica::settings.useWeather=true;Mica::settings.latE4=420000;
  assert(command("W+")==0);poll();
  auto weather=value(writes.back());
  assert(weather[0]=='W' && weather.substr(weather.find(','))==",420000,0");
  auto reply=weather.substr(0,weather.find(','))+","+std::to_string(time(nullptr))+",12,3,13,2,14,0,15,2";
  assert(!command(reply)&&Mica::recent.temperature[1]==13&&command(reply));
  Mica::Fact f;
  char out[161]{};
  auto request=[&](char code,time_t now){
    std::string wire="fa00bad3";wire+=code;
    assert(f.parse((const uint8_t *)wire.data(),wire.size()) && f.format(out,now));
    assert(!strncmp(out,"Kfa00bad3",9));
    return std::string(out+9);
  };
  setenv("TZ","UTC",1);tzset();
  const auto today=Mica::recent.times[0];
  assert(request('y',today+10).find("12 graus")!=std::string::npos);
  assert(request('y',today+3600).find("13 graus")!=std::string::npos);
  assert(request('y',today+14399).find("15 graus")!=std::string::npos);
  assert(request('y',today+14400)=="No hi ha cap previsió recent.");
  assert(request('y',today-1)=="No hi ha cap previsió recent.");
  Mica::settings.useWeather=false;
  assert(request('y',today+10)=="No hi ha cap previsió recent.");
  assert(request('h',0)=="Ajusta primer l’hora.");
  assert(request('d',1704067200)=="Dilluns, 01/01/2024.");
  assert(request('h',1704067200+4500)=="Són les 01:15.");
  Mica::settings.daily=true;Mica::settings.alarm=420;
  assert(request('c',today)=="Alarma diària a les 07:00.");
  Mica::settings.daily=false;
  assert(request('c',today)=="L’alarma diària està desactivada.");
  assert(!command("N1780000000\tHola\tAvís"));
  Mica::locked=true;
  assert(!f.format(out,today) && Mica::last.utc && !command("N-") && !Mica::last.utc);
  assert(!command("Y0") && !command("Y-") && command("Y1") && command("Y+com.example.app"));
  assert(command("N1780000000\tHola\tAvís") && command("N-x") && command("N-",42));
  Mica::locked=false;
  assert(!command("W-"));
  puts("BLE · agenda, call identifier, decline, UTF-8 clipping, forecast and replay OK");
}
void calendar(){
  using namespace Phone;
  assert(command("C+0,1") && command("C+1,11") && command("C+abc,1") && command("C=1"));
  assert(!command("C+23,2"));
  assert(!command("E+23,0,1797642000,1797645600,0\tReunió\tOrdis"));
  assert(!Mica::agenda.title[0] && command("C=23"));
  assert(command("E+23,1,1797642000,1797645600,0\tJoc\t"));
  assert(command("C+25,2,7") && command("C+25,2,60") && command("C+25,2,10,5"));
  assert(!command("C+25,2,10"));
  assert(!command("E+25,0,1797642000,1797645600,0\tReunió\tOrdis"));
  assert(!command("E+25,1,1797638400,1797724800,1\tFesta\t"));
  assert(!command("C=25") && command("C=25"));
  assert(Mica::size==2 && !strcmp(Mica::synced[0].body,"Ordis") && Mica::synced[1].allDay);
  assert(Mica::synced[0].lead==10 && !Mica::synced[1].lead);
  {
    using namespace Mica;
    Card list[cardCapacity],alerts[cardCapacity];
    unsigned count=0;
    AgendaAlert::replace(list,count,Mica::synced,2);
    auto at=list[0].utc;
    assert(count==2 && !AgendaAlert::next(alerts[0],list,count,at-601));
    assert(AgendaAlert::next(alerts[0],list,count,at-600));
    assert(!strcmp(alerts[0].title,"Reunió") && !strcmp(alerts[0].body,"Ordis"));
    assert(!AgendaAlert::next(alerts[1],list,count,at-599));
    AgendaAlert::replace(list,count,Mica::synced,2);
    assert(list[0].announced && !AgendaAlert::next(alerts[1],list,count,at-381));
    alerts[1].serial=123;alerts[1].received=UINT32_MAX-4000;alerts[1].call=98;
    assert(!AgendaAlert::mayInterrupt(alerts[1],38000) && AgendaAlert::mayInterrupt(alerts[1],58000));
    alerts[1].call=0;
    assert(!AgendaAlert::mayInterrupt(alerts[1],3800) && AgendaAlert::mayInterrupt(alerts[1],4800));
    assert(AgendaAlert::trim(alerts,2,list,count,at-1)==2);
    list[0].body[0]=0;
    assert(AgendaAlert::trim(alerts,2,list,count,at-30)==1 && alerts[0].serial==123 && !alerts[1].serial);
    assert(!AgendaAlert::next(alerts[1],list,count,at-50)); // Changing the place alone is not a second reminder.
    list[0].utc+=900;
    AgendaAlert::replace(list,count,Mica::synced,2);
    assert(!list[0].announced && AgendaAlert::next(alerts[1],list,count,at-1));
    assert(AgendaAlert::trim(alerts,2,list,count,at)==1 && !alerts[1].lead);
    list[0].announced=false;
    assert(!AgendaAlert::next(alerts[1],list,count,at));
    assert(AgendaAlert::next(alerts[1],list,count,at-27) && AgendaAlert::trim(alerts,2,nullptr,0,0)==1);
    puts("Calendar notice · timing, reschedule, revocation, deduplication and call priority OK");
  }
  assert(Mica::pruneAgenda(Mica::synced,2,1797645599)==2);
  assert(Mica::pruneAgenda(Mica::synced,2,1797645600)==1 && Mica::synced[0].allDay && !Mica::synced[1].title[0]);
  assert(Mica::pruneAgenda(Mica::synced,1,1797724800)==0);
  assert(!command("C+70,1") && command("E+70,0,1797642000,1797640000,0\tInvàlid\t") && command("C=70"));
  assert(!command("C+71,1") && command("E+71,1,1797642000,1797645600,0\tOrdre\t"));
  assert(!command("C+72,1") && command("E+72,0,1797642000,1797645600,0\t\tBuit"));
  assert(!command("C+73,1") && command("E+73,0,1797642000,1797645600,0\tTítol\tLloc\tExtra"));
  assert(!command("C+74,0"));hostms+=30000;assert(command("C=74"));
  assert(!strcmp(Mica::agenda.title,"Reunió"));
  assert(!command("C+75,0"));
  Mica::locked=true;poll();assert(command("C=75"));
  assert(command("C",19)&&!command("C") && !Mica::agenda.title[0]);
  Mica::locked=false;poll();assert(value(writes.back())=="C?");
  assert(!command("C+76,0")&&!command("C=76")&&Mica::size==0);
  puts("BLE · atomic agenda replacement, expiry, cancellations, sync on unlock and locked privacy clear OK");
}
void transfers(){
  using namespace Phone;
  writes.clear();
  assert(command("L")==BLE_ATT_ERR_INSUFFICIENT_AUTHOR && command("G42"));
  allowNotes(true);
  negotiated=176;assert(command("L"));negotiated=247;
  assert(command("L42")&&command("G")&&command("G-1")&&command("G4294967338"));
  assert(!command("L") && command("G42"));runJob();
  assert(value(writes[0])=="L42,72000,2,1780000000" && value(writes[1])=="L.");
  writes.clear();
  assert(!command("G42"));failures=2;runJob();
  assert(value(writes[0])=="Gogg" && writes[1][0]=='M' && writes[1][1]==0);
  Bytes final;
  for(size_t i=2;i+1<writes.size();i++){
    auto &chunk=writes[i];
    assert(chunk[0]=='O'&&chunk[1]==uint8_t(i-1)&&chunk.size()<=174);
    final.insert(final.end(),chunk.begin()+2,chunk.end());
  }
  char expected[60];snprintf(expected,sizeof(expected),"Z%zu,%08lx",final.size(),(unsigned long)crc32(0,final.data(),final.size()));
  assert(final==recordingData && value(writes.back())==expected);
  writes.clear();allowNotes(true);hostms+=599992;
  assert(!command("G42"));runJob();
  assert(value(writes.back())=="Xtransfer" && writes.size()<6 && !snapshot().access);
  assert(command("G42"));poll();
  puts("BLE · explicit consent, MTU, sequence wrap, Ogg with marks and CRC, expiry in flight OK");
}
void conversation(){
  using namespace Phone;
  writes.clear();
  assert(command("J11223344SMaduixes") && command("K12345678p"));
  negotiated=165;talk(true);poll();
  assert(!scheduled&&!snapshot().streaming);
  negotiated=247;talk(true);poll();
  assert(scheduled && snapshot().streaming);
  int phase=0,played=0;
  bool offered=false;
  onTick=[&](int n){
    if(n!=20)return;
    ++phase;
    assert(phase<140);
    if(phase==1){
      assert(!micOn&&fill&&snapshot().answering);
      assert(writes.size()==27 && value(writes[0])=="Bca" && value(writes.back())=="F");
      for(int i=1;i<=25;i++)assert(writes[i][0]=='V' && writes[i][1]==i-1 && writes[i].size()==165);
      assert(command("K00000000p") && command("KABCDEF12y") && command("K01234567a"));
      assert(!command("K01234567p") && command("K01234567h"));
      assert(!command("J11223344SMaduixes"));
      assert(command("J11223344SMaduixes"));
      assert(!Mica::approval.choose(0x11223344,true,millis()));
    }
    if(phase==2)assert(value(writes.back())=="K01234567Bateria al 71 per cent.");
    if(phase==22) {
      auto data=Mica::approval.view();
      assert(data.kind=='S' && data.mobile && data.token==0x11223344);
      assert(Mica::approval.choose(data.token,true,millis()));offered=true;
    }
    if(phase==23){
      assert(value(writes.back())=="J11223344+");
      assert(!command("AAfegit a la compra"));
      assert(!command("Z+Primera part.") && !Mica::answer.ready());
      assert(!command("Z- Una mica més."));
      assert(!command("Z. Ja està!") && Mica::answer.ready());
      Mica::Answer::Text full;
      assert(Mica::answer.copy(full) && !strcmp(full.value,"Primera part. Una mica més. Ja està!"));
      assert(!command("QTard") && !strcmp(snapshot().status,"Afegit a la compra"));
      for(int i=1;i<=25;i++){
        auto packet=writes[i];packet[0]='P';
        if(i==1){packet[1]=7;assert(push(packet));packet[1]=0;packet[4]=255;assert(push(packet));packet[4]=0;}
        assert(!push(packet));
        if(i<10)assert(!snapshot().speaking);
        else assert(snapshot().speaking);
      }
      assert(!command("D"));
    }
    if(phase>=23) {
      int16_t block[480];
      int len=fill(block,480);
      if(len>0)played+=len;
    }
  };
  runJob();onTick=nullptr;
  assert(offered && played==12000 && !snapshot().streaming && !fill && !micOn);
  assert(!strcmp(snapshot().status,"Afegit a la compra"));
  assert(command("J11223344SMaduixes"));
  writes.clear();talk(true);poll();
  onTick=[](int){Phone::cancel();};runJob();onTick=nullptr;
  assert(value(writes.back())=="I" && snapshot().status[0]==0 && !fill);
  puts("BLE · real capture worker, 25 frames, 200 ms prefill, speaker, private action acknowledgement, interruption OK");
}
void unpair(){
  using namespace Phone;
  allowNotes(true);
  assert(snapshot().access);
  ble_gap_event stale;
  stale.type=BLE_GAP_EVENT_DISCONNECT;stale.disconnect.conn.conn_handle=17;
  assert(!Phone::event(&stale,nullptr)&&snapshot().access);
  assert(!command("@+01020304A002000000000"));assert(Studio::busy());
  event(BLE_GAP_EVENT_DISCONNECT);Studio::poll();assert(!Studio::busy());
  assert(!snapshot().access && snapshot().mode==Advertising && !Mica::agenda.title[0]);
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);
  authenticated=false;
  event(BLE_GAP_EVENT_ENC_CHANGE);
  assert(terminated==22 && command("H?"));
  event(BLE_GAP_EVENT_DISCONNECT);
  eraseBonds();poll();assert(snapshot().mode==Off&&erased==1&&Mica::radio==Mica::Radio::Off);
  puts("BLE · stale disconnect ignored, unauthenticated peer denied and bonds erased OK");
}
int main(){
  std::ifstream ogg("build/test.ogg",std::ios::binary);
  Bytes clip((std::istreambuf_iterator<char>(ogg)),std::istreambuf_iterator<char>());
  assert(!clip.empty());
  for(int i=0;i<10;i++)recordingData.insert(recordingData.end(),clip.begin(),clip.end());
  start();modules();cards();calendar();transfers();conversation();unpair();
}
