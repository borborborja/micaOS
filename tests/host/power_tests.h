#pragma once
// The physical sleep interrupt consumes the GPIO click. Test the interrupt
// path separately from a normal, debounced click while the CPU is running.
static void pressBootOnce(){
  hostBootHeld=hostBoot=true;tick(4);
  hostBootHeld=false;tick(45);
}
static void holdBoth(){
  const bool quiet=ui.dnd;
  hostBoot=hostBootHeld=true;tick(4);
  hostSide=HALO_PWR_DOWN;tick(84);
  assert(!PowerMenu::visible && !bootKey.active && ui.dnd==quiet);
  hostSide=HALO_PWR_LONG;tick(8);
  hostBootHeld=false;
  hostSide=HALO_PWR_UP;tick(30);
  assert(ui.dnd==quiet && !bootKey.active);
}
static void lockTests(void (*sequence)()){
  using namespace Mica::Screen;
  assert(!lockMinutes && !dp_locked && gate.enabled());
  const auto before=Mica::options();
  const auto language=watch_language();
  auto configure=[](unsigned choice){
    gesture("tap","233 211",10);
    assert(Privacy::mode==Privacy::Delay);
    char at[32];snprintf(at,sizeof(at),"%u %u",149+168*(choice%2),148+75*(choice/2));
    gesture("tap",at,12);
    assert(Privacy::mode==Privacy::Intro && lockMinutes==delays[choice]);
    settings_save_poll();
  };
  for(unsigned i=1;i<sizeof(delays);i++){
    configure(i);
    assert(Preferences::lockMinutes==delays[i] && !delaySaveFailed);
  }
  Preferences::failLockMinutes=true;
  configure(2);
  assert(delaySaveFailed && Preferences::lockMinutes==30);
  Preferences::failLockMinutes=false;
  hostms+=2110;settings_save_poll();
  assert(!delaySaveFailed && Preferences::lockMinutes==10);
  lockMinutes=0;settings_load();assert(lockMinutes==10);
  Preferences::lockMinutes=17;settings_load();assert(!lockMinutes);
  configure(2);
  for(int i=0;i<4;i++){
    watch_set_language(WatchLanguage(i));
    tick(2);
    char name[44];
    snprintf(name,sizeof(name),"delay-setting-%s",watch_language_code());captureScreen(name,draw);
    gesture("tap","233 211",10);
    snprintf(name,sizeof(name),"delay-options-%s",watch_language_code());captureScreen(name,draw);
    gesture("tap","233 384",10);
    assert(lockMinutes==10 && Privacy::mode==Privacy::Intro);
  }
  watch_set_language(language);
  configure(1);
  auto dark=before;dark.aod=false;dark.idle=1;dark.economy=false;
  Mica::change(dark);
  tick(960);
  assert(!panelLit && pw_mode==PW_DARK && !dp_locked && !Mica::locked && pw_lock.at);
  const auto end=pw_lock.at;
  assert(end-esp_timer_get_time()>298000000 && hostWakeDelay>0 && hostWakeDelay<=300000);
  for(uint8_t w:{HALO_WAKE_MOTION,HALO_WAKE_TOUCH,HALO_WAKE_TIMER}){
    hostms+=60000;hostWake=w;tick(3);
    assert(pw_mode==PW_DARK && !dp_locked && pw_lock.at==end && !panelLit);
  }
  hostms=uint32_t(end/1000)-18;hostWake=HALO_WAKE_BOOT;tick(1);
  assert(!dp_locked && panelLit && halo_touch_is_on() && pw_mode==PW_ACTIVE && !pw_lock.at);
  tick(957);assert(!panelLit && pw_lock.at>end);
  // The cut-off is strict, including first wake after real light sleep.
  hostms=uint32_t(pw_lock.at/1000)-17;hostWake=HALO_WAKE_BOOT;tick(1);
  assert(panelLit && dp_locked && Mica::locked && Privacy::overlay && Privacy::mode==Privacy::Unlock);
  assert(halo_touch_is_on() && dp_lock.target==0);
  tick(36);
  captureScreen("wake-pin",draw);
  gesture("tap","134 147",14);
  assert(Privacy::size==1);
  pressBootOnce();assert(!panelLit && dp_locked && !Privacy::size);
  hostWake=HALO_WAKE_BOOT;tick(38);
  assert(Privacy::mode==Privacy::Unlock && !Privacy::size && dp_locked);
  holdBoth();
  assert(PowerMenu::visible && dp_locked && Mica::locked);
  captureScreen("power-locked",draw);
  gesture("tap","323 286",15);
  assert(PowerMenu::visible && !offRequested && dp_locked);
  gesture("tap","233 372",15);
  assert(!PowerMenu::visible && dp_locked && Privacy::mode==Privacy::Unlock);
  sequence();
  assert(!dp_locked && !Mica::locked && !pw_lock.at);
  pressBootOnce();
  assert(dp_locked && !panelLit && !pw_lock.at);
  pressBootOnce();
  assert(dp_locked && panelLit && Privacy::mode==Privacy::Unlock);
  sequence();
  auto ambient=dark;ambient.aod=true;ambient.dark=1;
  Mica::change(ambient);tick(962);
  assert(pw_mode==PW_AOD && !dp_locked && pw_lock.at);
  const auto due=pw_lock.at;
  hostWake=HALO_WAKE_MOTION;tick(3);
  assert(pw_mode==PW_AOD && !dp_locked && pw_lock.at==due);
  hostWake=HALO_WAKE_RAISE;tick(3);
  assert(pw_mode==PW_ACTIVE && !dp_locked && pw_lock.at==due);
  tick(971);assert(pw_mode==PW_AOD && pw_lock.at==due);
  hostms+=61000;hostWake=HALO_WAKE_TIMER;tick(2);
  assert(pw_mode==PW_DARK && !dp_locked && pw_lock.at==due && hostWakeDelay<=240000);
  hostms=uint32_t(due/1000);hostWake=HALO_WAKE_TIMER;tick(3);
  assert(dp_locked && Mica::locked && !panelLit && !pw_lock.at);
  hostWake=HALO_WAKE_RAISE;tick(35);
  assert(panelLit && dp_locked && Privacy::mode==Privacy::Intro && !halo_touch_is_on());
  captureScreen("raise-locked",draw);
  pressBootOnce();
  assert(dp_locked && Privacy::mode==Privacy::Unlock);
  sequence();assert(!dp_locked && halo_nav_on_face());
  // A manual lock always wins, even with a long delay configured.
  hostSide=HALO_PWR_CLICK;tick(40);
  assert(dp_locked && Privacy::mode==Privacy::Intro);
  pressBootOnce();
  assert(Privacy::mode==Privacy::Unlock && dp_locked);
  sequence();assert(!dp_locked);
  Mica::change(before);
  halo_nav_face_open(Privacy::SETTINGS,HALO_FX_FADE,CX,370,240,64);
  tick(65);
  configure(0);
  puts("Screen · persisted delays, AOD, dark standby, boundary, manual lock and BOOT PIN OK");
}

