#pragma once
// Only part of the virtual image. The frame task consumes synthetic
// button edges and wake reasons. Credential and NVS writes are real.
extern uint8_t simulatedPwr,simulatedWake;
static bool syntheticPin(bool);
namespace ScreenLab {
using namespace Mica::Screen;
static std::atomic<unsigned> step;
static bool scenario(){
  static const bool test=[](){
    char name[8];
    return mu_part && esp_partition_read(mu_part,0,name,8)==ESP_OK && !memcmp(name,"SLEEPTST",8);
  }();
  if(!test)return false;
  if(!step && Mica::frames>12 && recordings_state()==RecordingState::Idle){
    if(gate.enabled())step=10;
    else if(syntheticPin(false))step=1;
    else esp_rom_printf("MICA FAIL initial PIN\n");
  }
  if(step==7){
    Preferences saved;
    if(saved.begin("halowatch",true)){
      const bool ok=saved.getUChar("lockMinutes",0)==5 && !saved.getUChar("raise",1);
      saved.end();
      if(ok){step=8;esp_rom_printf("MICA SLEEP button, raise, grace and NVS OK\n");}
    }
  }
  return true;
}
#define SCREEN_CHECK(x) do{if(!(x)){esp_rom_printf("MICA FAIL sleep step=%u line=%d mode=%u\n",step.load(),__LINE__,unsigned(pw_mode));step=99;return true;}}while(0)
static bool frame(){
  if(!step)return false;
  static uint32_t mark;
  static int64_t deadline;
  const auto now=millis();
  switch(step){
    case 1:{
      SCREEN_CHECK(!dp_locked && !lockMinutes && raiseToWake && gate.enabled());
      auto options=Mica::options();options.aod=false;options.economy=false;options.idle=1;
      Mica::change(options);
      lockMinutes=5;
      simulatedBootLevel=0;simulatedPwr=HALO_PWR_DOWN;
      mark=now;step=2;break;
    }
    case 2:
      SCREEN_CHECK(!PowerMenu::visible && !dp_locked);
      if(now-mark>=1500){simulatedPwr=HALO_PWR_LONG;step=3;}
      break;
    case 3:
      SCREEN_CHECK(PowerMenu::visible && !dp_locked && !ui.dnd);
      simulatedBootLevel=1;simulatedPwr=HALO_PWR_UP;
      simulatedContact(233,372);
      mark=now;step=4;break;
    case 4:
      if(now-mark<110)break;
      simulatedContact(-1,-1);
      if(PowerMenu::visible)break;
      pw_active_us=esp_timer_get_time()-16000000;
      step=5;break;
    case 5:
      if(pw_mode!=PW_DARK)break;
      deadline=pw_lock.at;
      SCREEN_CHECK(!dp_locked && deadline>esp_timer_get_time()+290000000);
      simulatedWake=HALO_WAKE_RAISE;
      step=6;break;
    case 6:
      SCREEN_CHECK(pw_mode==PW_ACTIVE && pw_lock.at==deadline && !Mica::locked);
      SCREEN_CHECK(uxTaskGetStackHighWaterMark(nullptr)>2048);
      esp_rom_printf("MICA SLEEP first wake stack=%u\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)));
      raiseToWake=false;
      step=7;break;
    case 10:
      SCREEN_CHECK(dp_locked && Mica::locked && Privacy::mode==Privacy::Unlock &&
          !pw_lock.at && lockMinutes==5 && !raiseToWake && halo_touch_is_on());
      esp_rom_printf("MICA SLEEP boot pad stack=%u\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)));
      pw_cmd_sleep=true;step=11;break;
    case 11:
      if(pw_mode!=PW_DARK)break;
      esp_rom_printf("MICA SLEEP after dim stack=%u\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)));
      simulatedWake=HALO_WAKE_RAISE;step=12;break;
    case 12:
      SCREEN_CHECK(pw_mode==PW_DARK && dp_locked);
      simulatedWake=HALO_WAKE_BOOT;step=13;break;
    case 13:
      SCREEN_CHECK(dp_locked && pw_mode==PW_ACTIVE && Privacy::mode==Privacy::Unlock && halo_touch_is_on());
      SCREEN_CHECK(uxTaskGetStackHighWaterMark(nullptr)>2048);
      esp_rom_printf("MICA SLEEP locked reboot, saved preferences and one BOOT OK, stack=%u\n",
                     unsigned(uxTaskGetStackHighWaterMark(nullptr)));
      step=14;break;
  }
  return true;
}
#undef SCREEN_CHECK
}
