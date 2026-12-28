// The panel retains its last image during light sleep. Each ambient face
// moves by a few pixels each minute. The minutes, daily alarm and countdown
// share the wake timer. USB and active audio/radios keep the CPU awake.
#include <sys/time.h>

#define PW_IDLE_S 15
#define PW_AOD_BRIGHT 40   // the panel in Always On (of 255); the text is dimmed too
#define PW_TIME 0xB8B2A8   // Always On: the clock — a dim warm white
#define PW_DATE 0x6A6B70   // the date — a dim cool gray, as the face's

enum { PW_ACTIVE, PW_FADING, PW_AOD, PW_DARK, PW_RECORD };
static Layer recordingSleep;
static int pw_mode = PW_ACTIVE;
static bool pw_to_aod;        // where the fade goes: Always On or dark
static float pw_k;            // Always On brightness ramp, 0..1
static int64_t pw_active_us;  // the last touch or motion
static uint32_t pw_motion;
static bool pw_held;          // halo_stay_awake held for audio
static volatile bool pw_cmd_sleep, pw_cmd_wake;
static int64_t pw_dimmed;

static uint32_t pw_ms_to_minute() {  // until the next minute, +30 ms to be sure it has turned
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return 60000 - (uint32_t)((tv.tv_sec % 60) * 1000 + tv.tv_usec / 1000) + 30;
}

static void pw_protect() {
  // Also forget a half-entered PIN during enrolment, before it is active.
  Privacy::reset();
  if (Mica::Screen::gate.enabled()) dp_lock_set(true);
}
static void pw_fade(bool to_aod) {
  pw_protect();
  pw_mode = PW_FADING, pw_to_aod = pw_keep_lit = to_aod, dp_power.target = 0;
}

static void pw_wake(uint8_t w) {  // the screen where it was, at full brightness, at once
  static const char *const NAMES[] = {"", "touch", "BOOT", "motion", "timer"};
  LOG("power: woke by %s\n", NAMES[w]);
  if ((pw_mode==PW_DARK || pw_mode==PW_AOD) && !dp_locked && w!=HALO_WAKE_TIMER && !ringing) { morningWake=true; fc_check=true; }
  halo_resume();
  if(!dp_locked)halo_touch_on(true);
  pw_mode = PW_ACTIVE, pw_bright = -1, pw_keep_lit = false, pw_active_us = esp_timer_get_time();
  face_still(false);
  if (!halo_display_is_on()) halo_display_on(true);
  halo_spring_set(dp_power, 1);
  halo_damage_all();
}

