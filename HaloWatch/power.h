// The panel retains its last image during light sleep. Each ambient face
// moves by a few pixels each minute. The minutes, daily alarm and countdown
// share the wake timer. USB and active audio/radios keep the CPU awake.
#include <sys/time.h>
#include "src/node.h"

#define PW_IDLE_S 15
#define PW_AOD_BRIGHT 40   // the panel in Always On (of 255); the text is dimmed too
#define PW_TIME 0xB8B2A8   // Always On: the clock — a dim warm white
#define PW_DATE 0x6A6B70   // the date — a dim cool gray, as the face's

enum { PW_ACTIVE, PW_FADING, PW_AOD, PW_DARK, PW_RECORD };
static Layer recordingSleep;
static int pw_mode = PW_ACTIVE;
static bool pw_to_aod;        // where the fade goes: Always On or dark
static float pw_k;            // Always On brightness ramp, 0..1
static int64_t pw_active_us;  // the last interaction
static bool pw_held;          // halo_stay_awake held for audio
static volatile bool pw_cmd_sleep, pw_cmd_wake;
static int64_t pw_coverUntil;
static int64_t pw_dimmed;
static Mica::Screen::LockTimer pw_lock;
namespace PowerMenu {
static bool requested,visible;
static void close();
}

static uint32_t pw_ms_to_minute() {  // until the next minute, +30 ms to be sure it has turned
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return 60000 - (uint32_t)((tv.tv_sec % 60) * 1000 + tv.tv_usec / 1000) + 30;
}

static void pw_protect(bool automatic=false) {
  // Also forget a half-entered PIN during enrolment, before it is active.
  Privacy::reset();
  if(Mica::Screen::gate.enabled() && !dp_locked){
    const uint8_t minutes=Mica::Screen::lockMinutes;
    if(automatic && minutes){
      pw_lock.start(esp_timer_get_time(),minutes);
      return;
    }
    dp_lock_set(true);
  }
  pw_lock.clear();
}
static void pw_fade(bool to_aod,bool automatic=false) {
  pw_protect(automatic);
  pw_mode = PW_FADING, pw_to_aod = pw_keep_lit = to_aod, dp_power.target = 0;
}

