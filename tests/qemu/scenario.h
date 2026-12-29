// Executed by the actual Xtensa loop task in the test build.
#pragma once
#include <esp_rom_sys.h>
#include <esp_ota_ops.h>
#include <esp_heap_caps.h>
#include <cJSON.h>
#include <Preferences.h>
#include "portal_client.h"
#include "home_client.h"
#include "dav_client.h"
#include "online_client.h"
#include "catalogue_client.h"
#include "usb_client.h"
#include "routes.h"
#include "node_client.h"

#define CHECK_CASE(expr) do { if (!(expr)) { \
  esp_rom_printf("MICA FAIL %d state=%d error=%d frames=%u\n", __LINE__, int(recordings_state()), \
    int(recordings_error()), Mica::frames.load()); step=99; return; }} while (0)
bool simulatedMicEnabled();
extern bool simulateAudioPressure;
extern std::atomic<bool> simulatedOutputFailure,simulatedOutputSignal;
extern std::atomic<uint32_t> simulatedOutputFrames;
struct ExportCheck {
  int n=0;
  bool signal=false;
  static bool send(void *ctx,const uint8_t *p,size_t n) {
    auto &s=*static_cast<ExportCheck*>(ctx);
    if (!s.n && (n!=44 || memcmp(p,"RIFF",4))) return false;
    if (s.n) for (size_t i=0;i<n;++i) if(p[i]) s.signal=true;
    s.n+=n;
    return true;
  }
};

// The runner preloads a second, valid application in OTA slot 1 and
// chooses a fault with a marker outside the application image.
static bool otaScenario() {
  static int test=-1;
  static bool selected=false;
  static bool first=true;
  static const auto *app=esp_ota_get_running_partition();
  static const auto *second=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,nullptr);
  if (test<0) {
    char marker[8]={};
    test=second && esp_partition_read(second,second->size-8,marker,8)==ESP_OK && !memcmp(marker,"OTA",3);
  }
  if (!test) return false;
  if (selected) { delay(10); return true; }
  esp_ota_img_states_t state=ESP_OTA_IMG_UNDEFINED;
  esp_ota_get_state_partition(second,&state);
  if (first) {
    esp_rom_printf("MICA OTA boot=%s state=%u pending=%u\n",app->label,unsigned(state),unsigned(Mica::otaPending.load()));
    first=false;
  }
  if (app->address!=second->address) {
    if (state==ESP_OTA_IMG_INVALID || state==ESP_OTA_IMG_ABORTED) {
      esp_rom_printf("MICA OTA rolled back state=%u\n",unsigned(state));
      selected=true;
    } else if (Mica::frames>=35 && recordings_state()==RecordingState::Idle) {
      if (esp_ota_set_boot_partition(second)!=ESP_OK) esp_rom_printf("MICA FAIL selecting app1\n");
      else esp_rom_printf("MICA OTA selected app1\n");
      selected=true;
    }
  } else if (state==ESP_OTA_IMG_VALID && !Mica::otaPending && Mica::frames>=35) {
    esp_rom_printf("MICA OTA confirmed frames=%u\n",Mica::frames.load());
    selected=true;
  }
  delay(40);
  return true;
}

