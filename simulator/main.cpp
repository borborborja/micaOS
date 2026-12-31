// An opt-in in-browser test board. All state lives in a single WASM instance.
// It runs the watch's own UI and input handling with deterministic sensors.
#define MICA_SIM
#include "board.h"
#include "src/studio_store.h"
#define API(name) extern "C" __attribute__((export_name(#name)))

namespace Demo {
uint32_t elapsed,alertSerial,talkTime,markerFrames[16];
bool finger=false;
int16_t px,py;
VoiceClip library[12]{};
unsigned n=1,nextId=2,markerCount=0;
uint32_t speechStart=0;
uint8_t kind=0;
uint32_t startedAt=0;
#ifdef MICA_WEB
uint32_t level=0, seek=UINT32_MAX;
constexpr uint32_t maxFrames=30*60*24000;
uint32_t freeFrames(){
  uint32_t count=0;
  for(unsigned i=0;i<n;++i)count+=library[i].frames;
  if(recstate==RecordingState::Recording)count+=recordPosition;
  return n>=12 || count>=maxFrames ? 0u : maxFrames-count;
}
#endif
bool offer=false;
uint32_t token=0x5da10000;
int nextPage=-1;
char nickname[25]={};
uint32_t pixels[HALO_W*HALO_H];
}

uint32_t recordings_position(){return recordPosition;}
uint32_t recordings_mark_frame(unsigned ago){
  return ago<min(16u,Demo::markerCount)?Demo::markerFrames[(Demo::markerCount-1-ago)%16]:UINT32_MAX;
}
void recordings_seek(uint32_t frame){
  recordPosition=frame;
#ifdef MICA_WEB
  Demo::seek=frame;
#endif
}
uint32_t recordings_available(bool compact){
#ifdef MICA_WEB
  return Demo::freeFrames()/24000;
#else
  return compact?7370:158;
#endif
}
uint32_t recordings_levels(){
  if(recordings_paused())return 0;
#ifdef MICA_WEB
  return Demo::level*65537u;
#else
  unsigned a=10+hostms/43;
  return (uint32_t(198+14500*(sinf(a*2.7f)+1))<<16)|uint32_t(1200+15000*(cosf(a*.83f)+1));
#endif
}
unsigned recordings_count(){return Demo::n;}
VoiceClip recordings_clip(unsigned index){return index<Demo::n?Demo::library[index]:VoiceClip{};}
bool recordings_start(uint8_t kind){
  if (recstate!=RecordingState::Idle || Demo::n==12 || kind>=REC_TYPES || dp_locked) return false;
#ifdef MICA_WEB
  if(!recShown || Demo::freeFrames()<24000)return false;
  recstate=RecordingState::Starting;
  Demo::level=0;
#else
  recstate=RecordingState::Recording;
#endif
  recordPaused=false;Demo::startedAt=uint32_t(hostTime);
  Demo::markerCount=recordPosition=0;
  Demo::kind=kind;
  return true;
}
bool recordings_play(uint32_t id){
  if (recstate!=RecordingState::Idle || recordings_clip(rec_selected).id!=id) return false;
#ifdef MICA_WEB
  Demo::seek=UINT32_MAX;Demo::level=0;
#endif
  recstate=RecordingState::Playing;recordPosition=0;return true;
}
bool recordings_delete(uint32_t id){
  using namespace Demo;
  if (recstate!=RecordingState::Idle || !n || recordings_clip(rec_selected).id!=id) return false;
  --n;
  memmove(library+rec_selected,library+rec_selected+1,sizeof(VoiceClip)*(n-rec_selected));
  return true;
}
bool recordings_initialize(){return false;}
void recordings_mark(){
  if (Demo::kind<4 && recstate==RecordingState::Recording && !recordings_paused() && Demo::markerCount<4096)
    Demo::markerFrames[Demo::markerCount++%16]=recordPosition;
}
unsigned recordings_marks(){return Demo::markerCount;}
void recordings_stop(){
  using namespace Demo;
  if (recstate==RecordingState::Recording && recordPosition>0 && n<12) {
    memmove(library+1,library,n*sizeof(VoiceClip));
    library[0]={nextId++,recordPosition,startedAt,kind};
    n++;
  }
  recordPaused=false;recstate=RecordingState::Idle;
}