// Every frame, first (before the face: Always On wants its digits without rolling)
static int shortcutTarget=-1;
static constexpr int showApps=EB_ID+1;
static constexpr int showLamp=showApps+1;
static int app_target(const char *id){
  const int slot=Studio::findApp(id);
  if(slot>=0)return FIRST_MINI+slot;
  if(!strcmp(id,ButtonSettings::calendarId))return ENTRY_CALENDAR;
  return !strcmp(id,ButtonSettings::lampId)?showLamp:-1;
}
static Mica::Buttons::Recognizer bootKey;
static const char *quietMessage;
static char shortcutApp[13];
static void cancel_keys(){
  bootKey.reset();
  bootVoice=BootVoice::Off;
  shortcutTarget=-1;
  shortcutApp[0]=0;
}
static uint32_t quietUntil;
static Layer quietLayer;
static uint32_t shortcutDeadline;
static void shortcut(int entry) {
  cancel_keys();
  shortcutTarget=entry;
  shortcutDeadline=halo_ms()+1900;
  if (!halo_nav_on_face() && !halo_nav_at_home()) {
    halo_nav_to_face(true);
    halo_nav_back();
  }
}
static void shortcut_tick() {
  if (shortcutTarget<0) return;
  if (pw_mode!=PW_ACTIVE || dp_locked || ringing || Mica::due(halo_ms(),shortcutDeadline)) {cancel_keys();return;}
  if (!halo_nav_on_face() && !halo_nav_at_home())return;
  if (shortcutApp[0]) {
    shortcutTarget=app_target(shortcutApp);
    if(shortcutTarget<0){cancel_keys();return;}
    shortcutApp[0]=0;
  }
  // Settings has child screens. They need the menu's navigation stack,
  // since a face overlay only displays one screen.
  if(shortcutTarget==ENTRY_SETTINGS && halo_nav_on_face()){
    halo_nav_to_face(false);
    return;
  }
  if (shortcutTarget==showApps)halo_nav_to_face(false);
  else if (halo_nav_on_face()) launch_from_face(shortcutTarget);
  else open_req=shortcutTarget;
  shortcutTarget=-1;
}
static void side_button() {
  static uint32_t first;
  static bool waiting;
  const auto event=halo_pwr_event();
  if(event)cancel_keys();
  const auto ms=halo_ms();
  if (event & HALO_PWR_LONG) {
    waiting=false;
    if (dp_locked) {
      pw_wake(HALO_WAKE_BOOT);
      if (Mica::Screen::gate.enabled()) Privacy::prompt();
      else dp_lock_set(false);
    }
    else if (recordings_state()==RecordingState::Recording) {
      pw_protect();
      pw_mode=PW_RECORD;
      pw_bright=PW_AOD_BRIGHT;
      halo_damage_all();
    } else dp_lock_set(true);
    return;
  }
  if (dp_locked) {
    if (event & HALO_PWR_CLICK) {
      // The physical stop action is always available. Access to the
      // recording, its title and playback still requires unlocking.
      if (rec_capturing(recordings_state())) recordings_stop();
      Privacy::reset();
    }
    waiting=false; return;
  }
  if (event & HALO_PWR_CLICK) {
    pw_active_us=esp_timer_get_time();
    if (rec_capturing(recordings_state())) {
      recordings_stop();
      if (pw_mode!=PW_ACTIVE) pw_wake(HALO_WAKE_BOOT);
      waiting=false;
      return;
    }
    if (pw_mode!=PW_ACTIVE) { pw_wake(HALO_WAKE_BOOT); waiting=false; return; }
    if (recShown) {
      waiting=false;
      if (recordings_state()==RecordingState::Idle && recordings_start(rec_kind)) rec_selected=0;
      else if (recordings_state()==RecordingState::Playing) recordings_stop();
      return;
    }
    if (waiting && ms-first<=420) { waiting=false; shortcut(ENTRY_RECORDER); return; }
    first=ms;
    waiting=true;
  }
  if (waiting && ms-first>420) { waiting=false; dp_lock_set(true); }
}