static void dragPower(int end){
  for(int x=120;x<=end;x+=10){
    samplesIn=1;
    touchHistory[0]={int16_t(x),184,halo_us()+17000};
    tick(2);
  }
  samplesIn=0;
  tick(10);
}
static void powerTests(){
  assert(halo_nav_on_face() && !dp_locked && !Mica::Screen::gate.enabled());
  hostSide=HALO_PWR_CLICK;tick(55);
  assert(dp_locked && Mica::locked);
  pressBootOnce();
  assert(panelLit && !dp_locked && !Mica::locked && halo_touch_is_on());
  // The PMU can report both edges on one quick click.
  hostSide=HALO_PWR_DOWN|HALO_PWR_UP|HALO_PWR_CLICK;tick(44);
  assert(dp_locked && !powerChord.held);
  pressBootOnce();
  assert(!dp_locked);
  hostSide=HALO_PWR_DOWN;tick(3);hostBoot=hostBootHeld=true;tick(12);
  hostSide=HALO_PWR_UP|HALO_PWR_CLICK;hostBootHeld=false;tick(86);
  assert(!PowerMenu::visible && !dp_locked && pw_mode==PW_ACTIVE);
  Mica::otaPending=true;
  holdBoth();assert(!PowerMenu::visible && !Mica::closing);
  Mica::otaPending=false;
  holdBoth();
  assert(PowerMenu::visible && !Mica::closing);
  captureScreen("power-menu",draw);
  gesture("tap","339 184");
  dragPower(250);
  assert(PowerMenu::visible && !offRequested && !Mica::closing);
  gesture("tap","233 372");
  assert(!PowerMenu::visible && halo_nav_on_face());
  gesture("swipe","down");
  assert(Panels::page==Panels::Quick);
  captureScreen("quick-power",draw);
  gesture("tap","344 97");
  assert(PowerMenu::visible);
  gesture("tap","323 286");
  assert(!PowerMenu::visible && !dp_locked && !Mica::closing && !halo_nav_on_face());
  gesture("swipe","up edge");
  assert(halo_nav_on_face());
  holdBoth();gesture("tap","143 286");
  assert(dp_locked && !panelLit && !PowerMenu::visible);
  hostWake=HALO_WAKE_BOOT;tick(55);
  assert(panelLit && !dp_locked && !Mica::locked);
  holdBoth();tick(978);
  assert(!PowerMenu::visible && !Mica::closing);
  hostWake=HALO_WAKE_BOOT;tick(55);
  assert(!dp_locked && halo_nav_on_face());
  puts("Power · BOOT unlock, two-button menu, quick settings, Bluetooth and slide cancellation OK");
}