// Coordinate the first boot with the frame task. Drive samples through the
// peripheral stub instead of calling the screen handlers directly.
extern void simulatedContact(int x,int y);
// The watch-only reset starts from the original app0 boot record, without
// Android, a second application, an OTA transition or any USB command.
static std::atomic<bool> localFormat;
static void resetGesture(){
  static uint32_t opened;
  if(!opened){
    if(!halo_nav_on_face() || Mica::frames<40 || recordings_state()!=RecordingState::Idle)return;
    halo_nav_face_open(FormatScreen::screen,HALO_FX_FADE,CX,370,240,64);
    opened=millis();
  }
  const auto elapsed=millis()-opened;
  if((elapsed>=1200 && elapsed<1350) || (elapsed>=2100 && elapsed<5500))simulatedContact(233,290);
  else simulatedContact(-1,-1);
  if(elapsed>6000 || FormatScreen::failed)esp_rom_printf("MICA FAIL reset gesture\n");
}
static std::atomic<int> checkGestures;
static void panelCheck(){
  static unsigned task=0,frames=0;
  static uint32_t released=0;
  const auto fail=[](){
    simulatedContact(-1,-1);
    esp_rom_printf("MICA FAIL gestures task=%u panel=%u light=%u alerts=%u stack=%u\n",
      task,unsigned(Panels::page),unsigned(Workshop::lightRunning),Mica::cardCount(false),
      uxTaskGetStackHighWaterMark(nullptr));
    checkGestures=-1;
  };
  if(task==0){
    if(!halo_nav_on_face() || pw_mode!=PW_ACTIVE || dp_locked || ui.swipes!=Mica::QuickAlerts){fail();return;}
    Mica::Card message{"Agenda","Canvi de sala"};
    message.utc=time(nullptr);
    Mica::pushCard(message,false);
    strcpy(message.title,"Laia");
    Mica::pushCard(message,false);
    esp_rom_printf("MICA SIM seeded=%u locked=%u dnd=%u psram=%u\n",Mica::cardCount(false),
                   unsigned(Mica::locked.load()),unsigned(Mica::options().dnd),ESP.getFreePsram());
    if(Mica::cardCount(false)!=2){fail();return;}
    task=1;
  }
  if(released && millis()-released<(task==2?1250u:task==9?1900u:task==13?1300u:task==20 || task==29?1400u:260u))return;
  released=0;
  if(task>=14 && task<=17){
    // Exercise two real, debounced long presses and restore the initial state.
    static uint32_t started;
    if(!frames){frames=1;started=millis();simulatedBootLevel=task%2;return;}
    if(millis()-started<(task%2?250u:1350u))return;
    if(task==15){
      Mica::Card blocked{"Silenci","No ha de passar"};
      Mica::pushCard(blocked,false);
      if(!ui.dnd || Mica::cardCount(false)!=1){fail();return;}
    }
    frames=0;++task;return;
  }
  if(task==19){
    static uint32_t first;
    if(!frames){frames=1;first=millis();simulatedContact(233,216);return;}
    if(millis()-first<1100)return;
  }else if(task==1){
    if(frames<11){simulatedContact(233,360-int(frames++)*28);return;}
  }else if(!frames){
    int x=233,y=0;
    switch(task){
      case 2:if(Panels::page!=Panels::Inbox || Mica::cardCount(false)!=2){fail();return;}y=209;break;
      case 3:if(Panels::page!=Panels::Detail){fail();return;}x=311;y=364;break;
      case 4:if(Panels::page!=Panels::Inbox || Mica::cardCount(false)!=1 ||
                strcmp(Mica::card(0,false).title,"Agenda")){fail();return;}
        // With items in the inbox the right-hand button is Clear all.
        // Tap the centre of Shortcuts on the left.
        x=149;y=112;break;
      case 5:if(Panels::page!=Panels::Quick){fail();return;}x=130;y=382;break;
      case 6:if(dp_value!=6){fail();return;}y=286;break;
      case 7:if(Panels::page!=Panels::Keys){fail();return;}y=392;break;
      case 8:if(Panels::page!=Panels::Quick){fail();return;}x=105;y=187;break;
      case 9:if(!Workshop::lightRunning || !Workshop::builtIn() || !Workshop::graphicReady){fail();return;}y=160;break;
      case 10:if(ui.lightTone!=1){fail();return;}x=132;y=260;break;
      case 11:if(ui.lightLevel!=2){fail();return;}y=365;break;
      case 12:if(Workshop::session.state.page!=2){fail();return;}y=373;break;
      case 13:
        if(!halo_nav_on_face() || Workshop::active || Panels::page!=Panels::Closed ||
           dp_value!=6 || ui.lightTone!=1 || ui.lightLevel!=2){fail();return;}
        ++task;return;
      case 18:
        if(ui.dnd || Mica::cardCount(false)!=1){fail();return;}
        Mica::clearCards(false);
        esp_rom_printf("MICA SIM swipe, inbox, brightness, BOOT and lamp OK stack=%u psram=%u\n",
                       uxTaskGetStackHighWaterMark(nullptr),ESP.getFreePsram());
        ++task;return;
      case 20:if(HomePages::mode!=HomePages::Browse){fail();return;}y=340;break;
      case 21:if(HomePages::selected()!='D'){fail();return;}x=311;y=364;break;
      case 22:if(strcmp(HomePages::draft.pages,"0D123")){fail();return;}x=148;y=274;break;
      case 23:if(HomePages::mode!=HomePages::Move){fail();return;}x=318;y=292;break;
      case 24:if(strcmp(HomePages::draft.pages,"01D23")){fail();return;}x=311;y=370;break;
      case 25:y=340;break;
      case 26:x=155;y=102;break;
      case 27:if(HomePages::selected()!='8'){fail();return;}x=311;y=364;break;
      case 28:if(Mica::options().home.custom()){fail();return;}x=299;y=404;break;
      case 29:
        if(!halo_nav_on_face() || HomePages::mode!=HomePages::Closed ||
           strcmp(Mica::options().home.pages,"01D823") || ui.face!=8){fail();return;}
        esp_rom_printf("MICA SIM home hold, add, move and save OK stack=%u psram=%u\n",
                       uxTaskGetStackHighWaterMark(nullptr),ESP.getFreePsram());
        checkGestures=2;return;
      default:fail();return;
    }
    simulatedContact(x,y);frames=1;return;
  }
  simulatedContact(-1,-1);released=millis();frames=0;++task;
}