API(noteState) unsigned noteState(){
  switch(recstate){
    case RecordingState::Starting:return 1;
    case RecordingState::Recording:return recordings_paused()?3:2;
    case RecordingState::Playing:return 4;
    default:return 0;
  }
}
API(noteFrames) uint32_t noteFrames(){return recordPosition;}
API(noteCount) unsigned noteCount(){return recordings_count();}
API(noteMarks) unsigned noteMarks(){return recordings_marks();}
API(noteMark) unsigned noteMark(unsigned ago){return recordings_mark_frame(ago);}
API(noteId) unsigned noteId(unsigned index){return recordings_clip(index).id;}
API(noteKind) unsigned noteKind(){return rec_kind;}
API(noteIndex) unsigned noteIndex(){return rec_selected;}

#include "pocket.h"
namespace Phone {
// Synthetic notifications, voice demos and the initial state can start with
// a phone already connected. A tap on the watch must still ask for a PIN.
static void simulateLink(bool on){
  if(on && Demo::pocket){beginPairing();return;}
  if(!on) {Mica::Wake::shared.disconnect();Mica::clearCards(true);Mica::clearCards(false);}
  sample={};sample.mode=on ? Connected : Off;
  Mica::radio=on ? Mica::Radio::Phone:Mica::Radio::Off;
}
void enable(bool on){
#ifndef MICA_WEB
  if(on)Demo::pocket=true;
#endif
  simulateLink(on);
}
void allowNotes(bool on){sample.access=on;}
void refreshWeather(){}
void eraseBonds(){enable(false);}
void talk(bool down){
#ifdef MICA_WEB
  if (sample.mode!=Connected && !WatchClaw::active())return;
#else
  if (sample.mode!=Connected)return;
#endif
  if (down) {
    Mica::answer.clear();
#ifndef MICA_WEB
    sample.chatReply=false;
#endif
    sample.listeningAt=millis();sample.status[0]=0;
    sample.speaking=sample.answering=false;sample.streaming=true;
    Demo::speechStart=0;
  } else if (sample.listeningAt) {
    sample.listeningAt=0;sample.answering=true;
    Demo::speechStart=millis();
  }
}
void decline(uint32_t id){
  if(!id)return;
  for(const auto &c:Mica::inbox)if(c.call==id){Mica::withdrawCall(id);++Demo::declined;return;}
}
void cancel(){
  Mica::approval.clear(true);
  sample.listeningAt=sample.level=0;
  sample.streaming=sample.speaking=sample.answering=false;sample.status[0]=0;Demo::speechStart=0;
}
#ifndef MICA_WEB
static const char *script(bool reply) {
  return reply ? tr({"Good morning! It’s 12 degrees.","¡Buenos días! Hace 12 grados.","Bon dia! Som a 12 graus.","Buongiorno! Ci sono 12 gradi."}) :
    tr({"What’s the weather?","¿Qué tiempo hace?","Quin temps fa?","Che tempo fa?"});
}
#endif
void poll(){
  static bool resumeMobile=false;
  if(Mica::wifiPending && Mica::radio==Mica::Radio::Phone) {
    resumeMobile=sample.mode==Connected;
    enable(false);
  }
  if(resumeMobile && !Mica::wifiPending && !WatchClaw::active() && Mica::radio==Mica::Radio::Off) {
    resumeMobile=false;simulateLink(true);
  }
#ifdef MICA_WEB
  if(WatchClaw::active()) {
    // The browser always requires a user gesture and a bounded microphone turn.
    ptMode=true;
    auto &s=WatchClaw::sample;
    if(s.push!=bool(sample.listeningAt))talk(s.push);
    s.assistant=sample.speaking;
    s.state=sample.speaking?WatchClaw::Speaking:sample.answering?WatchClaw::Thinking:WatchClaw::Listening;
    s.level=sample.level;
    strlcpy(s.excerpt,sample.status,sizeof(s.excerpt));
  }
  if(sample.streaming && (!assistantShown || dp_locked || ringing || pw_mode!=PW_ACTIVE ||
      (sample.mode!=Connected && !WatchClaw::active())))cancel();
#else
  if (Demo::offer && assistantShown && !ringing && !dp_locked) {
    Demo::offer=false;
    const auto text=tr({"Water the plants","Regar las plantas","Regar les plantes","Annaffiare le piante"});
    char wire[86];
    int len=snprintf(wire,sizeof(wire),"%08xB1 %s",unsigned(++Demo::token),text);
    Mica::approval.receive(true,(const uint8_t *)wire,len,millis());
  }
  char reply[11];
  if (Mica::approval.response(true,millis(),reply)) {
    const auto text=reply[9]=='+'?tr({"Reminder saved","Aviso guardado","Avís desat","Avviso salvato"}):
        reply[9]=='-'?tr({"Cancelled","Cancelado","Cancel·lat","Annullato"}):
        tr({"Check the time and space","Revisa la hora y el espacio","Revisa l’hora i l’espai","Controlla ora e spazio"});
    strlcpy(sample.status,text,sizeof(sample.status));
  }
  if (sample.listeningAt || sample.speaking) sample.level=uint16_t(2900+2560*sinf(millis()*.022f));
  else sample.level=0;
  if (sample.listeningAt && millis()-sample.listeningAt>350) strcpy(sample.status,script(false));
  if (!Demo::speechStart) return;
  const auto elapsed=millis()-Demo::speechStart;
  strcpy(sample.status,script(elapsed>1000));
  sample.speaking=elapsed>1000 && elapsed<4000 && !ui.textOnly();
  if (elapsed>1000 && !Mica::answer.ready()) {
    const char *reply=tr({
      "=Good morning! It’s 12 degrees. It will be sunny in Girona, with some clouds later today. If you’re going out this morning, bring a light jacket. It should be a bit warmer around noon.",
      "=¡Buenos días! Hace 12 grados. En Girona tendrás sol y algunas nubes a última hora de la tarde. Si sales por la mañana, te irá bien una chaqueta ligera. Al mediodía hará un poco más de calor.",
      "=Bon dia! Som a 12 graus. A Girona farà sol i a la tarda arribaran alguns núvols. Si surts al matí, et farà servei una jaqueta lleugera. Al migdia la temperatura pujarà una mica. Que tinguis un bon dia!",
      "=Buongiorno! Ci sono 12 gradi. A Girona ci sarà il sole e qualche nuvola nel pomeriggio. Se esci al mattino, porta una giacca leggera. A mezzogiorno farà un po’ più caldo. Buona giornata!"
    });
    // Simulate Pocket's final q and Z packets while audio is still playing.
    // A bare Z is reserved for help that opens in the separate reader.
    Mica::Conversation::PocketTurn turn;
    char query[96];
    snprintf(query,sizeof(query),"=%s",script(false));
    turn.quote((const uint8_t *)query,strlen(query));
    turn.receive(Mica::Conversation::journal,Mica::Node::status().conversation(),
                 Mica::answer,(const uint8_t *)reply,strlen(reply));
    sample.chatReply=turn.visible();
  }
  if (elapsed>=(ui.textOnly()?1100u:4000u)) {
    sample.streaming=sample.answering=false;
    Demo::speechStart=0;
  }
#endif
}
}