static void key_message(const char *text) {
  quietMessage=text;
  quietUntil=halo_ms()+2000;
}
static void voice_shortcut(bool hold) {
  if(recorder_busy()){
    key_message(tr({"Finish the note first","Termina la nota","Acaba la nota primer","Termina la nota"}));
    return;
  }
  shortcut(ENTRY_OPENCLAW);
  bootVoice=hold ? BootVoice::Hold : BootVoice::Tap;
  voiceDeadline=shortcutDeadline;
}
static void talk_from_face(){voice_shortcut(false);}
static void run_key(unsigned index,bool physical=true) {
  namespace B=Mica::Buttons;
  pw_active_us=esp_timer_get_time();
  const auto action=ui.action(index);
  switch(action) {
    case B::Voice:
      voice_shortcut(physical && index==2);
      return;
    case B::Menu:shortcut(showApps);return;
    case B::Face:
      HomePages::clockOnly();
      ui.face=Studio::nextFace(ui.face,1);
      Mica::change(ui);
      if(!halo_nav_on_face()) {halo_nav_to_face(true);halo_nav_back();}
      halo_damage_all();return;
    case B::Quiet:
      ui.dnd=!ui.dnd;
      Mica::change(ui);
      key_message(ui.dnd ? tr({"Do not disturb","No molestar","No molestis","Non disturbare"}) :
         tr({"Alerts on","Avisos activos","Avisos activats","Avvisi attivi"}));
      return;
    case B::Economy:
      ui.economy=!ui.economy;
      Mica::change(ui);
      key_message(ui.economy ? tr({"Battery saver","Ahorro","Estalvi","Risparmio"}) :
           tr({"Saver off","Ahorro desactivado","Estalvi desactivat","Risparmio disattivato"}));
      return;
    case B::None:return;
    case B::App:{
      const int slot=app_target(ui.targets[index]);
      if (slot<0) {key_message(tr({"App missing","Falta la app","Falta l’app","App mancante"}));return;}
      shortcut(slot);
      memcpy(shortcutApp,ui.targets[index],sizeof(shortcutApp));
      return;
    }
    default:shortcut(ButtonSettings::entries[action]);
  }
}
static bool boot_action() {
  const bool click=halo_boot_click(),down=!digitalRead(0);
  const auto now=halo_ms();
  if (ringing || dp_locked || pw_mode!=PW_ACTIVE || pw_cmd_sleep) {
    cancel_keys();
    if (click && ringing) {bell_dismiss();return false;}
    return click;
  }
  if (click || bootKey.active)pw_active_us=esp_timer_get_time();
  if (bootVoice!=BootVoice::Off && (Mica::due(now,voiceDeadline) || (bootVoice==BootVoice::Hold && !down)))
    bootVoice=BootVoice::Off;
  if (pressBoot && (!pressing || (bootLatched ? click : !down))) {
    if(pressing)assistant_hold(false);
    pressBoot=bootLatched=false;
    bootKey.reset();
    return false;
  }
  if (Privacy::waiting || Mica::approval.view().token || Mica::Wake::shared.pending() ||
      Mica::otaPending || Studio::busy() || voiceWifi.active() || assistantSettings || answerView.active()) {
    cancel_keys();
    return false;
  }
  if (assistantShown && (assistant_mobile() || (ptMode && WatchClaw::active()))) {
    bootKey.reset();
    if (click && !pressing) {assistant_hold(true);pressBoot=pressing;bootLatched=false;}
    return false;
  }
  if (claw_active() || webShown) {
    bootKey.reset();
    if (click) {claw_stop();if (webShown)halo_nav_back();}
    return click;
  }
  using G=Mica::Buttons::Gesture;
  switch(bootKey.update(now,click,down)){
    case G::Single:return true;
    case G::Double:run_key(0);break;
    case G::Triple:run_key(1);break;
    case G::Long:run_key(2);break;
    default:break;
  }
  return false;
}
static void quiet_label() {
  if (!quietUntil || !quietLayer.begin({})) return;
  if (Mica::due(halo_ms(),quietUntil)) quietUntil=0;
  else {
    quietLayer.pill(CX,CX,388,90,0x263230);
    quietLayer.label(t24,quietMessage,CX,CX,tint(),1,345);
  }
  quietLayer.finish();
}
namespace Focus {static uint32_t wakeIn(uint32_t limit);}
static uint32_t next_wake(bool aod) {
  const uint32_t minute = aod || ui.daily ? pw_ms_to_minute() : 300000;
  const auto stamp=time(nullptr);
  return Mica::Wake::shared.wakeIn(stamp,Mica::reminders.wakeIn(stamp,chronoWatch.wakeIn(uptime_ms(),Focus::wakeIn(minute))));
}

