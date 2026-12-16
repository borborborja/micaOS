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
std::atomic<Radio> radio;
std::atomic<Sync> sync;
std::atomic<bool> locked;
Forecast recent;
time_t clockSet;
uint32_t withdrawn=0;
Options options(){return settings;}
void change(const Options &o){settings=o;}
void clearCards(bool calendar){(calendar?agenda:last)={};}
void pushCard(const Card &card,bool calendar){(calendar?agenda:last)=card;}
void withdrawCall(uint32_t id){withdrawn=id;if(last.call==id)last={};}
bool setClock(time_t when){if(!validTime(when))return false;clockSet=when;return true;}
void publishWeather(const Forecast &value){recent=value;}
bool acquire(Radio r){if(radio!=Radio::Off)return false;radio=r;return true;}
void release(){radio=Radio::Off;}
}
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
  assert(!command("W-"));
  puts("BLE · agenda, call identifier, decline, UTF-8 clipping, forecast and replay OK");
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
  assert(command("J11223344SMaduixes"));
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
      assert(!command("J11223344SMaduixes"));
      assert(command("J11223344SMaduixes"));
      assert(!Mica::approval.choose(0x11223344,true,millis()));
    }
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
  event(BLE_GAP_EVENT_DISCONNECT);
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
  start();cards();transfers();conversation();unpair();
}