static void pw_wake(uint8_t w) {  // the screen where it was, at full brightness, at once
  static const char *const NAMES[] = {"", "touch", "BOOT", "motion", "timer", "raise"};
  LOG("power: woke by %s\n", NAMES[w]);
  if ((pw_mode==PW_DARK || pw_mode==PW_AOD) && !dp_locked && w!=HALO_WAKE_TIMER && !ringing) { morningWake=true; fc_check=true; }
  halo_resume();
  // Show the time at normal brightness. Looking never enters a code,
  // dismisses the lock or renews the grace period.
  if(w==HALO_WAKE_RAISE && dp_locked)dp_lock.target=0;
  if(w==HALO_WAKE_BOOT){
    pw_lock.clear();
    if(dp_locked){
      if(Mica::Screen::gate.enabled())Privacy::prompt();
      else dp_lock_set(false);
    }
  }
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
static bool wakeGuard;
static uint32_t wakeGuardAt;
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
// The PMU reports the start of PWR before it reports its long press.
// Reserve BOOT during that overlap so its 950 ms action never runs first.
// Drop a stale edge if a PMU read failed during a release.
struct PowerChord {
  bool held=false,combined=false;
  uint32_t since=0;
  bool poll(uint8_t event,bool boot,uint32_t now){
    if(held && now-since>3000)held=combined=false;
    if(event&HALO_PWR_DOWN){held=true;since=now;}
    if(boot && (held || (event&HALO_PWR_LONG)))combined=true;
    const bool consume=combined;
    if(combined && boot && (event&HALO_PWR_LONG))PowerMenu::requested=true;
    if(event&(HALO_PWR_CLICK|HALO_PWR_LONG|HALO_PWR_UP))held=combined=false;
    return consume;
  }
};
static PowerChord powerChord;
static void side_button(uint8_t event,bool reserved) {
  static uint32_t first;
  static bool waiting;
  if(reserved){waiting=false;cancel_keys();return;}
  if(event)cancel_keys();
  const auto ms=halo_ms();
  if (event & HALO_PWR_LONG) {
    waiting=false;
    if (dp_locked) pw_wake(HALO_WAKE_BOOT);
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
static void talk_from_face(){
  if(dp_locked || !halo_nav_on_face() || pw_mode!=PW_ACTIVE)return;
  if(recorder_busy()){
    key_message(tr({"Finish the note first","Termina la nota","Acaba la nota primer","Termina la nota"}));
    return;
  }
  // halo_nav_face_open runs enter/update synchronously. Take the live
  // touch after that first update, without waiting for the opening spring.
  bootVoice=BootVoice::Off;
  launch_from_face(ENTRY_OPENCLAW);
  if(!assistantShown || !halo_finger.down || halo_finger.owner!=&homeMicrophone)return;
  const auto n=Mica::Node::status();
  if(assistant_mobile() || (assistant_node(n) && n.chat)){
    MDiag::record(MDiag::Gesture,4);
    assistant_hold(true);
    tapMic=pressing && fabsf(halo_finger.x0-153)<=38;
  }else if(!n.profiles.viaPhone() && !assistant_node(n) && WatchClaw::paired() && !WatchClaw::active()){
    voiceWifi.review();
  }
}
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
         tr({"Notifications on","Notificaciones activas","Notificacions actives","Notifiche attive"}));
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
static bool boot_action(bool click,bool down) {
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
  if (assistantShown && (assistant_mobile() || (ptMode && WatchClaw::active()) ||
      (assistant_node(Mica::Node::status()) && Mica::Node::status().chat))) {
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
  const auto normal=Mica::Wake::shared.wakeIn(stamp,Mica::reminders.wakeIn(stamp,chronoWatch.wakeIn(uptime_ms(),Focus::wakeIn(minute))));
  return pw_lock.wakeIn(esp_timer_get_time(),normal);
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
  // Rebuilding the inbox after unlock must not wake the display again.
  if(current.android&Mica::Card::recovered)return;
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
  HaloCover::detector.enabled=CoverPanel::testing || Mica::Screen::coverToSleep;
  const auto cover=HaloCover::detector.take();
  const bool raise=Mica::Screen::raiseToWake && !ui.economy && Mica::Screen::sensorReady;
  if(!halo_wake_on_raise(raise) && raise){
    Mica::Screen::sensorReady=false;
    Mica::motionProbe(false);
  }
  const bool in_call = claw_active();
  const bool previouslyLocked=dp_locked;
  // Expire before a wake event or touch in the very same frame. Only
  // deliberate input starts a new session, never a timer or notification.
  if(dp_locked || !Mica::Screen::gate.enabled())pw_lock.clear();
  if(pw_lock.expired(now))pw_protect();
  else if(pw_mode==PW_ACTIVE && f.down)pw_lock.clear();
  uint8_t w = halo_woke();
  const bool explicitWake=pw_cmd_wake;
  if(pw_cmd_wake)pw_cmd_wake=false,w=w?w:(pw_mode==PW_AOD || pw_mode==PW_DARK)?HALO_WAKE_TOUCH:0;
  const auto event=halo_pwr_event();
  const auto side=uint8_t(event&(HALO_PWR_CLICK|HALO_PWR_LONG));
  const bool down=!digitalRead(0),click=halo_boot_click();
  const bool chord=powerChord.poll(event,down,halo_ms());
  const bool reserved=chord || PowerMenu::visible || PowerMenu::requested;
  if(PowerMenu::visible && !chord && (click || side))PowerMenu::close();
  if(chord || PowerMenu::requested || (reserved && (click || side)))pw_active_us=now;
  side_button(side,reserved);
  const bool capture=recordings_state()==RecordingState::Recording;
  const bool in_recorder = recorder_busy();
  const auto radio=Mica::radio.load();
  if (f.down || Privacy::waiting || (!dp_locked && (Studio::busy() || Mica::Wake::shared.pending())) || (in_recorder && !capture) || in_call || ringing || (practice && !training.finished()) || radio==Mica::Radio::Nearby || radio==Mica::Radio::Home || radio==Mica::Radio::Portal || radio==Mica::Radio::Update || radio==Mica::Radio::Catalogue || Mica::otaPending)
    pw_active_us = now;
  const bool keep_awake = pl_playing || in_call || in_recorder || ringing || VoiceBackup::running() ||
      radio!=Mica::Radio::Off || Mica::Connections::associated || Mica::otaPending;
  if (keep_awake != pw_held) pw_held = keep_awake, halo_stay_awake(pw_held);
  notice_tick((ui.aod || pw_mode==PW_ACTIVE) && radio==Mica::Radio::Phone && !dp_locked && !ui.dnd && !ringing && !in_call &&
              !in_recorder && halo_nav_on_face());
  if (notice.serial) pw_active_us=now;
  // Sleeping hardware swallows the GPIO edge and reports HALO_WAKE_BOOT.
  // While the CPU is running (including a fade) the click may arrive alone.
  if(wakeGuard && halo_ms()-wakeGuardAt>Mica::Buttons::Recognizer::gap)wakeGuard=false;
  if(wakeGuard && down)wakeGuardAt=halo_ms();
  const bool boot = !reserved && boot_action(click && !wakeGuard,down);
  const bool wakeBoot=!ringing && !reserved && (w==HALO_WAKE_BOOT ||
      (boot && (pw_mode!=PW_ACTIVE || (dp_locked && Privacy::mode!=Privacy::Unlock))));
  if(wakeBoot){
    cancel_keys();
    wakeGuard=true;
    wakeGuardAt=halo_ms();
    pw_wake(HALO_WAKE_BOOT);
    pw_cmd_sleep=false;
    return;
  }
  // A deliberate cover makes the panel completely dark, even with ambient
  // time enabled. Do not interrupt a recording, approval or in-progress call.
  if(cover!=HaloCover::Kind::None && pw_mode==PW_ACTIVE && !dp_locked &&
     !reserved && !ringing && !boot && !pw_cmd_sleep && !in_call && !in_recorder &&
     !Privacy::waiting && Privacy::mode==Privacy::Intro && !Mica::otaPending &&
     !Studio::busy() && !Mica::Node::reviewing() && !Mica::Wake::shared.pending() &&
     radio!=Mica::Radio::Update && radio!=Mica::Radio::Portal){
    MDiag::record(MDiag::Cover,int(cover));
    if(CoverPanel::testing){
      CoverPanel::detected=cover;
      pw_active_us=now;
    }else if(Mica::Screen::coverToSleep){
      pw_coverUntil=now+800000;
      cancel_keys();
      pw_fade(false,true);
      return;
    }
  }
  // Do not immediately wake on the last finger or on the wrist movement
  // caused by removing the palm. BOOT and alarms still work immediately.
  if(!explicitWake && (w==HALO_WAKE_TOUCH || w==HALO_WAKE_RAISE) &&
     (now<pw_coverUntil || HaloCover::detector.suppress()))w=HALO_WAKE_TIMER;
  if(w==HALO_WAKE_TOUCH && !explicitWake && ui.aod)pw_lock.clear();
  if(w==HALO_WAKE_MOTION || (w==HALO_WAKE_RAISE && !raise))w=HALO_WAKE_TIMER;
  if (ringing && pw_mode!=PW_ACTIVE) pw_wake(HALO_WAKE_TIMER);
  if (boot || pw_cmd_sleep) {
    claw_stop();
    if (radio==Mica::Radio::Nearby) Nearby::act(Nearby::Close);
    practice=false;
  }
  switch (pw_mode) {
    case PW_ACTIVE:
      if (capture && (boot || pw_cmd_sleep || (pw_idle_s && now-pw_active_us>pw_idle_s*1000000ll))) {
        pw_protect(!boot && !pw_cmd_sleep);
        pw_mode=PW_RECORD;
        pw_bright=PW_AOD_BRIGHT;
        halo_damage_all();
      } else if (boot || (!ui.aod && !previouslyLocked && dp_locked && !ringing)) pw_fade(false);
      else if (pw_cmd_sleep || (pw_idle_s && now - pw_active_us > pw_idle_s * 1000000ll)) pw_fade(pw_aod_on,!pw_cmd_sleep);
      break;
    case PW_FADING:
      if(!pw_aod_on)pw_to_aod=pw_keep_lit=false;
      // Walking or moving a hand to press BOOT never cancels the fade.
      if (now>=pw_coverUntil && f.down && (ui.aod || !dp_locked)) {
        if(f.down)pw_lock.clear();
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
      if (!capture || f.pressed) {
        if(f.pressed)pw_lock.clear();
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
      if (!ui.aod && !explicitWake && w==HALO_WAKE_TOUCH)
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
  Charge::layout(v,halo_battery(),true);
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
  Charge::layer.draw();
}

static void power_build() {  // after halo_begin: the motion sensor is on its I2C bus
  Mica::Screen::sensorReady=halo_motion_begin(150);
  Mica::motionProbe(Mica::Screen::sensorReady);
  pw_active_us = esp_timer_get_time();
  halo_command("sleep", [](const char *) { pw_cmd_sleep = true; });
  halo_command("wake", [](const char *) { pw_cmd_wake = true; });
  halo_command("usb", [](const char *a) { halo_sleep_on_usb(strcmp(a, "off") != 0); });
}