static void notice_tick(bool canShow) {
  const auto current=canShow ? Mica::card(0,false) : Mica::Card{};
  if (notice.serial && (current.serial!=notice.serial || current.call!=notice.call ||
        millis()-notice.received>=(notice.call?14000u:7000u))) {
    notice={};
    halo_damage_all();
  }
  if (!current.serial || int32_t(current.serial-lastNotice)<=0) return;
  lastNotice=current.serial;
  if (millis()-current.received>=2200) return;
  if (pw_mode!=PW_ACTIVE) pw_wake(HALO_WAKE_TIMER);
  pw_active_us=esp_timer_get_time();
  notice=current;
  noticeShownAt=halo_ms();
  sprite.react(current.call ? Mica::Spark : Mica::Curious,halo_ms(),2700);
  halo_damage_all();
}
static void power_tick(float dt) {
  const int pw_idle_s = ui.economy ? 10 : Mica::idleTimes[ui.idle];
  const bool pw_aod_on = ui.aod && !ui.economy && halo_clock_valid();
  const HaloFinger &f = halo_finger;
  const int64_t now = esp_timer_get_time();
  // With the screen-off preference, walking must neither reset the idle
  // timeout nor wake the panel on every step. BOOT remains a wake source.
  const bool moved = ui.aod && halo_motion_count() != pw_motion;
  const bool in_call = claw_active();
  const bool previouslyLocked=dp_locked;
  side_button();
  const bool capture=recordings_state()==RecordingState::Recording;
  const bool in_recorder = recorder_busy();
  const auto radio=Mica::radio.load();
  if (f.down || Privacy::waiting || (!dp_locked && (Studio::busy() || Mica::Wake::shared.pending())) || (moved && !capture) || (in_recorder && !capture) || in_call || ringing || (practice && !training.finished()) || radio==Mica::Radio::Nearby || radio==Mica::Radio::Home || radio==Mica::Radio::Portal || radio==Mica::Radio::Update || Mica::otaPending)
    pw_active_us = now;
  pw_motion = halo_motion_count();
  const bool keep_awake = pl_playing || in_call || in_recorder || ringing || VoiceBackup::running() ||
      radio!=Mica::Radio::Off || Mica::Connections::associated || Mica::otaPending;
  if (keep_awake != pw_held) pw_held = keep_awake, halo_stay_awake(pw_held);
  notice_tick((ui.aod || pw_mode==PW_ACTIVE) && radio==Mica::Radio::Phone && !dp_locked && !ui.dnd && !ringing && !in_call &&
              !in_recorder && halo_nav_on_face());
  if (notice.serial) pw_active_us=now;
  uint8_t w = halo_woke();
  const bool explicitWake=pw_cmd_wake;
  if (pw_cmd_wake) pw_cmd_wake = false, w = w ? w : (pw_mode == PW_AOD || pw_mode == PW_DARK) ? HALO_WAKE_TOUCH : 0;
  const bool boot = boot_action();
  if (ringing && pw_mode!=PW_ACTIVE) pw_wake(HALO_WAKE_TIMER);
  if (boot || pw_cmd_sleep) {
    claw_stop();
    if (radio==Mica::Radio::Nearby) Nearby::act(Nearby::Close);
    practice=false;
  }
  switch (pw_mode) {
    case PW_ACTIVE:
      if (capture && (boot || pw_cmd_sleep || (pw_idle_s && now-pw_active_us>pw_idle_s*1000000ll))) {
        pw_protect();
        pw_mode=PW_RECORD;
        pw_bright=PW_AOD_BRIGHT;
        halo_damage_all();
      } else if (boot || (!ui.aod && !previouslyLocked && dp_locked && !ringing)) pw_fade(false);
      else if (pw_cmd_sleep || (pw_idle_s && now - pw_active_us > pw_idle_s * 1000000ll)) pw_fade(pw_aod_on);
      break;
    case PW_FADING:
      if(!pw_aod_on)pw_to_aod=pw_keep_lit=false;
      // Touched while fading out — the screen stays; picked up too, but only on the way to Always On (BOOT, pressed
      // in a hand, moves the board as well — the dark fade is not cancelled by that)
      if ((f.down && (ui.aod || !dp_locked)) || boot || (pw_to_aod && moved)) {
        pw_mode = PW_ACTIVE, pw_keep_lit = false, dp_power.target = 1, pw_active_us = now;
      } else if (dp_power.x < 0.01f) {
        if (pw_to_aod) {
          pw_mode = PW_AOD, pw_k = 0, pw_bright = 0;
          pw_dimmed=now;
          face_still(true);
          halo_damage_all();
        } else {
          pw_mode = PW_DARK;  // display.h has turned the panel off at zero
          if(!ui.aod)halo_touch_on(false);
          halo_sleep(next_wake(false));
        }
      }
      break;
    case PW_RECORD:
      if (!capture || boot || f.pressed) {
        if (f.pressed) halo_finger_claim(&recordingSleep);
        pw_wake(HALO_WAKE_TOUCH);
      }
      break;
    case PW_AOD:
      if (!pw_aod_on || (ui.dark && now-pw_dimmed>=int64_t(Mica::darkTimes[ui.dark])*1000000 && (!w || w==HALO_WAKE_TIMER))) {
        pw_mode=PW_DARK;
        pw_keep_lit=false;
        pw_bright=0;
        halo_display_on(false);
        if(!ui.aod)halo_touch_on(false);
        halo_sleep(next_wake(false));
      } else if (w && w != HALO_WAKE_TIMER) {
        pw_wake(w);
      } else {
        if (w == HALO_WAKE_TIMER) fc_check = true;  // a new minute: face_tick sets the digits
        if (pw_k < 1) {  // Always On comes up in 0.4 s, then sleep until the next minute
          pw_k = fminf(1, pw_k + dt / 0.4f), pw_bright = (int)lroundf(PW_AOD_BRIGHT * pw_k);
        } else if (!halo_asleep()) {
          halo_sleep(next_wake(true));
        }
      }
      break;
    case PW_DARK:
      if (!ui.aod && !explicitWake && (w==HALO_WAKE_MOTION || w==HALO_WAKE_TOUCH))
        halo_sleep(next_wake(false));
      else if (w==HALO_WAKE_TIMER && !ringing) halo_sleep(next_wake(false));
      else if (w) pw_wake(w);
      break;
  }
  shortcut_tick();
  pw_cmd_sleep = false;  // sent while already asleep — it must not put the board back to sleep right after it wakes
}