// Injected after clocks_tick() so NVS writes and presentation use the frame task's real stack.
#include "screen_lab.h"
static std::atomic<int> checkBell;
static void reminderCheck() {
  if(ScreenLab::frame())return;
  if(localFormat){resetGesture();return;}
  PanelClient::frame();
  if(checkGestures==1)panelCheck();
  if (checkBell==1) {
    Mica::Offer o;
    o.kind='A';o.minutes=415;
    bool ok=schedule_offer(o) && Mica::options().daily && Mica::options().alarm==415;
    o.kind='C';
    ok=ok && schedule_offer(o) && !Mica::options().daily;
    o.kind='A';o.minutes=430;
    ok=ok && schedule_offer(o);
    o.kind='K';o.minutes=605;o.token=previewToken=37;o.at=previewStamp=millis();
    wakePreview=Mica::nextAlarm(time(nullptr),605);
    ok=ok && wakePreview==1800090300 && schedule_offer(o) &&
        Mica::reminders.read(0).alarm() && Mica::reminders.read(0).utc==wakePreview && Mica::reminders.erase(0);
    if(!ok){checkBell=-1;return;}
    esp_rom_printf("MICA SIM alarm next=%u daily=%u\n",unsigned(wakePreview),unsigned(Mica::options().alarm));
    o.kind='B';o.minutes=10;
    strcpy(o.text,"Treure el pastís del forn");
    checkBell=schedule_offer(o) && Mica::reminders.count()==1 ? 2:-1;
  } else if (checkBell==3 && ringing) {
    const auto item=Mica::reminders.read(ReminderView::active);
    const bool ok=chronoWatch.bell==Mica::Chrono::Timed && item.notified &&
         !strcmp(item.label,"Treure el pastís del forn") && item.utc>=1800090600;
    // Do not navigate to private content. A locked dismissal must preserve
    // a missed alert until its owner opens the list and deletes it.
    const auto active=ReminderView::active;
    bell_dismiss();
    checkBell=ok && Mica::locked && Mica::reminders.count()==1 && Mica::reminders.erase(active) && Mica::reminders.count()==0 ? 4:-1;
    if(checkBell==4)esp_rom_printf("MICA SIM durable reminder, due on clock sync, dismissal committed, stack=%u\n",
                                   uxTaskGetStackHighWaterMark(nullptr));
  }
}