#include "portal.h"

namespace Live { static uint8_t bytes[Pet::maxBytes+Studio::Files::header]; }
API(webBuffer) uint8_t *webBuffer(){return Live::bytes;}
// A portable design carries bodies, never trusted slot IDs, record headers,
// the previous app state or credentials. Create local records before mounting.
API(webPackage) bool webPackage(unsigned slot,unsigned n) {
  if(slot>=Studio::storageSlots || !n || n>sizeof(Live::bytes))return false;
  const bool ok=Studio::Files::put(slot,Live::bytes,n);
  Casa::wipe(Live::bytes,n);
  return ok;
}
// Only called on a fresh instance. An invalid archive never replaces a live one.
API(webMount) bool webMount(){
  Studio::Fixture::reboot();
  Studio::Catalog c;Studio::catalog(c);
  return c.available && !c.damaged;
}
API(webFile) const uint8_t *webFile(unsigned i) {
  return i<Studio::storageSlots ? Studio::Files::disk[i].data():nullptr;
}
API(webSize) unsigned webSize(unsigned i){
  return i<Studio::storageSlots ? Studio::Files::disk[i].size():0;
}
API(webFlush) bool webFlush(){return Studio::flush();}

#include "preview.h"

#ifndef MICA_WEB
// Only the disposable offline board can install this local camera fixture.
// An existing Casa installation always wins, even when it is unconfigured.
static constexpr char demoCameraData[]="MHA1\n1\n1\nmica.invalid\n443\n4\ncamera.entrada\nEntrada\n0\n"
      "camera.pati\nPati\n2\nlight.menjador\nMenjador\n1\nsensor.cuina\nCuina\n0\n"
      "eyJhbGciOi.IsolatedTestOnly.abcdefgh1234567890\n";