static void recording_sleep_layout() {
  if (!recordingSleep.begin({})) return;
  const uint32_t seconds=recordings_position()/WATCH_AUDIO_RATE;
  const bool paused=recordings_paused();
  const float a=((paused?halo_ms()/30000:seconds/30)%8)*HALO_PI/4;
  const float x=CX+cosf(a)*31,y=CX+sinf(a)*31;
  char stamp[16];
  snprintf(stamp,sizeof(stamp),"%02lu:%02lu",(unsigned long)seconds/60,(unsigned long)seconds%60);
  const float pulse=sinf((seconds%4)*HALO_PI/2);
  if (paused) {
    recordingSleep.pill(x-5,y-29,6,20,REC_PAUSED);
    recordingSleep.pill(x+5,y-29,6,20,REC_PAUSED);
  } else recordingSleep.disc(x,y-29,9+pulse*2,0xF04C53);
  recordingSleep.label(t20,stamp,x,y+12,PW_DATE);
  recordingSleep.finish();
}
static Layer ambientLayer;
static void power_layout() {
  static const int8_t sx[8]={0,5,7,5,0,-5,-7,-5}, sy[8]={-7,-5,0,5,7,5,0,-5};
  static int minute=-1,previousFace=-1;
  if (minute!=fc_min || previousFace!=ui.face) {
    halo_damage_all();
    minute=fc_min;
    previousFace=ui.face;
  }
  const int i=fc_min>=0 ? fc_min&7 : 0;
  const HaloView v{float(sx[i]),float(sy[i])};
  auto &l=ambientLayer;
  extraView=v;
  extraFace=ui.face;
  if (!l.begin(v)) return;
  if (Design::layout(v,true)) {
    l.finish();
    return;
  }
  if (ui.face>=8) {
    HomePages::builtIn(l,true);
  } else if (ui.face>=4) {
    l.label(n48,faceTime,CX,233,PW_TIME,1.43f,298);
  } else if (ui.face==0) {
    l.label(t24,dateText,CX,128,PW_DATE);
    l.label(n48,faceTime,CX,207,PW_TIME,1.58f,300);
    l.pill(CX,310,112,68,0x608779);
    l.pill(CX,310,106,62,0x000000);
    l.pill(CX-21,311,16,5,0x729688);
    l.pill(CX+21,311,16,5,0x729688);
    l.arc(CX+10,275,11,4,4.76f,6.12f,0x608779);
    l.label(t20,"Z",CX+68,279,PW_DATE,.8f);
    l.label(t20,"z",CX+56,291,PW_DATE,.8f);
  } else if (ui.face==1) {
    halo_roll_layout(clockArt->date,CX,FACE_DATE_Y,PW_DATE,1,&halo_black,v);
    halo_roll_layout(clockArt->time,CX,FACE_TIME_Y,PW_TIME,1,&halo_black,v);
  } else if (ui.face==2) {
    for (int j=0;j<12;j++) {
      const auto a=j*HALO_PI/6;
      l.disc(CX+sinf(a)*128,211-cosf(a)*128,j%3?2.5f:4,j%3?PW_DATE:PW_TIME);
    }
    l.label(t20,dateText,CX,379,PW_DATE);
  } else {
    matrix_digits();
    l.label(t20,dateText,CX,317,PW_DATE);
  }
  l.finish();
}
static void power_draw() {
  Design::draw();
  ambientLayer.draw();
  if (extraFace==1) { halo_roll_draw(clockArt->date); halo_roll_draw(clockArt->time); }
  else draw_extras(true);
}

static void power_build() {  // after halo_begin: the motion sensor is on its I2C bus
  Mica::motionProbe(halo_motion_begin(150));
  pw_active_us = esp_timer_get_time();
  halo_command("sleep", [](const char *) { pw_cmd_sleep = true; });
  halo_command("wake", [](const char *) { pw_cmd_wake = true; });
  halo_command("usb", [](const char *a) { halo_sleep_on_usb(strcmp(a, "off") != 0); });
}