static bool syntheticPin(bool rebooted) {
  using namespace Mica::Screen;
  const auto start=millis();
  const Digits test={2,0,3,7,9,1};
  if(gate.enabled()!=rebooted || Mica::locked.load()!=rebooted || !gate.submit(rebooted?Verify:Set,test))
    return false;
  gate.process();
  Result out;
  if(!gate.collect(out) || out!=Mica::Screen::OK)return false;
  esp_rom_printf("MICA SIM screen PIN %s in %u ms. stack=%u\n",rebooted?"verified":"saved",
                 unsigned(millis()-start),uxTaskGetStackHighWaterMark(nullptr));
  return true;
}
static void scenario() {
  if(NodeLab::scenario())return;
  if(ScreenLab::scenario())return;
  if(RouteLab::scenario())return;
  static const bool local=[](){
    auto *slot=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,nullptr);
    char marker[8];
    return slot && esp_partition_read(slot,slot->size-8,marker,8)==ESP_OK && !memcmp(marker,"RSTlocal",8);
  }();
  if(local){
    localFormat=true;
    static bool reported;
    if(!reported && FormatScreen::requested){
      reported=true;
      esp_rom_printf("MICA SIM local reset confirmed\n");
    }
    if(FormatScreen::failed)esp_rom_printf("MICA FAIL reset commit\n");
    delay(5);
    return;
  }
  if (LabSerial::scenario() || DavClient::scenario() || OnlineClient::scenario() || CatalogueClient::scenario() || HomeClient::scenario() || PanelClient::scenario() || otaScenario()) return;
  static int step=0;
  static uint32_t count=0;
  static bool mark=false;
  static uint32_t pausedFrame=0,pauseStart=0;
  const auto idle=recordings_state()==RecordingState::Idle;
  const auto recording=recordings_state()==RecordingState::Recording;
  const auto now=millis();
  const auto frames=Mica::frames.load();
  if (step==99) { delay(20); return; }
  if (step!=count) {
    count=step;
    esp_rom_printf("MICA SIM stage=%u time=%u frames=%u heap=%u stack=%u\n",count,now,frames,
                   ESP.getFreeHeap(),uxTaskGetStackHighWaterMark(nullptr));
  }
  CHECK_CASE(now<90000 && checkBell>=0 && checkGestures>=0);
  const auto problem=recordings_error();
  CHECK_CASE(!Mica::storageError && (problem==RecordingError::None ||
             (step==24 && problem==RecordingError::Speaker) || (step==25 && problem==RecordingError::Muted)));
  switch(step) {
    case 0:
      if (!idle || frames<5) break;
      simulateAudioPressure=true;
      CHECK_CASE(ESP.getFlashChipSize()==0x2000000 && ESP.getPsramSize()>=0x780000);
      {
        char digest[65]={};
        esp_rom_printf("MICA SIM checking image\n");
        CHECK_CASE(Mica::runningDigest(digest));
        esp_rom_printf("MICA IMAGE %s\n",digest);
      }
      if (recordings_count()) {
        CHECK_CASE(!strcmp(Mica::options().name,"Bosc"));
        const auto o=Mica::options();
        CHECK_CASE(o.swipes==Mica::QuickAlerts && o.lightTone==1 && o.lightLevel==2);
        CHECK_CASE(!strcmp(o.home.pages,"01D823") && o.face==8 && o.schema==5);
        esp_rom_printf("MICA SIM gestures and lamp preferences restored, custom home restored\n");
        CHECK_CASE(Mica::options().daily && Mica::options().alarm==430);
        CHECK_CASE(syntheticPin(true));
        checkBell=3;
        CHECK_CASE(Mica::setClock(1800090700));
        CHECK_CASE(recordings_count()==2 && recordings_clip(0).kind==2 && recordings_clip(1).kind==1);
        CHECK_CASE(recordings_clip(0).frames>=24000 && recordings_clip(1).frames>=24000);
        const auto clip=recordings_clip(0);
        ExportCheck test;
        CHECK_CASE(recordings_export(clip.id,ClipFormat::Wav,ExportCheck::send,&test));
        CHECK_CASE(test.n==clip.wavSize() && test.signal);
        CHECK_CASE(recordings_delete(clip.id));
        step=5;
        break;
      }
      {
        auto *config=cJSON_Parse(R"({"name":"Bosc","lang":2,"utc":1800090000,"color":2,"face":0,"swipes":1})");
        CHECK_CASE(config && Mica::applyConfig(config));
        cJSON_Delete(config);
      }
      checkGestures=1;
      step=6;
      break;
    case 6:
      if(checkGestures!=2)break;
      CHECK_CASE(syntheticPin(false));
      checkBell=1;
      step=1;
      break;
    case 1:
      if (checkBell!=2) break;
      CHECK_CASE(recordings_start(1));
      ++step;
      break;
    case 2:
      if (!recording) break;
      if (!mark && recordings_position()>=4800) { recordings_mark(); mark=true; }
      if (recordings_position()>=14400 && recordings_marks()==1) {
        CHECK_CASE(simulatedMicEnabled() && recordings_pause(true) && !recordings_pause(true));
        step=31;
      }
      break;
    case 31:
      if (!recordings_paused()) break;
      CHECK_CASE(!simulatedMicEnabled() && !recordings_levels() && !watch_mic_start());
      pausedFrame=recordings_position();
      pauseStart=now;
      recordings_mark();
      step=32;
      break;
    case 32:
      CHECK_CASE(recordings_paused() && !simulatedMicEnabled() && recordings_position()==pausedFrame);
      if (now-pauseStart<650)break;
      CHECK_CASE(recordings_marks()==1 && recordings_pause(false) && !recordings_pause(false));
      step=33;
      break;
    case 33:
      if (recordings_position()<36000 || recordings_position()<pausedFrame+9600) break;
      CHECK_CASE(simulatedMicEnabled() && recordings_marks()==1 && recordings_pause(true));
      step=34;
      break;
    case 34:
      if (!recordings_paused()) break;
      CHECK_CASE(!simulatedMicEnabled() && !recordings_levels());
      pausedFrame=recordings_position();
      recordings_stop();
      CHECK_CASE(!recordings_pause(false));
      step=3;
      break;
    case 3:
      if (!idle) break;
      CHECK_CASE(recordings_count()==1 && recordings_marks()==1 && !recordings_paused() && !simulatedMicEnabled());
      CHECK_CASE(recordings_clip(0).frames==pausedFrame);
      esp_rom_printf("MICA SIM mic off, pause, resume and stop paused OK\n");
      {
        const auto clip=recordings_clip(0);
        CHECK_CASE(clip.kind==1 && clip.frames>=36000 && clip.utc>=1800090000);
        ExportCheck test;
        CHECK_CASE(recordings_export(clip.id,ClipFormat::Wav,ExportCheck::send,&test));
        CHECK_CASE(test.n==clip.wavSize() && test.signal);
        esp_rom_printf("MICA SIM Opus %u samples decoded, 1 marker, data=%d\n",clip.frames,test.n);
      }
      CHECK_CASE(recordings_mark_frame(0)>=4800 && recordings_mark_frame(0)<36000);
      CHECK_CASE(recordings_play(recordings_clip(0).id));
      step=20;
      break;
    case 20:
      if (!idle && recordings_position()<2400) break;
      CHECK_CASE(!idle && recordings_levels()!=0);
      recordings_seek(20160);
      step=21;
      break;
    case 21:
      if (!idle && recordings_position()<20160) break;
      CHECK_CASE(!idle);
      recordings_seek(2400);
      step=22;
      break;
    case 22:
      if (!idle && recordings_position()>=20160) break;
      CHECK_CASE(!idle && recordings_position()>=2400);
      esp_rom_printf("MICA SIM seek forward and back in Opus OK\n");
      step=23;
      break;
    case 23:
      if (!idle) break;
      CHECK_CASE(recordings_position()==recordings_clip(0).frames);
      CHECK_CASE(recordings_error()==RecordingError::None && simulatedOutputSignal && simulatedOutputFrames>0);
      simulatedOutputFailure=true;
      CHECK_CASE(recordings_play(recordings_clip(0).id));
      step=24;
      break;
    case 24:
      if (!idle) break;
      CHECK_CASE(recordings_error()==RecordingError::Speaker && recordings_position()==0);
      simulatedOutputFailure=false;
      halo_audio_volume(0);
      CHECK_CASE(recordings_play(recordings_clip(0).id));
      step=25;
      break;
    case 25:
      if (!idle) break;
      CHECK_CASE(recordings_error()==RecordingError::Muted && recordings_position()==0);
      halo_audio_volume(pl_codec_volume(pl_vol));
      simulatedOutputFrames=0;
      simulatedOutputSignal=false;
      CHECK_CASE(recordings_play(recordings_clip(0).id));
      step=26;
      break;
    case 26:
      if (!idle) break;
      CHECK_CASE(recordings_error()==RecordingError::None && simulatedOutputSignal &&
                 simulatedOutputFrames==recordings_clip(0).frames);
      esp_rom_printf("MICA SIM stereo output, failed transfer, mute and retry OK\n");
      CHECK_CASE(recordings_start(2));
      step=30;
      break;
    case 30:
      if (recording && recordings_position()>=60000) {
        esp_rom_printf("MICA SIM cut power during recording\n");
        step=99;
      }
      break;
    case 5:
      if (!idle || frames<35 || checkBell!=4) break;
      CHECK_CASE(recordings_count()==1 && recordings_clip(0).kind==1);
      CHECK_CASE(heap_caps_check_integrity_all(true));
      esp_rom_printf("MICA SIM restored preferences and recovered note, frames=%u heap=%u psram=%u minheap=%u\n",
                     frames,ESP.getFreeHeap(),ESP.getFreePsram(),ESP.getMinFreeHeap());
      step=99;
      break;
  }
  delay(2);
}
#undef CHECK_CASE
