// Compiled into a separate test sketch. No test hooks in the production server.
#pragma once
#include <LittleFS.h>
#include <esp_http_client.h>
#include <esp_rom_sys.h>
#include <esp_ota_ops.h>
#include <esp_heap_caps.h>
#include "src/note_format.h"

extern uint16_t *panelForTesting;
uint16_t *testQRFrames;
namespace PanelClient {
static std::atomic<int> wantScreens;
static constexpr unsigned pixels=466*466;
static void frame() {
  // Capture what was submitted to the LCD after the inclusive clipping,
  // pixel scaling, view transition and partial DMA updates. Run on the
  // frame task, never copy a frame while the display buffers are changing.
  static uint32_t due;
  const auto step=wantScreens.load();
  if (step==1) {
    panelForTesting=testQRFrames+2*pixels;
    pw_wake(HALO_WAKE_TOUCH);
    launch_from_face(ENTRY_WEB);
    due=millis()+1600;
    wantScreens=2;
  } else if ((step==2 || step==3) && Mica::due(millis(),due) && qrVisible && qrView.s>.99f) {
    memcpy(testQRFrames+(step-2)*pixels,panelForTesting,2*pixels);
    esp_rom_printf("MICA WEB saved screen %u size %u\n",unsigned(step-1),unsigned(qrSize));
    if(step==2){webPage=1;due=millis()+800;}
    else panelForTesting=nullptr;
    wantScreens=step+1;
  }
}
using Phase=Mica::PortalInfo;
static char *data;
static constexpr int limit=740*1024;
static uint32_t size;
static int received,advertised,stage;
static const char host[]="192.168.4.1";

static esp_err_t event(esp_http_client_event_t *ev) {
  if(ev->event_id==HTTP_EVENT_ON_HEADER && !strcasecmp(ev->header_key,"X-Mica-Bytes"))
    advertised=atoi(ev->header_value);
  return ESP_OK;
}

// Use the stock Espressif HTTP client and a fresh socket for every exchange.
// Everything stays on the loopback interface of the emulated ESP32-S3.
static int call(const char *path,const char *body=nullptr,const char *pin="042155",
                const char *origin="http://192.168.4.1",int upgrade=0) {
  advertised=received=0;
  esp_http_client_config_t config{};
  config.host="127.0.0.1";config.port=80;config.path=path;
  config.transport_type=HTTP_TRANSPORT_OVER_TCP;
  config.disable_auto_redirect=true;
  config.event_handler=event;
  config.timeout_ms=12000;
  config.buffer_size=2048;
  auto *client=esp_http_client_init(&config);
  if(!client)return -1;
  esp_http_client_set_header(client,"Host",host);
  if(pin)esp_http_client_set_header(client,"X-Mica-PIN",pin);
  if(origin)esp_http_client_set_header(client,"Origin",origin);
  if(body || upgrade)esp_http_client_set_method(client,HTTP_METHOD_POST);
  int write=upgrade?int(size):body?int(strlen(body)):0;
  auto ok=esp_http_client_open(client,write)==ESP_OK;
  if(ok && upgrade) {
    auto *buf=static_cast<char *>(ps_malloc(4096));
    ok=buf!=nullptr;
    // The bad signature must be rejected before the body is even sent.
    const int count=upgrade<0?132:write;
    for(int pos=0;ok && pos<count;){
      const int batch=min(4096,count-pos);
      ok=esp_partition_read(mu_part,pos,buf,batch)==ESP_OK;
      if(!pos && upgrade<0)buf[68]^=1;
      if(ok) ok=esp_http_client_write(client,buf,batch)==batch;
      pos+=batch;
    }
    free(buf);
  } else if (ok && write) ok=esp_http_client_write(client,body,write)==write;
  if(ok)ok=esp_http_client_fetch_headers(client)>=0;
  const auto status=esp_http_client_get_status_code(client);
  while(ok && received<limit) {
    const auto n=esp_http_client_read(client,data+received,min(4096,limit-received));
    if(n<=0) {ok=n==0;break;}
    received+=n;
  }
  data[received]=0;
  ok=ok && esp_http_client_is_complete_data_received(client);
  esp_http_client_cleanup(client);
  if(!ok || status!=200)
    esp_rom_printf("MICA WEB %s status=%d complete=%d bytes=%u\n",path,status,int(ok),received);
  return ok ? status:-1;
}

static constexpr unsigned copies=300;
static bool expand() {
  // Repeat a short recording to exercise hundreds of Ogg pages and collect
  // a complete five-minute download with the same flow as the browser.
  auto source=LittleFS.open("/R001.mca",FILE_READ);
  if(!source || source.size()<16+50*41)return false;
  auto *part=static_cast<uint8_t *>(ps_malloc(16+50*41));
  if(!part)return false;
  bool ok=source.read(part,16+50*41)==16+50*41;
  source.close();
  auto target=LittleFS.open("/R003.mca",FILE_WRITE);
  ok=ok && target && target.write(part,16)==16;
  for(unsigned i=0;ok && i<copies;++i) {
    ok=target.write(part+16,50*41)==50*41;
    if(i%8==0)delay(1);
  }
  target.close();
  free(part);
  return ok;
}

static bool checkOgg() {
  if(advertised!=received || unsigned(received)!=NoteFormat::Ogg::bytes(50*copies))return false;
  int p=0;unsigned number=0;
  while(p<received){
    auto *page=reinterpret_cast<uint8_t *>(data+p);
    if(p+27>received || memcmp(page,"OggS",4) || NoteFormat::get32(page+18)!=number++)return false;
    int n=27+page[26];
    if(p+n>received)return false;
    for(int i=0;i<page[26];++i)n+=page[27+i];
    if(p+n>received || ((p+n==received)!=bool(page[5]&4)))return false;
    const auto want=NoteFormat::get32(page+22);
    memset(page+22,0,4);
    uint32_t crc=0;
    for(int j=0;j<n;++j) {
      crc^=uint32_t(page[j])<<24;
      for(int k=0;k<8;++k)crc=(crc<<1) ^ ((crc>>31)*0x04c11db7u);
    }
    if(crc!=want)return false;
    p+=n;
    if(number%8==0)delay(1);
  }
  return p==received && number==copies+2;
}
#define WEB_CHECK(expr) do { if(!(expr)) {esp_rom_printf("MICA FAIL web stage=%d line=%d rec=%u error=%u\n",stage,__LINE__,unsigned(recordings_state()),unsigned(recordings_error())); \
  stage=99;return true;} } while(0)
