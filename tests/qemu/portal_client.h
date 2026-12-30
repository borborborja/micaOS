// Compiled into a separate test sketch. No test hooks in the production server.
#pragma once
#include <LittleFS.h>
#include <esp_http_client.h>
#include <esp_rom_sys.h>
#include <esp_ota_ops.h>
#include <esp_heap_caps.h>
#include "src/note_format.h"
#include "src/diagnosis.h"
#include "src/portable.h"
extern std::atomic<unsigned> labCleanupBytes;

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
                const char *origin="http://192.168.4.1",int upgrade=0,int binary=0,const char *session=nullptr) {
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
  if(session)esp_http_client_set_header(client,"X-Mica-Session",session);
  if(origin)esp_http_client_set_header(client,"Origin",origin);
  if(body || upgrade)esp_http_client_set_method(client,HTTP_METHOD_POST);
  int write=upgrade?int(size):binary?binary:body?int(strlen(body)):0;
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
static bool studioResult(const char *text){
  Studio::poll();
  return call("/studio")==200 && strstr(data,text);
}
// The HTTP client must not block Portable::poll on the loop task.
static bool archiveProbe(uint8_t *input){
  using namespace Mica::Portable;
  if(call("/session")!=200||received!=16)return false;
  char tag[17]{};memcpy(tag,data,16);
  input[0]='~';input[1]='G';put(input+2,3001);put(input+6,0);input[header]=files;
  const char *wire=reinterpret_cast<char *>(input);
  if(call("/backup",wire,"042155","http://192.168.4.1",0,header+1,"old")!=409)return false;
  auto *reply=reinterpret_cast<const uint8_t *>(data);
  auto send=[&](char op,unsigned seq,unsigned payload,Code code){
    input[1]=op;put(input+6,seq);
    auto http=call("/backup",wire,"042155","http://192.168.4.1",0,header+payload,tag);
    bool ok=http==200 && received>=int(prefix) && !memcmp(input,reply,header) && reply[header]==code;
    if(!ok)esp_rom_printf("MICA WEB backup %c http=%d got=%d wanted=%d\n",op,http,int(reply[header]),int(code));
    return ok;
  };
  input[header]=files|credentials;
  if(!send('G',0,1,Denied)||!send('U',0,proofBytes,Denied)||!send('V',0,0,Denied))return false;
  input[header]=files;
  if(!send('G',0,1,Wait))return false;
  Request r;bool approved;
  if(!prompt(r,approved)||approved||!r.panel()||r.write||r.flags!=files)return false;
  decide(r,false);
  if(!send('?',1,0,Denied))return false;
  put(input+2,3002);
  if(!send('G',0,1,Wait)||!prompt(r,approved)||approved||call("/state")!=409)return false;
  decide(r,true);
  if(!send('?',1,0,Ok)||!send('I',2,0,Ok)||memcmp(data+prefix+4,"settings.json",13))return false;
  if(!send('R',3,0,Ok)||received<100||strstr(data+prefix,"testing only"))return false;
  if(!send('F',4,0,Ok)||!send('I',5,0,Ok)||!send('R',6,0,Ok)||received<=int(prefix))return false;
  const auto crc=update(0,reply+prefix,received-prefix);
  if(!send('R',6,0,Ok)||crc!=update(0,reply+prefix,received-prefix)||!send('X',7,0,Ok))return false;
  put(input+2,3003);input[header]=files;
  if(!send('P',0,1,Wait)||!prompt(r,approved)||approved||!r.write)return false;
  decide(r,true);
  if(!send('?',1,0,Ok))return false;
  put(input+header,12);put(input+header+4,0);memcpy(input+header+8,"settings.json",13);
  if(!send('W',2,21,Denied))return false;
  put(input+2,3004);input[header]=files;
  if(!send('P',0,1,Wait)||!prompt(r,approved)||approved)return false;
  decide(r,true);
  if(!send('?',1,0,Ok))return false;
  put(input+header,panelBlock);put(input+header+4,0);memcpy(input+header+8,"R050.pcm",8);
  if(!send('W',2,16,Ok))return false;
  memset(input+header,97,panelBlock);
  if(!send('D',3,panelBlock,Ok)||!send('X',4,0,Ok))return false;
  return !LittleFS.exists("/R050.pcm")&&!LittleFS.exists("/.restore")&&call("/state")==200;
}
static bool archivePanel(){
  static std::atomic<int> result{0};
  result=0;
  if(xTaskCreate([](void *){
    auto *frame=static_cast<uint8_t *>(ps_calloc(1,Mica::Portable::panelFrame));
    const bool ok=frame&&archiveProbe(frame);
    free(frame);result=ok?1:-1;vTaskDelete(nullptr);
  },"zip_panel",12288,nullptr,2,nullptr)!=pdPASS)return false;
  while(!result){Mica::Portable::poll();delay(4);}
  if(result==1)esp_rom_printf("MICA WEB archive consent, denial, private rejection, replay and cancellation OK\n");
  return result==1;
}
static bool studioChange(char type,const uint8_t *raw,unsigned n) {
  const int head=n>65535?25:23;
  auto *p=static_cast<char *>(ps_malloc(head+n));
  if(!p)return false;
  snprintf(p,head+1,"@+25430564%c%0*x%08x",type,head-19,n,unsigned(Studio::checksum(raw,n)));
  memcpy(p+head,raw,n);
  auto code=call("/studio",p,"042155","http://192.168.4.1",0,n+head);
  free(p);
  if(type=='T')return code==200 && studioResult("@25430564J|") && strstr(data,"@25430564=");
  Studio::Ticket offer;
  if(code!=200 || !studioResult("@25430564?") || !Studio::pending(offer) || offer.bytes!=n ||
     call("/settings",R"({"name":"Other"})")!=409)return false;
  delay(530);
  return Studio::decide(offer.token,true) && studioResult("@25430564+");
}
static bool workApps(){
  if(!studioChange('A',reinterpret_cast<const uint8_t *>(Mini::focusManifest),Mini::focusBytes) ||
     !studioChange('A',reinterpret_cast<const uint8_t *>(Mini::tasksManifest),Mini::tasksBytes) ||
     call("/studio","@J0000ffee")!=200 || !studioResult("@0000ffeeJ|00000000|0000000000000000|0"))return false;
  static char list[2982];
  int offset=snprintf(list,sizeof(list),"00000000MTS10000000000000000\n");
  for(int i=1;i<=24;++i){
    const int n=snprintf(list+offset,sizeof(list)-offset,"%016d%016d%d%d20261220%080d\n",i,0,i%2,1,i);
    if(n!=123)return false;
    offset+=n;
  }
  if(offset!=2981 || !studioChange('T',reinterpret_cast<const uint8_t *>(list),offset) ||
     call("/studio","@J0000fff1")!=200 || !studioResult("@0000fff1J|") ||
     !strstr(data,"|0000000000000000|24\n") || !strstr(data,"@0000fff1T|0000000000000024") ||
     !strstr(data,"0000000000000024\n@0000fff1="))return false;
  for(unsigned i=0;i<2;++i){
    const auto *raw=reinterpret_cast<const uint8_t *>(i?Mini::tasksManifest:Mini::focusManifest);
    const auto crc=Studio::checksum(raw,i?Mini::tasksBytes:Mini::focusBytes);
    char packet[40];snprintf(packet,sizeof(packet),"@-44332211%x%08x",i,unsigned(crc));
    if(call("/studio",packet)!=200 || !studioResult("@44332211?"))return false;
    delay(530);
    if(!Studio::decide(0x44332211,true)||!studioResult("@44332211+"))return false;
  }
  if(call("/studio","@J0000fffa")!=200 || !studioResult("@0000fffa!stale"))return false;
  esp_rom_printf("MICA WEB Pomodoro, Tasques, 24 full rows through PIN panel, uninstall OK\n");
  return true;
}
static bool backups(){
  static constexpr char set[]="MAB10000000026\n\nhttps://dav.example.invalid/Notes/\nlocal-test\nlocal-test-password";
  static constexpr char off[]="MAB10000000100\n\n\n\n";
  if(call("/studio","@Q0000ffeb")!=200 || !studioResult("@0000ffebQ|1|00000000|0|0|0") ||
     !studioChange('Y',reinterpret_cast<const uint8_t *>(set),sizeof(set)-1) ||
     call("/studio","@Q0000ffec")!=200 || !studioResult("@0000ffecQ|1|00000001|2|4|0|0|2|") ||
     strstr(data,"local-test") || strstr(data,"dav.example") ||
     !studioChange('Y',reinterpret_cast<const uint8_t *>(off),sizeof(off)-1) ||
     call("/studio","@Q0000ffed")!=200 || !studioResult("@0000ffedQ|1|00000002|0|0|0|0|0|"))return false;
  esp_rom_printf("MICA WEB backup approval, count, private receipt and revocation OK\n");
  return true;
}
static bool installStudio() {
  if(!backups() || !workApps())return false;
  const auto left=recordings_free_bytes();
  const auto psram=ESP.getFreePsram();
  unsigned offset=0x500000,appBytes=0;
  if(call("/studio","@?a1234123")!=200 || !studioResult("@a1234123H|0|"))return false;
  if(call("/studio","@M11223344080")!=200 || !studioResult("@11223344+"))return false;
  bool ok=true;
  {
    uint32_t n=0;
    if(esp_partition_read(mu_part,offset,&n,4)!=ESP_OK || n<=65535 || n>Pet::maxBytes)return false;
    auto *item=static_cast<uint8_t *>(ps_malloc(n));
    if(!item)return false;
    ok=esp_partition_read(mu_part,offset+4,item,n)==ESP_OK && studioChange('V',item,n);
    free(item);
    Studio::Catalog idx;Studio::catalog(idx);
    Pet::Pose out;
    const auto &sol=idx.mascot(Studio::petAt(2));
    if(!ok || idx.pet.bytes || sol.bytes!=n || strcmp(sol.name,"Sol") ||
       !Studio::pose(out,Mica::Thinking,Mica::Tone::Calm,0,-1,false,2) || !out.detail ||
       out.detail->index!=45 || out.detail->width!=144 || out.detail->alpha[0]!=0xfb ||
       out.detail->rgb[0]!=0xf8 || !heap_caps_check_integrity_all(true))return false;
    offset+=4+n;
    esp_rom_printf("MICA WEB MPX2 via AP OK · %u bytes, PSRAM %u\n",n,ESP.getFreePsram());
  }
  for(unsigned i=0;i<Mini::slots+2+Scene::faces && ok;++i) {
    uint32_t n=0;
    if(esp_partition_read(mu_part,offset,&n,4)!=ESP_OK || n<1 || n>Pet::maxBytes)return false;
    auto *item=static_cast<uint8_t *>(ps_calloc(1,n+1));
    if(!item)return false;
    const bool app=i<Mini::slots,face=i>=Mini::slots+2;
    if(app)appBytes+=n;
    ok=esp_partition_read(mu_part,offset+4,item,n)==ESP_OK && studioChange(app?'A':face?'F':'P',item,n);
    // Keep Troc in the second profile when Xispa replaces the first.
    if(i==Mini::slots && ok)ok=studioChange('U',item,n);
    offset+=4+n;
    if(i==0 && ok) {
      auto *revision=strstr(reinterpret_cast<char *>(item),"|1|");
      if(revision)revision[1]='2';
      ok=revision && studioChange('A',item,n);
    }
    free(item);
    if(app && ok) {
      Studio::Screen page;
      ok=Studio::open(i) && Studio::show(page) && page.title[0] && page.count;
      if(i==0)ok=ok && Studio::show(page,0) && Studio::show(page,0) && !strcmp(page.value,"2 / 8");
      Studio::close();
      ok=ok && Studio::flush();
    }else if(face && ok){
      Mini::Info info;
      const auto dial=4+i-(Mini::slots+2);
      ok=Mica::options().face==dial && Studio::faceInfo(dial,info) && info.bytes==n;
    }else if(ok) {
      Pet::Pose pose;
      const uint32_t crc=i==Mini::slots?0x972bc072:0x31594954;
      ok=Studio::pose(pose,Mica::Idle,Mica::Tone::Calm,400,9) && pose.key==(crc^(57u+9u));
    }
    if(!ok)esp_rom_printf("MICA FAIL catalogue slot %u\n",i);
  }
  if(!ok || !heap_caps_check_integrity_all(true))return false;
  esp_rom_printf("MICA WEB 8 apps, 2 Android pets, source=%u PSRAM before=%u after=%u\n",appBytes,psram,ESP.getFreePsram());
  if(!ok || recordings_free_bytes()>=left || call("/studio","@?a1234124")!=200 ||
     !studioResult("@a1234124A|0|aigua|2") || !strstr(data,"@a1234124A|7|series|1") ||
     !strstr(data,"@a1234124P|51326|31594954|73|Xispa") || !strstr(data,"@a1234124F|10|marea|1|") ||
     !strstr(data,"@a1234124F|13|refugi|1|") || !strstr(data,"@a1234124=") ||
     strstr(data,"|Troc") || strstr(data,"|Sol"))return false;
  if(call("/studio","@?a12341253")!=200 || !studioResult("@a1234125P|51326|31594954|73|Xispa|8\n") ||
     !strstr(data,"@a1234125P|51326|972bc072|73|Troc|14\n") ||
     !strstr(data,"|Sol|15\n") || !strstr(data,"@a1234125="))return false;
  Mini::Info marea;
  if(!Studio::faceInfo(4,marea))return false;
  char packet[40];
  snprintf(packet,sizeof(packet),"@S88341234a%08x",unsigned(marea.crc));
  if(call("/studio",packet)!=200 || !studioResult("@88341234?"))return false;
  delay(540);
  if(!Studio::decide(0x88341234,true) || !studioResult("@88341234+") || Mica::options().face!=4)return false;
  if(call("/settings",R"({"shortcut":16,"doubleApp":"aigua","triple":12,"hold":4})")!=200 ||
     call("/state")!=200 || !strstr(data,"Marea") || !strstr(data,"Refugi") ||
     !strstr(data,"\"doubleApp\":\"aigua\"") || !strstr(data,"\"triple\":12") || !strstr(data,"\"hold\":4"))return false;
  if(call("/studio","@K00bb10ac4")!=200 || !studioResult("@00bb10acK|4|4|"))return false;
  auto *stamp=strrchr(data,'|');
  if(!stamp || strlen(stamp)<9)return false;
  snprintf(packet,sizeof(packet),"L1|%.8s|4|40DW6B8",stamp+1);
  if(!studioChange('L',reinterpret_cast<const uint8_t *>(packet),strlen(packet)) ||
     call("/studio","@K00bb10ad4")!=200 || !studioResult("@00bb10adK|4|4|40DW6B8|0|"))return false;
  esp_rom_printf("MICA WEB home pages verified over HTTP\n");
  esp_rom_printf("MICA WEB 4 MICA2 faces and shortcuts, free PSRAM=%u stack=%u\n",ESP.getFreePsram(),uxTaskGetStackHighWaterMark(nullptr));
  esp_rom_printf("MICA WEB app v2, state and pet installed on LittleFS before=%u after=%u internal=%u min=%u\n",
                 unsigned(left),unsigned(recordings_free_bytes()),heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
                 heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
  return recordings_count()==2 && LittleFS.exists("/.mica-0") && LittleFS.exists("/.mica-8") &&
      LittleFS.exists("/.mica-14") && LittleFS.exists("/.mica-15");
}
static bool restoreStudio(){
  Studio::poll();
  Studio::Catalog idx;
  Studio::catalog(idx);
  Studio::Screen page;
  Pet::Pose out;
  for(const auto &item:idx.apps)if(!item.bytes || !item.id[0])return false;
  if(idx.hidden!=128 || idx.damaged || idx.apps[0].revision!=2 || idx.pet.frames!=73 || idx.pet.crc!=0x31594954 ||
     !Studio::pose(out,Mica::Idle,Mica::Tone::Calm,400,9) || out.color[4]!=0xf58d42 ||
     !Studio::open(0) || !Studio::show(page) || strcmp(page.value,"2 / 8"))return false;
  Studio::close();
  if(idx.mascot(Studio::petAt(1)).crc!=0x972bc072 || strcmp(idx.mascot(Studio::petAt(2)).name,"Sol") ||
     !Studio::pose(out,Mica::Idle,Mica::Tone::Calm,400,9,false,1) || out.key!=(0x972bc072u^(57u+9u)) ||
     !Studio::pose(out,Mica::Thinking,Mica::Tone::Calm,0,-1,false,2) || !out.detail ||
     out.detail->index!=45 || out.detail->width!=144)return false;
  esp_rom_printf("MICA WEB recovered three profile pets after rollback\n");
  const auto left=recordings_free_bytes();
  const auto prefs=Mica::options();
  if(strcmp(prefs.home.pages,"40DW6B8") || prefs.face!=4 || prefs.shortcut!=16 || strcmp(prefs.targets[0],"aigua") || prefs.triple!=12 || prefs.hold!=4)return false;
  for(const auto &item:idx.faces)if(!item.bytes || !item.graphic)return false;
  for(unsigned slot=0;slot<Studio::storageSlots;++slot) {
    if(slot==Studio::menuSlot)continue;
    char packet[40],reply[Studio::replySize];
    const auto crc=Studio::isPet(slot) ? idx.mascot(slot).crc :
        Studio::isFace(slot) ? idx.faces[slot-Studio::firstFace].crc : idx.apps[slot].crc;
    snprintf(packet,sizeof(packet),"@-44332211%x%08x",slot,unsigned(crc));
    if(!Studio::input(Studio::Link::Phone,packet,strlen(packet)))return false;
    Studio::poll();delay(510);
    if(!Studio::decide(0x44332211,true))return false;
    Studio::poll();
    if(!Studio::response(Studio::Link::Phone,reply) || strcmp(reply,"@44332211+"))return false;
  }
  Studio::catalog(idx);
  for(const auto &item:idx.apps)if(item.bytes)return false;
  for(const auto &item:idx.faces)if(item.bytes)return false;
  for(unsigned i=0;i<Studio::petCount;++i)if(idx.mascot(Studio::petAt(i)).bytes)return false;
  if(Mica::options().face!=0)return false;
  esp_rom_printf("MICA WEB removed app and pet before=%u after=%u\n",unsigned(left),unsigned(recordings_free_bytes()));
  return !LittleFS.exists("/.mica-0") && !LittleFS.exists("/.mica-8") && !LittleFS.exists("/.mica-new") &&
      !LittleFS.exists("/.mica-14") && !LittleFS.exists("/.mica-15") &&
      recordings_free_bytes()>left && recordings_count()==2 && heap_caps_check_integrity_all(true);
}
static bool scenario(){
  static int running=-1;
  static unsigned lockouts;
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
      WEB_CHECK(!Mica::portal().pinLimit);
      labCleanupBytes=0;
      esp_rom_printf("MICA WEB HTTP ready\n");
      WEB_CHECK(call("/",nullptr,nullptr,nullptr)==200 && received>1024 && uint8_t(data[0])==31 && uint8_t(data[1])==139);
      for(int i=0;i<5;++i){
        WEB_CHECK(call("/state",nullptr,"012345")==403);
        WEB_CHECK(strstr(data,i==0?"Queden 4 intents":i==3?"Queda un intent":i==4?"PIN nou":"PIN incorrecte"));
        if(i<4)WEB_CHECK(call("/session",nullptr,nullptr)==200 && received==16);
      }
      due=millis()+10000;
      ++stage;break;
    case 6:
      if(phase!=Phase::Closed || !labCleanupBytes.load()){
        WEB_CHECK(!Mica::due(millis(),due));break;
      }
      WEB_CHECK(labCleanupBytes>=2048 && Mica::portal().pinLimit && !Mica::portal().pin[0]);
      WEB_CHECK(Mica::radio==Mica::Radio::Off && heap_caps_check_integrity_all(true));
      if(++lockouts<3){Mica::portalOpen();stage=5;break;}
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
      WEB_CHECK(call("/settings",R"({"name":"Canvi","hold":17})")==400);
      WEB_CHECK(call("/settings",R"({"name":"Canvi","swipes":3})")==400);
      WEB_CHECK(call("/settings",R"({"swipes":-1})")==400);
      WEB_CHECK(Mica::options().swipes==Mica::QuickApps);
      WEB_CHECK(call("/settings",R"({"name":"Canvi","triple":16,"tripleApp":"../aigua"})")==400);
      WEB_CHECK(call("/settings",R"({"name":"Canvi","face":4})")==400);
      WEB_CHECK(call("/settings",R"({"name":"Canvi","bridge":{"a":{"x":1}}})")==400);
      WEB_CHECK(call("/settings",R"({"name":"Canvi"}{""})")==400);
      WEB_CHECK(!strcmp(Mica::options().name,"Mica") && Mica::brightness==7);
      WEB_CHECK(call("/networks","")==200 && strstr(data,"Escola · convidats"));
      WEB_CHECK(call("/settings",R"({"name":"Prèssec","brightness":3,"swipes":2,"ssid":"Casa de prova","password":"testing only","lang":3,"color":1,"utc":1800090000})")==200);
      WEB_CHECK(call("/state")==200 && strstr(data,"Prèssec") && strstr(data,"Casa de prova") && !strstr(data,"testing only") && !strstr(data,"042155"));
      WEB_CHECK(call("/settings",R"({"order":3,"raise":0})")==400);
      WEB_CHECK(call("/settings",R"({"order":2,"raise":4})")==400);
      WEB_CHECK(call("/settings",R"({"order":1,"raise":0})")==200);
      WEB_CHECK(call("/state")==200 && strstr(data,"\"order\":1") && strstr(data,"\"raise\":0") && strstr(data,"\"sensor\":"));
      WEB_CHECK(call("/settings",R"({"order":0,"raise":1})")==200);
      WEB_CHECK(call("/diagnostics")==409);
      Mica::Diag::log.set(true);
      {uint8_t info[Mica::Diag::snapshotBytes]={7};
       Mica::Diag::log.update(info);Mica::Diag::record(Mica::Diag::Mark);}
      WEB_CHECK(call("/diagnostics")==200 && received>=69 && *data=='%' && data[1]==1);
      Mica::Diag::log.set(false);
      WEB_CHECK(call("/agenda","C*9,1,5,1800090000,1800190000,0\nE+9,0,1800093600,1800095400,0\tCita de prova\tOlot\nC=9")==200);
      WEB_CHECK(call("/agenda","C*1,1,0,1800090000,1800190000,0\nC=1")==400);
      WEB_CHECK(call("/agenda","C*2,1,5,1800090000,1800190000,0\nE+2,0,1800093600,1800095400,0\tAltres\t\nC=2\nC")==400);
      WEB_CHECK(call("/state")==200 && strstr(data,"\"agenda\":1") && !strstr(data,"Cita de prova"));
      WEB_CHECK(call("/agenda","C")==200 && call("/state")==200 && strstr(data,"\"agenda\":0"));
      esp_rom_printf("MICA WEB priority, motion, diagnostics and atomic calendar OK\n");
      WEB_CHECK(strstr(data,"\"swipes\":2") && Mica::options().swipes==Mica::AlertsApps);
      WEB_CHECK(Mica::options().color==1 && Mica::brightness==3 && !strcmp(Mica::network().password,"testing only"));
      WEB_CHECK(call("/settings",R"({"ssid":"","password":""})")==200);
      for (const auto c:Mica::network().password)WEB_CHECK(c==0);
      // Seed two credentials through the actual AP settings handler.
      WEB_CHECK(call("/settings",R"({"networks":"5701000102030000000508486f7573656c61622d6b65797306094d6f62696c656c61622d70686f6e65","lightTone":1,"lightLevel":2,"alarmSound":2})")==200);
      WEB_CHECK(call("/state")==200 && strstr(data,"House") && strstr(data,"Mobile") && strstr(data,"\"revision\":4") &&
                strstr(data,"\"lightTone\":1") && strstr(data,"\"lightLevel\":2") && strstr(data,"\"alarmSound\":2") &&
                !strstr(data,"lab-keys") && !strstr(data,"lab-phone") && !strstr(data,"6c61622d70686f6e65"));
      WEB_CHECK(!strcmp(Mica::network().password,"lab-keys"));
      WEB_CHECK(call("/settings",R"({"networks":"5701000102030000000508486f7573656c61622d6b65797306094d6f62696c656c61622d70686f6e65","brightness":2})")==400 && Mica::brightness==3);
      WEB_CHECK(call("/settings",R"({"networks":"57010000020400000006ff4d6f62696c6505ff486f757365","password":"one-more"})")==400);
      WEB_CHECK(call("/settings",R"({"networks":"57010000020400000006ff4d6f62696c6505ff486f757365"})")==200);
      WEB_CHECK(Mica::Wireless::read().count==2 && !Mica::Wireless::read().enabled && !Mica::network().ssid[0]);
      WEB_CHECK(call("/state")==200 && strstr(data,"Mobile") && strstr(data,"House") &&
                strstr(data,"Mobile")<strstr(data,"House") && !strstr(data,"lab-phone") && !strstr(data,"lab-keys"));
      WEB_CHECK(call("/settings",R"({"networks":"570100000005000000"})")==200);
      WEB_CHECK(!Mica::Wireless::read().count && !Mica::Wireless::read().enabled && Mica::Wireless::read().revision==6);
      esp_rom_printf("MICA WEB known networks, revision, privacy, alarm sound and torch OK\n");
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
      WEB_CHECK(archivePanel());
      WEB_CHECK(installStudio());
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
      WEB_CHECK(Mica::radio==Mica::Radio::Off && !Mica::portal().pinLimit);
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
      WEB_CHECK(Mica::brightness==3 && !strcmp(Mica::options().name,"Xispa") && !Mica::network().ssid[0]);
      WEB_CHECK(!Mica::Wireless::read().enabled && !Mica::Wireless::read().count &&
                Mica::Wireless::read().revision==6 && Mica::options().lightTone==1 &&
                Mica::options().lightLevel==2 && Mica::Wake::shared.sound()==2);
      WEB_CHECK(restoreStudio());
      esp_rom_printf("MICA WEB automatic rollback to app0 kept two notes and settings\n");
      stage=99;
  }
  delay(4);
  return true;
}
#undef WEB_CHECK
}