API(demoCamera) int demoCamera() {
  if(dp_locked || Mica::closing || ringing || Workshop::overlay || Studio::busy() ||
      Mica::approval.view().token || recstate!=RecordingState::Idle || Mica::radio==Mica::Radio::Portal)return -1;
  const int current=Studio::homeSlot();
  if(current>=0)return current;
  if(Workshop::active || House::live || !Studio::flush())return -1;
  Studio::Catalog catalog{};
  Studio::catalog(catalog);
  if(!catalog.available)return -1;
  for(unsigned slot=0;slot<Mini::slots;++slot) {
    if(catalog.apps[slot].bytes || (catalog.damaged&(1u<<slot)) || !Studio::Files::disk[slot].empty())continue;
    if(!Studio::Files::put(slot,reinterpret_cast<const uint8_t *>(demoCameraData),sizeof(demoCameraData)-1))return -1;
    Studio::Fixture::reboot();
    return Studio::homeSlot();
  }
  return -2;
}
API(demoQuiet) bool demoQuiet(){return Mica::options().dnd;}
#endif

API(init) void init(uint32_t epoch,int camera) {
  hostTime=epoch;
#ifdef MICA_WEB
  // The new web profile starts with the original, unconfigured Casa app.
  if(camera)Studio::Files::put(0,reinterpret_cast<const uint8_t *>(Mini::homeManifest),Mini::homeBytes);
#else
  if(camera)Studio::Files::put(0,reinterpret_cast<const uint8_t *>(demoCameraData),sizeof(demoCameraData)-1);
#endif
  setup();
  Phone::simulateLink(true);
#ifdef MICA_WEB
  Demo::n=0;Demo::nextId=1;
  watch_set_language(WatchLanguage::Catalan);
#else
  Demo::library[0]={1,24000*68,epoch-3600,2};
  Demo::diary[0]={"Estudi de so","Girona",epoch+2760};
  Demo::diary[0].ends=epoch+4560;Demo::events=1;
#endif
  for(int i=0;i<8;i++){hostms+=17;hf_finger_t=halo_us();update(.017f);}
  pw_active_us=esp_timer_get_time();
}
static uint8_t shopPacket[172];
static char shopLine[Studio::replySize];
API(shopBuffer) uint8_t *shopBuffer(){return shopPacket;}
API(shopSend) int shopSend(unsigned n,unsigned panel) {
  if(n>sizeof(shopPacket))return 0;
  if(!Studio::input(panel?Studio::Link::Panel:Studio::Link::Demo,shopPacket,n))return 0;
  pw_active_us=esp_timer_get_time();
  Studio::poll();return 1;
}
API(shopRead) char *shopRead(unsigned panel) {
  Studio::poll();
  return Studio::response(panel?Studio::Link::Panel:Studio::Link::Demo,shopLine)?shopLine:nullptr;
}
API(shopCancel) void shopCancel(unsigned panel){Studio::cancel(panel?Studio::Link::Panel:Studio::Link::Demo);}
API(shopPage) int shopPage(){return Workshop::overlay?-2:House::live?int(House::slot):Workshop::active?int(Workshop::slot):-1;}
API(shopTitle) const char *shopTitle(){return House::live?"Casa":Workshop::current.title;}
API(shopValue) const char *shopValue(){
  if(!House::live)return Workshop::current.value;
  auto &s=*House::live;
  if(s.wifi.active())return "Wi-Fi";
  if(s.video)return !s.picture.stamp?"Connectant":s.still?"Captures":"MJPEG";
  if(s.confirming)return "Confirma";
  if(!s.view.count)return "Configura";
  auto &v=s.report.values[s.page];
  return v.at?v.text:s.view.tiles[s.page].label;
}
API(shopFrame) unsigned shopFrame(){return House::live?House::live->picture.stamp:0;}
API(sceneReads) unsigned sceneReads(unsigned app){
  if(app)return Workshop::surface?Workshop::surface->evaluations:0;
  return Design::dial?Design::dial->surface.evaluations:0;
}
API(dockSetting) int dockSetting(){return Mica::Connections::dock.setting;}
API(wifiPage) int wifiPage(){return int(WifiScreen::page);}
API(wifiCount) int wifiCount(){return Mica::Wireless::read().count;}
API(wifiEnabled) int wifiEnabled(){return Mica::Wireless::read().enabled;}
API(wifiVersion) unsigned wifiVersion(){return Mica::Wireless::read().revision;}
API(wifiSSID) const char *wifiSSID(unsigned i){return i<Mica::Wireless::laboratory.count?Mica::Wireless::laboratory.rows[i].ssid:"";}
API(wifiTrust) int wifiTrust(unsigned i){return i<Mica::Wireless::laboratory.count?Mica::Wireless::laboratory.trust[i]:0;}
API(wifiSecure) int wifiSecure(unsigned i){return i<Mica::Wireless::laboratory.count && Mica::Wireless::laboratory.rows[i].password[0];}
API(panelPage) int panelPage(){return Panels::page;}
API(swipes) unsigned swipes(){return Mica::options().swipes;}
API(alertCount) unsigned alertCount(){return Mica::cardCount(false);}
API(calendarView) int calendarView(){return CalendarScreen::shown && !dp_locked?int(CalendarScreen::mode):-1;}
API(calendarDay) int calendarDay(){return CalendarScreen::shown && !dp_locked?CalendarScreen::selected:0;}
API(calendarSize) unsigned calendarSize(){return dp_locked?0:Mica::Diary::info().count;}
API(dayPage) int dayPage(){return todayShown?todayPage:-1;}
API(dayCount) unsigned dayCount(){return dp_locked?0:Mica::cardCount(true);}
static Mica::Day browserDay;
static char browserWhen[65];
API(dayRead) unsigned readDay(){
  browserDay={};browserWhen[0]=0;
  if(!dp_locked && !Mica::closing){
    browserDay.read(hostTime);
    if(browserDay.kind!=Mica::Day::Empty)browserDay.when(hostTime,browserWhen,sizeof(browserWhen));
  }
  return browserDay.kind;
}
API(dayTitle) const char *dayTitle(){return dp_locked?"":browserDay.name();}
API(dayWhen) const char *dayWhen(){return dp_locked?"":browserWhen;}
#ifdef MICA_WEB
API(dayRequest) bool requestAgenda(){
  const auto pending=dayRequest && !dp_locked && todayShown;
  dayRequest=false;return pending;
}
#endif
API(scenePage) int scenePage(){return Workshop::program?Workshop::session.state.page:-1;}
API(sceneVar) int sceneVar(unsigned i){return Workshop::program && i<Workshop::program->vars?Workshop::session.state.reg[i]:-1;}
API(shopName) char *shopName(){return ui.name;}
API(pointer) void pointer(int x,int y,int down) {
  Demo::finger=down;
  Demo::px=constrain(x,0,465);Demo::py=constrain(y,0,465);
  if (down && ui.aod && (pw_mode==PW_DARK || pw_mode==PW_AOD)) {pw_cmd_wake=true;hu_swallow_touch();}
}
API(cancelButtons) void cancelButtons(){
  hostBootHeld=hostBoot=false;
  powerChord={};
  hostSide=0;
  cancel_keys();
  if(pressBoot)claw_stop();
}
#ifndef MICA_WEB
// Offline demonstration only. As in the personalization controls, change
// one preference without touching the simulated clock, network or PIN.
API(demoButtonsRevision) uint32_t demoButtonsRevision() {
  static uint32_t version=0;
  static Mica::Options last;
  const auto o=Mica::options();
  if(!version || last.shortcut!=o.shortcut || last.triple!=o.triple || last.hold!=o.hold ||
     memcmp(o.targets,last.targets,sizeof(o.targets))) {last=o;++version;}
  return version;
}
API(demoSwipes) bool demoSwipes(unsigned mode){
  if(mode>=Mica::SwipeCount || dp_locked || Mica::closing || ringing || Workshop::overlay ||
     Mica::radio==Mica::Radio::Portal || Mica::approval.view().token)return false;
  auto o=Mica::options();o.swipes=mode;Mica::change(o);
  return true;
}
API(demoShortcut) bool demoShortcut(unsigned index,unsigned value) {
  if(index>=3 || value>Mica::Buttons::App || dp_locked || Mica::closing || ringing ||
     Workshop::overlay || Mica::radio==Mica::Radio::Portal || Mica::approval.view().token)return false;
  auto o=Mica::options();
  o.action(index)=uint8_t(value);
  memcpy(o.targets[index],Demo::targets[index],sizeof(o.targets[index]));
  if(!o.valid())return false;
  cancel_keys();
  Mica::change(o);
  return true;
}
#endif
API(inventoryRevision) unsigned inventoryRevision(){return Studio::revision();}
API(dial) unsigned dial(){return Mica::options().face;}
API(homeState) unsigned homeState(){
  namespace H=HomePages;
  if(dp_locked || Mica::locked || Mica::closing)return 0;
  const char code=H::mode==H::Closed?H::current():H::selected();
  return unsigned(H::mode)|(unsigned(code)<<8)|(unsigned(H::mode==H::Closed?0:H::cursor)<<16);
}
API(homePreview) const char *homePreview(){
  if(dp_locked || Mica::locked || Mica::closing)return "";
  return HomePages::mode==HomePages::Closed?HomePages::order.pages:HomePages::draft.pages;
}
API(key) void key(int id,int down) {
  if (!id) {
    hostBootHeld=down;
    if(down && (pw_mode==PW_DARK || pw_mode==PW_AOD))hostWake=HALO_WAKE_BOOT;
    else hostBoot=down;
  }else if(down)hostSide|=down==1?HALO_PWR_CLICK:down==2?HALO_PWR_LONG:down==3?HALO_PWR_DOWN:HALO_PWR_UP;
}
API(powerMenuOpen) int powerMenuOpen(){return PowerMenu::visible;}
API(diagnosticCount) int diagnosticCount(){return MDiag::log.enabled?int(MDiag::log.size()):0;}
API(nickname) char *nickname(){return Demo::nickname;}
API(personalize) void personalize(int pixel,int color,int face,int language){
  auto o=Mica::options();
  o.pixel=pixel;o.color=color;o.face=face;
  if (Mica::watchName(Demo::nickname,strnlen(Demo::nickname,25)))strlcpy(o.name,Demo::nickname,sizeof(o.name));
  if(o.valid() && Studio::useFace(o,face)){Mica::change(o);halo_damage_all();}
  if(language>=0 && language<4)watch_set_language(WatchLanguage(language));
  pw_active_us=esp_timer_get_time();
}
API(action) void action(int page) {
  if(page==31){
    ++mockMotion;
    if(hostRaise && (pw_mode==PW_DARK || pw_mode==PW_AOD))hostWake=HALO_WAKE_RAISE;
    return;
  }
  if(dp_locked && Mica::Screen::gate.enabled())return;
  pw_active_us=esp_timer_get_time();
  if(pw_mode!=PW_ACTIVE)pw_wake(HALO_WAKE_TIMER);
  #ifndef MICA_WEB
  if((page==32 || page==50) && !webShown){
    Phone::simulateLink(true);
    Mica::Card message{};
    if(page==50){
      message={"Júlia","Avui farà sol! Vols que ens trobem al parc a les sis?"};
      strlcpy(message.action,"Missatges · Prova",sizeof(message.action));
      message.uid=Demo::alertSerial+1;
      message.android=Panels::WA::mirrored|Panels::WA::dismiss|Panels::WA::reply|Panels::WA::image;
    }else switch(Demo::alertSerial%3){
      case 0:message={"Júlia","Ens trobem al parc a les sis?"};break;
      case 1:message={"Biblioteca","Pots recollir el llibre fins divendres."};break;
      default:message={"Andreu","He deixat les claus a l’entrada."};break;
    }
    message.utc=uint32_t(hostTime);
    Mica::pushCard(message,false);
    return;
  }
  #endif
  if(page==33){pw_cmd_sleep=true;return;}
  if(page==34){commands["swipe"]("left");return;}
  if(page==35){commands["swipe"]("right");return;}
  if(page==36){commands["swipe"]("up edge");return;}
  if(page==37){halo_nav_back();return;}
  if(page==46){commands["swipe"]("down edge");return;}
  if((page>=43 && page<=45) || page==47 || page==49 || page==51){
    if(dp_locked || ringing || Workshop::overlay || Mica::approval.view().token || Mica::closing)return;
    cancel_keys();
    if(page==45){
      shortcut(app_target(ButtonSettings::lampId));
      strlcpy(shortcutApp,ButtonSettings::lampId,sizeof(shortcutApp));
      return;
    }
    if(!halo_nav_on_face()){halo_nav_to_face(true);halo_nav_back();}
    Demo::nextPage=page;
    return;
  }
  #ifndef MICA_WEB
  if(page==38){hostTime+=60-hostTime%60;fc_check=true;return;}
  if(page==39){Phone::simulateLink(Phone::sample.mode!=Phone::Connected);claw_stop();return;}
  if(page==40){hostTime=0;halo_nav_to_face(true);return;}
  #endif
  Demo::nextPage=-1;
  Demo::offer=false;
  #ifndef MICA_WEB
  if(dp_locked)dp_lock_set(false);
  if(page==42){
    if(webShown||recstate!=RecordingState::Idle||ringing)return;
    claw_stop();Demo::pocket=true;beginPairing();shortcut(ENTRY_PHONE);return;
  }
  if (page==41) {
    if(ringing || Mica::approval.view().token)return;
    const auto next=Mica::reminders.next();
    if(next>=0){
      hostTime=Mica::reminders.read(next).utc;
      fc_check=true;
      return;
    }
    claw_stop();Phone::simulateLink(true);
    Demo::offer=true;
    if(!assistantShown)shortcut(ENTRY_OPENCLAW);
    return;
  }
  #else
  if(dp_locked)return;
  #endif
  if(page==20 || page==21){
    if(page==20)HomePages::clockOnly();
    cancel_keys();
    halo_nav_to_face(page==20);
    if(!halo_nav_at_home() && !halo_nav_on_face())halo_nav_back();
    Demo::nextPage=page;
    return;
  }
  if(page==49){shortcut(CATALOGUE_ID);return;}
  if(page==48){shortcut(ENTRY_CALENDAR);return;}
  if(page==10){shortcut(EB_ID);return;}
  if(page>=0 && page<FIRST_MINI+int(Mini::slots)){
    if (page==ENTRY_OPENCLAW)Phone::simulateLink(true);
    shortcut(page);
  }
}
static void updateTime(uint32_t dt){
  Studio::poll();Mica::Catalogue::poll();panelTick();pocketTick();
  Demo::elapsed+=dt;
  if(Demo::elapsed>=1000){if(hostTime)++hostTime;Demo::elapsed-=1000;}
  #ifndef MICA_WEB
  if(recordings_paused()){
    if(hostms-pausedAt>=recordingPauseLimitMs)recordings_stop();
  } else if(recstate==RecordingState::Recording || recstate==RecordingState::Playing){
    recordPosition+=dt*24;
    if(recstate==RecordingState::Playing && recordPosition>=recordings_clip(rec_selected).frames) recordings_stop();
  }
  if (WatchClaw::active()){
    auto &s=WatchClaw::sample;
    const auto offset=(millis()-s.started)%8200;
    s.assistant=offset>=3600 && !s.muted && !s.push;
    s.state=!s.assistant || ui.textOnly()?WatchClaw::Listening:WatchClaw::Speaking;
    if(s.assistant && !Mica::answer.ready()){
      char line[182];snprintf(line,sizeof(line),"=%s",Phone::script(true));
      Mica::answer.part((const uint8_t *)line,strlen(line));
    }
    s.level=s.muted ? 0 : unsigned(2600+2250*sinf(millis()*.021f));
    strlcpy(s.excerpt,s.muted?"":Phone::script(s.assistant),sizeof(s.excerpt));
  }
  #endif
  Phone::poll();
}
static void step(unsigned dt){
  hostms+=dt;
  updateTime(dt);
  hf_finger_t=halo_us();
  if(Demo::finger){
    if (samplesIn<8)++samplesIn;
    memmove(touchHistory+1,touchHistory,(samplesIn-1)*sizeof(*touchHistory));
    touchHistory[0]={Demo::px,Demo::py,hf_finger_t};
  }else samplesIn=0;
  if (Demo::nextPage>=0) {
    const bool face=Demo::nextPage!=21;
    if(face?halo_nav_on_face():halo_nav_at_home()){
      if(Demo::nextPage==47)HomePages::open();
      else if(Demo::nextPage==51)halo_nav_face_open(ConnectionScreen::screen,HALO_FX_FADE,CX,CX,244,76);
      else if(Demo::nextPage==49)halo_nav_face_open(WifiScreen::screen,HALO_FX_FADE,CX,CX,244,76);
      else if(Demo::nextPage==43 || Demo::nextPage==44){
        const bool inbox=Demo::nextPage==44;
        Panels::open(inbox?Panels::Inbox:Panels::Quick,!inbox || ui.swipes!=Mica::QuickAlerts,false);
      }
      Demo::nextPage=-1;
    }
    else if(!halo_finger.down)halo_nav_to_face(face);
  }
  Mica::Screen::gate.process();
  DiagnosisScreen::poll();
  update(dt*.001f);
}
API(render) uint32_t *render(int elapsed) {
  auto dt=constrain(elapsed,1,100);
  while (dt>24){step(17);dt-=17;}
  step(dt);
  memset(screen,0,sizeof(screen));
  if(panelLit && !offRequested)for (int y=0;y<466;y+=16) {
    hb={screen+466*y,y,min(16,466-y),0,465,0,466};
    draw();
  }
  for(unsigned i=0;i<466*466;i++){
    uint32_t c=__builtin_bswap16(screen[i]);
    Demo::pixels[i]=0xFF000000u|((c>>11)*255/31)|(((c>>5&63)*255/63)<<8)|(((c&31)*255/31)<<16);
  }
  return Demo::pixels;
}
API(voiceState) uint32_t voiceState() {
#ifndef MICA_WEB
  const auto &chat=WatchClaw::active()?callView:chatView;
  const bool visible=assistantShown && !assistantSettings && !voiceWifi.active() && chat.active();
  const unsigned conversation=visible?(256u|(chat.waiting()<<9)|((chat.position()>0)<<10)|(chat.earlier()<<11)):0u;
#else
  constexpr unsigned conversation=0;
#endif
  return ui.speech|(assistantSettings<<2)|(voiceWifi.active()<<3)|(WatchClaw::active()<<4)|
    (assistant_mobile()<<5)|(Mica::answer.ready()<<6)|(Phone::sample.mode==Phone::Connected?128u:0)|conversation;
}
API(state) uint32_t state() {
  return (ui.face&3)|(ui.pixel<<2)|(ui.color<<3)|(uint32_t(watch_language())<<6)|(halo_nav_on_face()<<8)|
    (halo_nav_at_home()<<9)|(assistantShown<<10)|(recShown<<11)|(dp_locked<<12)|
    (pw_mode<<13)|(Phone::sample.streaming<<16)|(Phone::sample.speaking<<17)|
    ((recstate==RecordingState::Recording)<<18)|(Mica::closing.load()<<19)|
    (uint32_t(sprite.mood)<<20)|(Mica::alert.serial?1u<<25:0)|(answerView.active()<<26)|
    ((uint32_t(answerView.page())&3u)<<27)|(Mica::approval.view().token?1u<<29:0)|
    (ringing.load()?1u<<30:0)|(Mica::reminders.next()>=0?1u<<31:0);
}
#ifdef MICA_WEB
#include "web.h"
#endif