static bool scenario(){
  static int running=-1;
  static bool marker;
  static uint32_t due;
  if(running<0) {
    uint8_t header[16]={};
    running=mu_part && esp_partition_read(mu_part,0,header,sizeof(header))==ESP_OK && !memcmp(header,"MICA-S3-175C",12);
    if(running){
      size=NoteFormat::get32(header+12)+132;
      const auto *candidate=esp_ota_get_next_update_partition(nullptr);
      esp_ota_img_states_t state=ESP_OTA_IMG_UNDEFINED;
      if(candidate && esp_ota_get_state_partition(candidate,&state)==ESP_OK &&
         state==ESP_OTA_IMG_ABORTED)stage=20;
    }
  }
  if(!running)return false;
  const auto state=recordings_state();
  if(stage==99){delay(20);return true;}
  WEB_CHECK(!Mica::storageError && recordings_error()==RecordingError::None);
  const auto phase=Mica::portal().phase;
  WEB_CHECK(phase!=Phase::Failed);
  switch(stage){
    case 0:
      if(state!=RecordingState::Idle || Mica::frames<5)break;
      data=static_cast<char *>(ps_calloc(1,limit+1));
      WEB_CHECK(data && Mica::setClock(1800100000) && recordings_start(0));
      esp_rom_printf("MICA WEB start using %lu bytes of signed data\n",(unsigned long)size);
      ++stage;break;
    case 1:
      if(state!=RecordingState::Recording)break;
      if(!marker && recordings_position()>=4800){marker=true;recordings_mark();}
      if(recordings_position()>=26400){recordings_stop();++stage;}
      break;
    case 2:
      if(state!=RecordingState::Idle)break;
      WEB_CHECK(recordings_count()==1 && recordings_marks()==1 && expand());
      // An ordinary capture refreshes the device's index after adding the fixture.
      WEB_CHECK(recordings_start(3));
      ++stage;break;
    case 3:
      if(state==RecordingState::Recording && recordings_position()>=9600){recordings_stop();++stage;}
      break;
    case 4:
      if(state!=RecordingState::Idle)break;
      WEB_CHECK(recordings_count()==3 && recordings_find(3).frames==24000*copies);
      Mica::portalOpen();
      ++stage;break;
    case 5:
      if(phase!=Phase::Ready)break;
      esp_rom_printf("MICA WEB HTTP ready\n");
      WEB_CHECK(call("/",nullptr,nullptr,nullptr)==200 && received>1024 && uint8_t(data[0])==31 && uint8_t(data[1])==139);
      for(int i=0;i<5;++i){
        WEB_CHECK(call("/state",nullptr,"012345")==403);
        if(i<4)WEB_CHECK(call("/session",nullptr,nullptr)==200 && received==16);
      }
      ++stage;break;
    case 6:
      if(phase!=Phase::Closed)break;
      esp_rom_printf("MICA WEB PIN lockout and public session check OK\n");
      testQRFrames=static_cast<uint16_t *>(ps_calloc(3*pixels,sizeof(uint16_t)));
      WEB_CHECK(testQRFrames);
      wantScreens=1;
      ++stage;break;
    case 7:
      if(phase!=Phase::Ready || wantScreens!=4)break;
      WEB_CHECK(call("/settings","{}","042155","http://example.invalid")==403);
      WEB_CHECK(call("/settings",R"({"name":"Canvi\u0000aliè"})")==400);
      WEB_CHECK(call("/settings",R"({"name":"Canvi","brightness":9})")==400);
      WEB_CHECK(call("/settings",R"({"name":"Canvi","bridge":{"a":{"x":1}}})")==400);
      WEB_CHECK(call("/settings",R"({"name":"Canvi"}{""})")==400);
      WEB_CHECK(!strcmp(Mica::options().name,"Mica") && Mica::brightness==7);
      WEB_CHECK(call("/networks","")==200 && strstr(data,"Escola · convidats"));
      WEB_CHECK(call("/settings",R"({"name":"Prèssec","brightness":3,"ssid":"Casa de prova","password":"testing only","lang":3,"color":1,"utc":1800090000})")==200);
      WEB_CHECK(call("/state")==200 && strstr(data,"Prèssec") && strstr(data,"Casa de prova") && !strstr(data,"testing only") && !strstr(data,"042155"));
      WEB_CHECK(Mica::options().color==1 && Mica::brightness==3 && !strcmp(Mica::network().password,"testing only"));
      WEB_CHECK(call("/settings",R"({"ssid":"","password":""})")==200);
      for (const auto c:Mica::network().password)WEB_CHECK(c==0);
      esp_rom_printf("MICA WEB profile OK, radio, clock, memory and origin checks\n");
      ++stage;break;
    case 8:
      WEB_CHECK(call("/note/1.txt")==200 && received>1 && atoi(data)>=200);
      WEB_CHECK(call("/note/1.wav")==200 && unsigned(received)==recordings_find(1).wavSize() && received==advertised && !memcmp(data,"RIFF",4));
      WEB_CHECK(call("/note/3.ogg")==200 && checkOgg());
      esp_rom_printf("MICA WEB Opus transfer %d bytes, %u pages, all CRCs OK\n",received,copies+2);
      WEB_CHECK(call("/note/4294967297/delete","")==404 && recordings_find(1).id==1);
      WEB_CHECK(call("/note/3/delete","")==200 && recordings_count()==2 && !recordings_find(3).id);
      ++stage;break;
    case 9:
      WEB_CHECK(call("/update",nullptr,"042155","http://192.168.4.1",-1)==400 && Mica::portal().phase==Phase::Ready);
      esp_rom_printf("MICA WEB signature rejected before payload\n");
      ++stage;break;
    case 10:
      WEB_CHECK(call("/update",nullptr,"042155","http://192.168.4.1",1)==200);
      WEB_CHECK(Mica::portal().phase==Phase::Review && !strcmp(data,Mica::portal().digest) && strlen(data)==16);
      esp_rom_printf("MICA WEB review %s\n",data);
      WEB_CHECK(call("/state")==409);
      Mica::portalConfirm(false);
      ++stage;break;
    case 11:
      WEB_CHECK(phase==Phase::Ready && esp_ota_get_running_partition()==esp_ota_get_boot_partition());
      esp_rom_printf("MICA WEB cancellation kept app0, heap=%u stack=%u\n",ESP.getFreeHeap(),uxTaskGetStackHighWaterMark(nullptr));
      WEB_CHECK(call("/close","")==200);
      ++stage;break;
    case 12:
      if(phase!=Phase::Closed)break;
      WEB_CHECK(Mica::radio==Mica::Radio::Off);
      free(data);data=nullptr;
      WEB_CHECK(heap_caps_check_integrity_all(true));
      esp_rom_printf("MICA WEB first session checked\n");
      due=millis()+2000;
      ++stage;break;
    case 13:
      if(!Mica::due(millis(),due))break;
      data=static_cast<char *>(ps_calloc(1,limit+1));
      WEB_CHECK(data);
      Mica::portalOpen();
      ++stage;break;
    case 14:
      if(phase!=Phase::Ready)break;
      WEB_CHECK(call("/update",nullptr,"042155","http://192.168.4.1",1)==200);
      WEB_CHECK(Mica::portal().phase==Phase::Review && !strcmp(data,Mica::portal().digest));
      WEB_CHECK(esp_ota_get_running_partition()==esp_ota_get_boot_partition());
      due=millis()+550;
      ++stage;break;
    case 15:
      if(!Mica::due(millis(),due))break;
      WEB_CHECK(phase==Phase::Review && esp_ota_get_running_partition()==esp_ota_get_boot_partition());
      esp_rom_printf("MICA WEB approving %s from app0\n",data);
      Mica::portalConfirm(true);
      ++stage;break;
    case 16:
      WEB_CHECK(false);
      break;
    case 20:
      if(state!=RecordingState::Idle || Mica::frames<5)break;
      WEB_CHECK(!Mica::otaPending && !strcmp(esp_ota_get_running_partition()->label,"app0"));
      WEB_CHECK(recordings_count()==2 && recordings_find(1).id==1 && !recordings_find(3).id);
      WEB_CHECK(Mica::brightness==3 && !strcmp(Mica::options().name,"Prèssec") && !Mica::network().ssid[0]);
      esp_rom_printf("MICA WEB automatic rollback to app0 kept two notes and settings\n");
      stage=99;
  }
  delay(4);
  return true;
}
#undef WEB_CHECK
}
