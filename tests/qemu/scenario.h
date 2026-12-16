// Executed by the actual Xtensa loop task in the test build.
#pragma once
#include <esp_rom_sys.h>
#include <esp_ota_ops.h>
#include <esp_heap_caps.h>
#include <cJSON.h>
#include <Preferences.h>
#include "portal_client.h"
#include "home_client.h"
#include "usb_client.h"

#define CHECK_CASE(expr) do { if (!(expr)) { \
  esp_rom_printf("MICA FAIL %d state=%d error=%d frames=%u\n", __LINE__, int(recordings_state()), \
    int(recordings_error()), Mica::frames.load()); step=99; return; }} while (0)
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

// Injected after clocks_tick() so NVS writes and presentation use the frame task's real stack.
static std::atomic<int> checkBell;
static void reminderCheck() {
  PanelClient::frame();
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
  if (LabSerial::scenario() || HomeClient::scenario() || PanelClient::scenario() || otaScenario()) return;
  static int step=0;
  static uint32_t count=0;
  static bool mark=false;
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
  CHECK_CASE(now<90000 && checkBell>=0);
  CHECK_CASE(!Mica::storageError && recordings_error()==RecordingError::None);
  switch(step) {
    case 0:
      if (!idle || frames<5) break;
      CHECK_CASE(ESP.getFlashChipSize()==0x2000000 && ESP.getPsramSize()>=0x780000);
      {
        char digest[65]={};
        esp_rom_printf("MICA SIM checking image\n");
        CHECK_CASE(Mica::runningDigest(digest));
        esp_rom_printf("MICA IMAGE %s\n",digest);
      }
      if (recordings_count()) {
        CHECK_CASE(!strcmp(Mica::options().name,"Bosc"));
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
        auto *config=cJSON_Parse(R"({"name":"Bosc","lang":2,"utc":1800090000,"color":2,"face":0})");
        CHECK_CASE(config && Mica::applyConfig(config));
        cJSON_Delete(config);
      }
      CHECK_CASE(syntheticPin(false));
      checkBell=1;
      ++step;
      break;
    case 1:
      if (checkBell!=2) break;
      CHECK_CASE(recordings_start(1));
      ++step;
      break;
    case 2:
      if (!recording) break;
      if (!mark && recordings_position()>=4800) { recordings_mark(); mark=true; }
      if (recordings_position()>=36000) { recordings_stop(); ++step; }
      break;
    case 3:
      if (!idle) break;
      CHECK_CASE(recordings_count()==1 && recordings_marks()==1);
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
      CHECK_CASE(recordings_start(2));
      step=30;
      break;
    case 30:
      if (recording && recordings_position()>=60000) {
        esp_rom_printf("MICA SIM cut power during recording\n");
        ++step;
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
