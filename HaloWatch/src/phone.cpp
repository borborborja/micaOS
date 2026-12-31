#include "phone.h"
#include "diagnosis.h"
#include "portable.h"
#include "wrist_alerts.h"
#include "node.h"
#include "backup.h"
#include "wake.h"
#include "studio.h"
#include "ancs.h"
#include "approval.h"
#include "facts.h"
#include "answer.h"
#include "conversation.h"
#include "speech_languages.h"
#include "appearance.h"
#include "weather_wire.h"
#include "device.h"
#include "pocket_mode.h"
#include "pocket_lan.h"
#include "agenda_wire.h"
#include "voice_packet.h"
#include "recordings.h"
#include "watch_audio.h"
#include "../localization.h"
#include <Arduino.h>
#include <esp_rom_crc.h>
#include <freertos/stream_buffer.h>
#if defined(ARDUINO_ARCH_ESP32) && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
#include <freertos/idf_additions.h>
#include <esp_heap_caps.h>
#endif
#include <nimble/nimble_port.h>
#include <nimble/nimble_port_freertos.h>
#include <host/ble_hs.h>
#include <host/util/util.h>
#include <host/ble_sm.h>
#include <host/ble_store.h>
#include <services/gap/ble_svc_gap.h>
#include <services/gatt/ble_svc_gatt.h>

extern "C" bool btInUse(void) { return true; }
extern "C" void ble_store_config_init(void);
namespace Phone {
namespace {
// 818fc000-7191-4918-b703-491a2a690100, write 0101, notify 0102.
#define MICA_UUID(id) BLE_UUID128_INIT(id,1,0x69,0x2a,0x1a,0x49,3,0xb7,0x18,0x49,0x91,0x71,0,0xc0,0x8f,0x81)
ble_uuid128_t service=MICA_UUID(0), rx=MICA_UUID(1), tx=MICA_UUID(2);
ble_gatt_chr_def chars[3];
ble_gatt_svc_def services[2];
std::atomic<bool> wanted, forget, synced, secure, subscribed, pressed, cancelled, writing;
std::atomic<uint32_t> rejecting, forecastNonce,forecastStart,forecastNext;
std::atomic<bool> forecastEnabled,forecastWanted,profileWanted;
// Final question, separate from ephemeral 'Q' live captions and the action
// parser. The slot is frozen at microphone start, including during playback.
Mica::Conversation::PocketTurn spokenTurn;
std::atomic<unsigned> spokenSlot{0};
std::atomic<bool> exporting, speaking, endVoice, audioReady, permission, noMicSignal;
std::atomic<uint16_t> conn{BLE_HS_CONN_HANDLE_NONE}, amplitude;
// Reserved outside the range of HCI connection handles. Reserving the
// same slot for both transports prevents two active command streams.
constexpr uint16_t localHandle=0xfffe;
uint16_t mtu(uint16_t handle){return handle==localHandle?250:ble_att_mtu(handle);}
uint16_t outHandle;
uint8_t ownAddr;
uint32_t started;
std::atomic<uint32_t> rxTime, replyUntil, listeningAt, handshakeAt;
std::atomic<VoiceGate> voiceGate{VoiceGate::Legacy};
portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
Snapshot state;
StreamBufferHandle_t speaker;
uint8_t expected;
uint32_t passkey;
bool initialized;
std::atomic<bool> recording;
Mica::Fact pendingFact;
bool mayReport;
std::atomic<uint32_t> permissionUntil,session{1};
std::atomic<bool> archiveClient;
std::atomic<bool> persistent, resuming, trusted, displayWanted, saveFailed;
std::atomic<uint32_t> grantSession;
std::atomic<bool> revokePeer, stopOnBoot;
uint32_t rememberedSession;
Peer allowedPeer;
// Keep the owner across a temporary switch to standalone Wi-Fi. Never send
// an earlier phone's history after approving another bond.
Peer journalPeer;
bool previousLock;
Peer identity(const ble_gap_conn_desc &desc){
  Peer peer;
  if(desc.sec_state.bonded && desc.sec_state.authenticated && desc.sec_state.encrypted){
    peer.policy=Peer::Last;
    // PUBLIC_ID and RANDOM_ID identify the resolved form of the same peer.
    peer.type=desc.peer_id_addr.type;
    if(peer.type==2 || peer.type==3)peer.type-=2;
    memcpy(peer.address,desc.peer_id_addr.val,sizeof(peer.address));
  }
  return peer;
}
bool matchesPeer(const ble_gap_conn_desc &desc){
  const auto current=identity(desc);
  portENTER_CRITICAL(&lock);
  const bool same=current==allowedPeer;
  portEXIT_CRITICAL(&lock);
  return same;
}
void remember(const Peer &peer){
  portENTER_CRITICAL(&lock);
  allowedPeer=peer;
  persistent=peer.valid() && peer.policy==Peer::Always;
  portEXIT_CRITICAL(&lock);
}
void invalidateBackup(){archiveClient=false;++session;VoiceBackup::disconnected();}
bool linked() {
  const auto h=conn.load();
  return wanted && (h==localHandle?trusted.load():secure && subscribed && h!=BLE_HS_CONN_HANDLE_NONE);
}
bool pocket(){
  return persistent && trusted && linked() && !revokePeer;
}
// All NVS I/O runs in loop(), never in the BLE callback or the render task.
// The confirmation belongs to the exact connection on the watch screen.
void resumePeer(){
  remember(Peer::load());
  resuming=allowedPeer.valid();
  if(resuming)wanted=true;
}
void pollPeer(){
  static bool loaded;
  if(!loaded){
    loaded=true;
    resumePeer();
  }
  if(!MDiag::log.enabled)journalPeer={};
  else if(!journalPeer.valid() && allowedPeer.valid())journalPeer=allowedPeer;
  if(revokePeer.exchange(false)){
    grantSession=0;
    const bool stop=stopOnBoot.exchange(false);
    Peer next=allowedPeer;
    if(stop){
      Lan::remove();
      next={};resuming=trusted=false;
      rememberedSession=session;
    }else if(next.valid())next.policy=Peer::Last;
    saveFailed=allowedPeer.valid() && !next.save();
    remember(next);
    displayWanted=true;
    return;
  }
  const auto ticket=grantSession.exchange(0);
  const auto epoch=session.load();
  const bool grant=ticket && ticket==epoch && !Mica::locked;
  if(!initialized || !linked() || persistent || (!grant && rememberedSession==epoch))return;
  if(conn==localHandle){
    if(grant && trusted && !Mica::locked){
      Peer peer=allowedPeer;
      peer.policy=Peer::Always;
      if(!peer.valid() || !peer.save())saveFailed=true;
      else {remember(peer);saveFailed=false;displayWanted=true;}
    }
    return;
  }
  ble_gap_conn_desc desc{};
  const auto peerHandle=conn.load();
  if(ble_gap_conn_find(peerHandle,&desc)){if(grant)saveFailed=true;return;}
  auto peer=identity(desc);
  if(!peer.valid() || epoch!=session || !linked() || (grant && Mica::locked)){
    if(grant)saveFailed=true;
    return;
  }
  // Automatically remember a successful, authenticated connection. The
  // separate, stronger permission for locked configuration is never inferred.
  rememberedSession=epoch;
  if(grant)peer.policy=Peer::Always;
  if((grant || !(peer==allowedPeer)) && !peer.save()){saveFailed=true;return;}
  if(allowedPeer.valid() && !(peer==allowedPeer))Lan::remove();
  if(MDiag::log.enabled && journalPeer.valid() && !(peer==journalPeer))MDiag::log.set(false);
  remember(peer);
  MDiag::record(MDiag::PeerSaved,grant);
  trusted=epoch==session && peerHandle==conn && linked();
  resuming=true;
  saveFailed=false;
  if(grant)displayWanted=true;
}
bool canExport() {
  return permission && linked() && !Mica::locked && !Mica::due(millis(),permissionUntil);
}
using Mica::decimal;
using Mica::cardText;
Mica::AgendaBatch agendaBatch;
std::atomic<bool> recheckAgenda;
void mode(Mode value) {
  portENTER_CRITICAL(&lock);
  state.mode=value;
  state.pin=passkey;
  portEXIT_CRITICAL(&lock);
}
void caption(const char *text,bool failed=false) {
  portENTER_CRITICAL(&lock);
  cardText(state.status,sizeof(state.status),text);
  state.captureFailed=failed;
  portEXIT_CRITICAL(&lock);
}
void missedPress(){
  MDiag::record(MDiag::Rejected,13);
  caption(tr({"Wait for Listening before speaking","Habla al ver «Escuchando»",
    "Parla quan vegis «Escoltant»","Parla quando vedi «In ascolto»"}),true);
}

bool send(const void *p,size_t n,unsigned timeout=140,bool wakeReceipt=false,uint32_t epoch=0) {
  uint32_t at=millis();
  if(!epoch)epoch=session.load();
  while (linked() && (!Mica::locked || wakeReceipt)) {
    auto handle=conn.load();
    if(epoch && (epoch!=session.load() || !linked() || handle!=conn))return false;
    if(handle==localHandle){
      if(Lan::send(p,n,epoch,wakeReceipt))return true;
      if(millis()-at>=timeout)return false;
      delay(2);continue;
    }
    if (mtu(handle)<n+3) return false;
    auto *buf=ble_hs_mbuf_from_flat(p,n);
    if (buf && ble_gatts_notify_custom(handle,outHandle,buf)==0) return true;
    if (millis()-at>=timeout) return false;
    delay(3);
  }
  return false;
}
bool text(const char *s) { return send(s,strlen(s)); }
void advertise();
void finishSession(){
  voiceGate=VoiceGate::Legacy;
  Studio::cancel(Studio::Link::Phone);
  Mica::Wake::shared.disconnect();
  Ancs::disconnect();
  agendaBatch.discard();recheckAgenda=false;
  secure=subscribed=permission=pressed=trusted=displayWanted=false;
  invalidateBackup();
  rejecting=0;
  forecastEnabled=forecastWanted=profileWanted=false;
  forecastNonce=0;
  cancelled=true;
  replyUntil=0;
  endVoice=true;
  caption("");
  Mica::clearCards(false);
  Mica::clearCards(true);
  conn=BLE_HS_CONN_HANDLE_NONE;
}
int event(ble_gap_event *ev,void *) {
  switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
      MDiag::record(MDiag::Connect,ev->connect.status);
      if (!ev->connect.status) {
        uint16_t empty=BLE_HS_CONN_HANDLE_NONE;
        if (!wanted || forget || !conn.compare_exchange_strong(empty,ev->connect.conn_handle)) {
          ble_gap_terminate(ev->connect.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
          break;
        }
        invalidateBackup();
        voiceGate=VoiceGate::Legacy;
        secure=subscribed=trusted=false;
        handshakeAt=millis();
        int result=ble_gap_security_initiate(conn);
        if(result && result!=BLE_HS_EALREADY)MDiag::record(MDiag::BluetoothError,result);
        if (result && result!=BLE_HS_EALREADY) ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM);
      } else advertise();
      break;
    case BLE_GAP_EVENT_NOTIFY_RX:
      if (linked() && ev->notify_rx.conn_handle==conn) Ancs::receive(ev->notify_rx.conn_handle,ev->notify_rx.attr_handle,ev->notify_rx.om);
      break;
    case BLE_GAP_EVENT_DISCONNECT:
      if (ev->disconnect.conn.conn_handle!=conn) {
        if(conn==localHandle && wanted)advertise();
        break;
      }
      MDiag::record(MDiag::Disconnect,ev->disconnect.reason);
      finishSession();
      advertise();
      break;
    case BLE_GAP_EVENT_SUBSCRIBE:
      if (ev->subscribe.conn_handle==conn && ev->subscribe.attr_handle==outHandle) {
        subscribed=ev->subscribe.cur_notify;
        MDiag::record(MDiag::Subscribe,subscribed);
        if (!subscribed) {
          handshakeAt=millis();
          mode(Starting);
          invalidateBackup();
          Studio::cancel(Studio::Link::Phone);
          Mica::Wake::shared.disconnect();
          Ancs::disconnect();
          agendaBatch.discard();recheckAgenda=false;
          permission=pressed=profileWanted=false;
          cancelled=endVoice=true;
          replyUntil=0;
          Mica::clearCards(false);
          Mica::clearCards(true);
        }
      }
      break;
    case BLE_GAP_EVENT_ENC_CHANGE: {
      if (ev->enc_change.conn_handle!=conn) break;
      ble_gap_conn_desc desc{};
      secure=!ev->enc_change.status && !ble_gap_conn_find(ev->enc_change.conn_handle,&desc)
             && desc.sec_state.encrypted && desc.sec_state.authenticated;
      trusted=secure && matchesPeer(desc);
      MDiag::record(MDiag::Security,ev->enc_change.status ? int(ev->enc_change.status) :
         !secure?-1:((persistent || resuming) && !trusted)?-2:0);
      if (!secure || ((persistent || resuming) && !trusted)) {
        secure=false;invalidateBackup();
        ble_gap_terminate(ev->enc_change.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
      }
      break;
    }
    case BLE_GAP_EVENT_PASSKEY_ACTION: {
      MDiag::record(MDiag::PinRequested);
      if (ev->passkey.conn_handle!=conn || ev->passkey.params.action!=BLE_SM_IOACT_DISP || Mica::locked || persistent || resuming) {
        ble_gap_terminate(ev->passkey.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
        break;
      }
      ble_sm_io io{};
      io.action=BLE_SM_IOACT_DISP;
      io.passkey=passkey;
      if (ble_sm_inject_io(ev->passkey.conn_handle,&io)) ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM);
      break;
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING:
      return BLE_GAP_REPEAT_PAIRING_IGNORE;
  }
  return 0;
}
void advertise() {
  if (!wanted || !synced) return;
  ble_hs_adv_fields f{};
  f.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP;
  f.uuids128=&service;
  f.num_uuids128=1;
  f.uuids128_is_complete=1;
  f.name=reinterpret_cast<const uint8_t *>("micaOS");
  f.name_len=6;
  f.name_is_complete=1;
  ble_gap_adv_params p{};
  p.conn_mode=BLE_GAP_CONN_MODE_UND;
  p.disc_mode=BLE_GAP_DISC_MODE_GEN;
  const bool background=persistent || (resuming && Mica::Connections::automatic());
  p.itvl_min=background?800:160;
  p.itvl_max=background?960:240;
  passkey=esp_random()%1000000;
  if(conn!=localHandle)mode(Advertising);
  if (ble_gap_adv_set_fields(&f) || ble_gap_adv_start(ownAddr,nullptr,BLE_HS_FOREVER,&p,event,nullptr)) {
    mode(Error);
    wanted=false;
  }
}
void ready() {
  if (ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0,&ownAddr)) { mode(Error); wanted=false; return; }
  synced=true;
  advertise();
}
void host(void *) { nimble_port_run(); nimble_port_freertos_deinit(); }

struct Transfer { uint32_t id=0,bytes=0,crc=0; uint8_t seq=0,kind='O'; };
bool chunk(void *raw,const uint8_t *data,size_t size) {
  auto &job=*static_cast<Transfer *>(raw);
  job.crc=esp_rom_crc32_le(job.crc,data,size);
  job.bytes+=size;
  while (size>0 && canExport()) {
    uint8_t packet[174]={job.kind,job.seq++};
    size_t n=min(sizeof(packet)-2,size);
    memcpy(packet+2,data,n);
    if (!send(packet,n+2,1500)) return false;
    data+=n;
    size-=n;
    delay(4);
  }
  return !size;
}
void exportNotes(void *param) {
  Transfer job;
  job.id=uint32_t(reinterpret_cast<uintptr_t>(param));
  char line[92];
  if (!job.id) {
    unsigned n=recordings_count();
    for (unsigned i=0;i<n && canExport();++i) {
      auto clip=recordings_clip(i);
      snprintf(line,sizeof(line),"L%lu,%lu,%u,%lu",(unsigned long)clip.id,(unsigned long)clip.frames,clip.kind,(unsigned long)clip.utc);
      if (!text(line)) break;
    }
    text("L.");
  } else {
    auto clip=recordings_find(job.id);
    bool ok=canExport() && clip.id && text(clip.compact()?"Gogg":"Gwav");
    if (ok && clip.compact()) {
      job.kind='M';
      ok=recordings_export(job.id,ClipFormat::Marks,chunk,&job);
      job.kind='O';
      job.crc=job.bytes=0;
    }
    if (ok) ok=recordings_export(job.id,clip.compact()?ClipFormat::Ogg:ClipFormat::Wav,chunk,&job);
    snprintf(line,sizeof(line),"Z%lu,%08lx",(unsigned long)job.bytes,(unsigned long)job.crc);
    text(ok?line:"Xtransfer");
  }
  exporting=false;
  vTaskDelete(nullptr);
}

// Do not write flash from the Bluetooth or local network callback. The
// loop validates the session and lock once more before saving and sending S5.
static uint32_t languageSession;
static uint8_t pendingLanguages;
static bool languageIdle(){
  return !recording && !exporting && !snapshot().streaming && !Mica::Node::status().thinking;
}
static void pollLanguages(){
  portENTER_CRITICAL(&lock);
  const uint32_t source=languageSession;
  const uint8_t value=pendingLanguages;
  pendingLanguages=0;
  portEXIT_CRITICAL(&lock);
  if(!value || !linked() || !trusted || revokePeer || session!=source || Mica::locked ||
     Mica::closing || Mica::otaPending || Studio::busy() || !languageIdle())return;
  Mica::Speech::save(Mica::Speech::Languages::unpack(value));
  displayWanted=true;
}

int dispatch(uint16_t handle,char *buf,uint16_t n) {
  if(buf[0]=='&'){
    if(!trusted || revokePeer || mtu(handle)<177 || Mica::closing || Mica::otaPending ||
       (Mica::locked && !(n==2 && buf[1]=='?')))return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    return Lan::input(buf,n,handle==localHandle,session.load())?0:BLE_ATT_ERR_UNLIKELY;
  }
  if(buf[0]==':'){
    const uint32_t epoch=session.load();
    if(!trusted || revokePeer || Mica::closing || mtu(handle)<177 || n<2 || n>172)
      return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    const auto *p=reinterpret_cast<uint8_t *>(buf);
    auto &alerts=Mica::WristAlerts::channel;
    if((n==2 && p[1]=='C') || (n==6 && p[1]=='X' && Mica::Portable::get(p+2))){
      const auto id=n==6?Mica::Portable::get(p+2):0;
      alerts.remove(id);Mica::removeAndroidCard(id);
      return 0;
    }
    if(Mica::locked || !epoch)return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    if(p[1]=='N'){
      Mica::Card notice;
      if(!Mica::WristAlerts::decode(p,n,notice))return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
      Mica::removeAndroidCard(notice.uid);
      Mica::pushCard(notice,false);
      return 0;
    }
    return alerts.receive(p,n,epoch)?0:BLE_ATT_ERR_UNLIKELY;
  }
  if(buf[0]=='~'){
    if(Mica::locked || !trusted || revokePeer || mtu(handle)<177 || Mica::closing)
      return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    const bool ok=Mica::Portable::submit(buf,n,session.load());
    Mica::Portable::wipe(buf,n);
    return ok?0:BLE_ATT_ERR_UNLIKELY;
  }
  if(buf[0]=='%'){
    if(Mica::locked || !trusted || revokePeer || mtu(handle)<177 || Mica::closing)
      return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    return MDiag::log.request(buf,n,session.load())?0:BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
  }
  if(buf[0]=='U'){
    if(mtu(handle)<177 || !Mica::Wake::shared.input(buf+1,n-1))return BLE_ATT_ERR_UNLIKELY;
    return 0;
  }
  if(buf[0]=='#'){
    if(Mica::locked || !trusted || revokePeer || mtu(handle)<177 || n>172)
      return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    return Mica::Node::receive(buf,n,session.load())?0:BLE_ATT_ERR_UNLIKELY;
  }
  // A locked Pocket handshake never grants time-setting or general access.
  if(n==2 && buf[0]=='^' && buf[1]=='P'){
    if(!Mica::locked || !pocket() || mtu(handle)<177)return BLE_ATT_ERR_UNLIKELY;
    recheckAgenda=true;
    archiveClient=true;
    return 0;
  }
  // An ordinary last-device resume may wait for unlock, but cannot open
  // the archive channel or change settings. C? resumes the normal hello.
  if(n==2 && buf[0]=='^' && buf[1]=='R'){
    if(!Mica::locked || !trusted || mtu(handle)<177)return BLE_ATT_ERR_UNLIKELY;
    recheckAgenda=true;
    return 0;
  }
  // Authenticated revocations must also work while the screen is locked.
  const bool revoke=(n==1 && buf[0]=='C') || (n==2 && (buf[0]=='N' || buf[0]=='Y') && buf[1]=='-') ||
                    (n==2 && buf[0]=='Y' && buf[1]=='0');
  // This hello advertises support for the archive framing, never access to
  // a note. While locked a previously bonded Pocket may resume just this
  // channel, subject to the explicit background grant and a new challenge.
  if(n==2 && buf[0]=='^' && (buf[1]=='H' || buf[1]=='L')){
    if(mtu(handle)<177 || (buf[1]=='H'?bool(Mica::locked):(!Mica::locked || !VoiceBackup::background())))
      return BLE_ATT_ERR_UNLIKELY;
    if(buf[1]=='L')recheckAgenda=true;
    archiveClient=true;
    return 0;
  }
  const bool archiveReply=buf[0]=='^' && VoiceBackup::background() && VoiceBackup::busyPhone();
  const bool configure=pocket() && (buf[0]=='S' || buf[0]=='H');
  if (Mica::locked && !revoke && !archiveReply && !configure) {
    agendaBatch.discard();
    return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
  }
  char *data=buf+1;
  if (buf[0]=='^') {
    if(mtu(handle)<177 || memchr(data,0,n-1))return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    return VoiceBackup::input(data,n-1)?0:BLE_ATT_ERR_UNLIKELY;
  }
  if (buf[0]=='@') {
    if (mtu(handle)<177 || recording || exporting || audioReady)
      return BLE_ATT_ERR_INSUFFICIENT_RES;
    return Studio::input(Studio::Link::Phone,buf,n) ? 0 : BLE_ATT_ERR_UNLIKELY;
  }
  if (buf[0]!='P' && memchr(data,0,n-1)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
  switch (buf[0]) {
    case 'v': {
      if(!trusted || revokePeer || n<2 || *data<'1' || *data>'8')return BLE_ATT_ERR_UNLIKELY;
      if(n!=2){
        uint32_t id=0;
        if(n<4 || data[1]!='/' || !decimal(data+2,n-3,id) || !id || Mica::locked)
          return BLE_ATT_ERR_UNLIKELY;
        Mica::Conversation::journal.identify(id);
      }
      voiceGate=VoiceGate(*data-'0');
      break;
    }
    case 'S': {
      if(!(n==2 && *data=='?')){
        if(Studio::busy() || Mica::closing || Mica::otaPending)return BLE_ATT_ERR_UNLIKELY;
        if(n==4 && *data=='l'){
          const auto epoch=session.load();
          if(!trusted || revokePeer || Mica::locked)return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
          const auto langs=Mica::Speech::parse(data+1);
          if(!langs.valid() || !languageIdle())return BLE_ATT_ERR_UNLIKELY;
          portENTER_CRITICAL(&lock);
          const bool accepted=!pendingLanguages && handle==conn && session==epoch;
          if(accepted){pendingLanguages=langs.pack();languageSession=epoch;}
          portEXIT_CRITICAL(&lock);
          return accepted?0:BLE_ATT_ERR_UNLIKELY;
        }else if(!setDisplay(buf,n))return BLE_ATT_ERR_UNLIKELY;
      }
      displayWanted=true;
      break;
    }
    case 'H': {
      if (!(n==2 && *data=='?')) {
        if(Studio::busy() || Mica::closing || Mica::otaPending)return BLE_ATT_ERR_INSUFFICIENT_RES;
        auto o=Mica::options();
        uint8_t language;
        if (!Mica::appearance(buf,n,o,language) || !o.valid() ||
            !Studio::useFace(o,o.face)) return BLE_ATT_ERR_UNLIKELY;
        Mica::change(o);
        watch_set_language(WatchLanguage(language));
      }
      // Report LAN capability on regular builds too. The OTA beta
      // number is not a feature flag. Older Pocket clients ignore &S.
      if(n==2 && *data=='?' && trusted && !revokePeer && mtu(handle)>=177)
        Lan::input("&?",2,handle==localHandle,session.load());
      profileWanted=true;
      break;
    }
    case 'Y':
      if (handle==localHandle || strlen(data)!=size_t(n-1) || !Ancs::command(handle,data)) return BLE_ATT_ERR_UNLIKELY;
      break;
    case 'W': {
      if (!strcmp(data,"+")) {
        forecastEnabled=forecastWanted=true;
        forecastNext=0;
      } else if (!strcmp(data,"-")) {
        forecastEnabled=forecastWanted=false;
        forecastNonce=0;
        Mica::sync=Mica::Sync::Waiting;
      } else if (!strcmp(data,"!")) {
        forecastNonce=0;
        Mica::sync=Mica::Sync::WeatherFailed;
      } else {
        const auto key=forecastNonce.load();
        Mica::Forecast value;
        if (!forecastEnabled || !Mica::options().useWeather || strlen(data)!=size_t(n-1) ||
            millis()-forecastStart>60000 || !Mica::decodeForecast(data,key,time(nullptr),value))
          return BLE_ATT_ERR_UNLIKELY;
        forecastNonce=0;
        Mica::publishWeather(value);
        Mica::sync=Mica::Sync::Ready;
      }
      break;
    }
    case 'T': {
      uint32_t seconds;
      if (!decimal(data,n-1,seconds) || !Mica::setClock(seconds)) return BLE_ATT_ERR_UNLIKELY;
      break;
    }
    case 'C': if (!agendaBatch.control(data)) return BLE_ATT_ERR_UNLIKELY; break;
    case 'E': case 'N': case 'R': {
      if(buf[0]=='N' && n==2 && *data=='-'){Mica::clearCards(false);break;}
      if (buf[0]=='E' && *data=='+') {
        if(!agendaBatch.append(data+1)){agendaBatch.discard();return BLE_ATT_ERR_UNLIKELY;}
        break;
      }
      if (buf[0]=='E' && agendaBatch.token) {agendaBatch.discard();return BLE_ATT_ERR_UNLIKELY;}
      uint32_t utc=0,call=0;
      if (buf[0]=='R' && *data=='-') {
        if (!decimal(data+1,n-2,call) || !call || call>=0x80000000u) return BLE_ATT_ERR_UNLIKELY;
        Mica::withdrawCall(call);
        break;
      }
      char *end=strchr(data,'\t');
      if (!end) return BLE_ATT_ERR_UNLIKELY;
      char *delimiter=end;
      if (buf[0]=='R') {
        delimiter=strchr(data,'#');
        if (!delimiter || delimiter>=end || !decimal(delimiter+1,end-delimiter-1,call) ||
            !call || call>=0x80000000u) return BLE_ATT_ERR_UNLIKELY;
      }
      if (!decimal(data,delimiter-data,utc) || !Mica::validTime(utc)) return BLE_ATT_ERR_UNLIKELY;
      auto *body=strchr(++end,'\t');
      if (!body) return BLE_ATT_ERR_UNLIKELY;
      *body++=0;
      Mica::Card c;
      c.utc=utc;
      cardText(c.title,sizeof(c.title),end);
      cardText(c.body,sizeof(c.body),body);
      c.call=call;
      Mica::pushCard(c,buf[0]=='E');
      break;
    }
    case 'K': {
      Mica::Fact query;
      if(!audioReady || !replyUntil || Mica::due(millis(),replyUntil) || cancelled ||
         !query.parse(reinterpret_cast<uint8_t *>(data),n-1))return BLE_ATT_ERR_UNLIKELY;
      portENTER_CRITICAL(&lock);
      const bool allowed=mayReport;
      if(allowed){pendingFact=query;mayReport=false;}
      portEXIT_CRITICAL(&lock);
      if(!allowed)return BLE_ATT_ERR_UNLIKELY;
      break;
    }
    case 'J':
      if (!audioReady || !replyUntil || Mica::due(millis(),replyUntil) || cancelled ||
          !Mica::approval.receive(true,reinterpret_cast<uint8_t *>(data),n-1,millis()))
        return BLE_ATT_ERR_UNLIKELY;
      break;
    case 'q':
      if(!audioReady || cancelled || !replyUntil || Mica::due(millis(),replyUntil))return BLE_ATT_ERR_UNLIKELY;
      if(!spokenTurn.quote(reinterpret_cast<uint8_t *>(data),n-1))return BLE_ATT_ERR_UNLIKELY;
      break;
    case 'Z':
      if (audioReady && !cancelled && !Mica::locked && replyUntil && !Mica::due(millis(),replyUntil)
          && !spokenTurn.receive(Mica::Conversation::journal,spokenSlot,Mica::answer,
                                reinterpret_cast<uint8_t *>(data),n-1))
        return BLE_ATT_ERR_UNLIKELY;
      break;
    case 'Q':
      // Late partials can cross the end-of-input notification. They must
      // never overwrite the response, nor reach the approval parser.
      if (listeningAt && pressed && !cancelled && !audioReady) caption(data);
      break;
    case 'A':
      if (audioReady && !cancelled && strlen(data)==size_t(n-1)) caption(data);
      break;
    case 'P': {
      if (n!=VoicePacket::bytes || !audioReady || !replyUntil || Mica::due(millis(),replyUntil))
        return BLE_ATT_ERR_UNLIKELY;
      // Serialize teardown with the last incoming audio write.
      writing=true;
      struct ClearWrite { ~ClearWrite(){ writing=false; } } clear;
      if (!audioReady || cancelled) return BLE_ATT_ERR_UNLIKELY;
      if (!speaker) break;  // A text-only request must never claim or feed the DAC.
      auto *packet=reinterpret_cast<uint8_t *>(buf);
      if (packet[1]!=expected) return BLE_ATT_ERR_UNLIKELY;
      static int16_t mono[320], output[480];
      VoicePacket::Codec codec;
      if (!codec.unpack(mono,packet)) return BLE_ATT_ERR_UNLIKELY;
      VoicePacket::upsample(output,mono);
      if (!speaker || xStreamBufferSpacesAvailable(speaker)<sizeof(output) ||
          xStreamBufferSend(speaker,output,sizeof(output),0)!=sizeof(output)) return BLE_ATT_ERR_INSUFFICIENT_RES;
      expected++;
      rxTime=millis();
      // Prefill 200 ms to absorb variation in the BLE connection interval.
      if (xStreamBufferBytesAvailable(speaker)>=sizeof(output)*10) speaking=true;
      break;
    }
    case 'D':
      if (n!=1) return BLE_ATT_ERR_UNLIKELY;
      if (audioReady) { speaking=speaker && xStreamBufferBytesAvailable(speaker); endVoice=true; replyUntil=0; }
      break;
    case 'L': case 'G': {
      if (!canExport() || VoiceBackup::busyPhone() || mtu(handle)<177 || recording || audioReady || Studio::busy())
        return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
      uint32_t id=0;
      if ((buf[0]=='L' && n!=1) || (buf[0]=='G' && (!decimal(data,n-1,id) || !id || !recordings_find(id).id)))
        return BLE_ATT_ERR_UNLIKELY;
      if (exporting.exchange(true)) return BLE_ATT_ERR_INSUFFICIENT_RES;
      if (xTaskCreatePinnedToCore(exportNotes,"ble_export",10240,reinterpret_cast<void *>(uintptr_t(id)),2,nullptr,0)!=pdPASS) {
        exporting=false;
        return BLE_ATT_ERR_INSUFFICIENT_RES;
      }
      break;
    }
    default:return BLE_ATT_ERR_UNLIKELY;
  }
  return 0;
}

int writeCommand(uint16_t handle,uint16_t,ble_gatt_access_ctxt *ctx,void *) {
  if (!linked() || handle==localHandle || handle!=conn) return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
  char buf[248]={};
  uint16_t n=0;
  if (ctx->op!=BLE_GATT_ACCESS_OP_WRITE_CHR || ble_hs_mbuf_to_flat(ctx->om,buf,sizeof(buf)-1,&n) || !n)
    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
  return dispatch(handle,buf,n);
}

bool start() {
  if (nimble_port_init()!=ESP_OK) return false;
  initialized=true;
  ble_hs_cfg.sync_cb=ready;
  ble_hs_cfg.sm_io_cap=BLE_HS_IO_DISPLAY_ONLY;
  ble_hs_cfg.sm_bonding=1;
  ble_hs_cfg.sm_mitm=1;
  ble_hs_cfg.sm_sc=1;
  ble_hs_cfg.sm_our_key_dist=ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
  ble_hs_cfg.store_status_cb=ble_store_util_status_rr;
  ble_store_config_init();
  ble_svc_gap_init();
  ble_svc_gatt_init();
  ble_svc_gap_device_name_set("micaOS");
  ble_att_set_preferred_mtu(247);
  chars[0].uuid=&rx.u;
  chars[0].access_cb=writeCommand;
  chars[0].flags=BLE_GATT_CHR_F_WRITE|BLE_GATT_CHR_F_WRITE_NO_RSP|BLE_GATT_CHR_F_WRITE_ENC|BLE_GATT_CHR_F_WRITE_AUTHEN;
  chars[1].uuid=&tx.u;
  chars[1].access_cb=writeCommand;
  chars[1].flags=BLE_GATT_CHR_F_NOTIFY;
  chars[1].val_handle=&outHandle;
  services[0].type=BLE_GATT_SVC_TYPE_PRIMARY;
  services[0].uuid=&service.u;
  services[0].characteristics=chars;
  if (ble_gatts_count_cfg(services) || ble_gatts_add_svcs(services)) {
    nimble_port_deinit();
    initialized=false;
    return false;
  }
  Ancs::begin([](const char *s){return send(s,strlen(s),0);});
  nimble_port_freertos_init(host);
  return true;
}

uint16_t level(const int16_t *audio,int n) {
  uint32_t sum=0;
  for (int i=0;i<n;i++) sum+=abs(int(audio[i]));
  return n ? sum/n : 0;
}
int play(int16_t *out,int n) {
  if (!speaker || !speaking) return 0;
  int count=xStreamBufferReceive(speaker,out,n*2,0)/2;
  amplitude=level(out,count);
  return count;
}
void voice(void *external) {
  MDiag::Levels levels;
  unsigned sent=0;
  bool mic=false;
  const auto node=Mica::Node::status();
  spokenSlot=node.conversation();
  const auto choice=node.pocket && node.active && node.chat && !node.profiles.viaPhone() ?
    node.voiceMode : Mica::Node::VoiceMode::Legacy;
  const bool spoken=!Mica::options().textOnly() && choice!=Mica::Node::VoiceMode::Note;
  if(node.active && node.pocket)MDiag::record(MDiag::NodeVoiceMode,int(choice));
  // The speaker is optional. Only a failed input should block a question.
  // Keep the 24 kHz input and 16 kHz encoder scratch out of internal RAM.
  struct Samples {int16_t stereo[960],mono[320];};
  auto *pcm=static_cast<Samples *>(ps_malloc(sizeof(Samples)));
  const bool output=!cancelled && pcm && spoken && watch_audio_begin();
  const bool claimed=output && watch_audio_claim(play);
  StaticStreamBuffer_t control;
  auto *buffer=claimed ? static_cast<uint8_t *>(ps_malloc(48000*3+1)) : nullptr;
  speaker=buffer ? xStreamBufferCreateStatic(48000*3+1,1,buffer,&control) : nullptr;
  const bool silent=!speaker;
  if(!cancelled && spoken && silent)MDiag::record(MDiag::TextFallback,!output?3:claimed?2:1);
  char open[24];
  const auto languages=Mica::Speech::selected();
  if(choice==Mica::Node::VoiceMode::Legacy)snprintf(open,sizeof(open),"B%s%s",languages.code(),silent?"T":"");
  else snprintf(open,sizeof(open),"B%s%c%c",languages.code(),silent?'T':'V','0'+int(choice));
  if(node.active && node.profiles.custom()){
    const size_t n=strlen(open);
    snprintf(open+n,sizeof(open)-n,"/%u/%lu",unsigned(node.profiles.current),(unsigned long)node.profiles.revision);
  }
  WatchMicIssue issue=pcm?WatchMicIssue::None:WatchMicIssue::Memory;
  bool ok=pcm && !cancelled && (mic=watch_mic_start(issue)) && text(open);
  MDiag::record(MDiag::MicStart,ok?1:0);
  if(!ok && (cancelled || !pcm || mic))MDiag::record(MDiag::MicProblem,cancelled?1:!pcm?14:5);
  uint8_t seq=0;
  VoicePacket::Codec codec;
  unsigned filled=0,overruns=0;
  bool signal=false;
  const uint32_t start=millis();
  uint32_t receivedAt=start;
  noMicSignal=false;
  listeningAt=ok?start:0;
  while (ok && linked() && pressed && !cancelled && !Mica::locked && millis()-start<15000) {
    auto &stereo=pcm->stereo;
    auto &mono=pcm->mono;
    int n=watch_mic_read(stereo+2*filled,480-filled,80);
    // BLE and Wi-Fi can briefly outlive the DMA ring. Never send a partial
    // frame across a gap, and stop on persistent loss instead of hanging.
    if(n==HALO_AUDIO_OVERRUN) {
      filled=0;
      MDiag::record(MDiag::MicOverrun,++overruns);
      if(overruns<=2 && millis()-receivedAt<200)continue;
    }
    if(!n && millis()-receivedAt<200){delay(1);continue;}
    if(n<=0 || n>int(480-filled)){MDiag::record(MDiag::MicProblem,6);ok=false;break;}
    receivedAt=millis();
    signal=signal || watch_mic_signal(stereo+2*filled,n);
    noMicSignal=!signal && receivedAt-start>=1000;
    levels.sample(stereo+2*filled,n);
    filled+=n;
    if (filled!=480) continue;
    filled=0;
    VoicePacket::downsample(mono,stereo);
    amplitude=level(mono,320);
    uint8_t packet[VoicePacket::bytes];
    codec.pack(packet,mono,seq++);
    ok=send(packet,sizeof(packet),55);
    if(ok)++sent;
    else MDiag::record(MDiag::MicProblem,7);
  }
  listeningAt=0;
  if (mic) watch_mic_stop();
  if(pcm){Mica::Portable::wipe(pcm,sizeof(Samples));free(pcm);}
  levels.finish();
  MDiag::record(MDiag::BlePackets,sent);
  const bool empty=ok && !sent && !pressed && linked() && !cancelled && !Mica::locked;
  if(empty)ok=false;
  if(ok && sent>=13 && !signal && !endVoice && linked() && !cancelled && !Mica::locked){
    issue=WatchMicIssue::NoSignal;
    MDiag::record(MDiag::MicProblem,int(issue));ok=false;
  }
  amplitude=0;
  if (ok && linked() && !Mica::locked && !cancelled && !endVoice) {
    expected=0;
    replyUntil=millis()+90000;
    portENTER_CRITICAL(&lock);
    pendingFact={};mayReport=true;
    portEXIT_CRITICAL(&lock);
    // A turn can start during a reconnect, before the normal profile sync.
    // Without the version Pocket cannot tell whether we accept q packets.
    if(voiceGate==VoiceGate::Legacy && trusted && !revokePeer){
      char version[31];
      if(Mica::Portable::announcement(version,sizeof(version)))text(version);
    }
    audioReady=true;
    ok=text("F");
  } else if (linked() && !cancelled) text("Xvoice");
  MDiag::record(MDiag::BleEnd,!linked()?2:Mica::locked?3:cancelled?4:endVoice?5:!ok?6:1);
  pressed=false;
  while (ok && audioReady && linked() && !Mica::locked && !pressed && !cancelled &&
         (endVoice || (replyUntil && !Mica::due(millis(),replyUntil))) && !Mica::due(millis(),start+105000)) {
    portENTER_CRITICAL(&lock);
    const auto query=pendingFact;
    pendingFact={};
    portEXIT_CRITICAL(&lock);
    if(query.token) {
      char answer[161];
      if(!query.format(answer,time(nullptr)) || !text(answer)){ok=false;break;}
    }
    char choice[11];
    if (Mica::approval.response(true,millis(),choice) && !text(choice)) {ok=false;break;}
    if (endVoice && (!speaker || !xStreamBufferBytesAvailable(speaker))) { delay(80); break; }
    if (speaker && !speaking && xStreamBufferBytesAvailable(speaker) && millis()-rxTime>500) speaking=true;
    if (speaker && speaking && millis()-rxTime>6000 && !xStreamBufferBytesAvailable(speaker)) break;
    delay(20);
  }
  MDiag::record(MDiag::BleReply,!ok?6:!linked()?2:Mica::locked?3:cancelled?4:endVoice?1:pressed?5:7);
  const bool timedOut=ok && !cancelled && !pressed && !endVoice && linked() && !Mica::locked;
  replyUntil=0;
  audioReady=false;
  Mica::approval.clear(true);
  while (writing) delay(1);
  if ((cancelled || pressed || timedOut) && linked()) text("I");
  speaking=false;
  if (claimed) watch_audio_release(play);
  if (speaker) { vStreamBufferDelete(speaker); speaker=nullptr; }
  free(buffer);
  if(timedOut)caption(tr({"No reply · check Pocket chat","Sin respuesta · mira el chat de Pocket",
    "Sense resposta · mira el xat de Pocket","Nessuna risposta · guarda la chat"}));
  else if (!ok && !cancelled) {
    if(empty)missedPress();
    else if(!mic || issue==WatchMicIssue::NoSignal)caption(watch_mic_hint(issue),true);
    else caption(tr({"Audio interrupted. Retry","Audio interrumpido. Reintenta","Àudio interromput. Torna-hi","Audio interrotto. Riprova"}),true);
  }
  amplitude=0;
  recording=false;
#if defined(ARDUINO_ARCH_ESP32) && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
  if(external){vTaskDeleteWithCaps(nullptr);return;}
#else
  (void)external;
#endif
  vTaskDelete(nullptr);
}

bool launchVoice(){
#if defined(ARDUINO_ARCH_ESP32) && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
  // Leave the internal heap for I2S DMA. This worker only handles the
  // live stream. Flash/NVS operations belong to the main and node tasks.
  TaskHandle_t task=nullptr;
  if(xTaskCreatePinnedToCoreWithCaps(voice,"ble_voice",8192,&recording,3,&task,0,
                                    MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS)return true;
#endif
  return xTaskCreatePinnedToCore(voice,"ble_voice",6144,nullptr,3,nullptr,0)==pdPASS;
}
}
namespace Lan {
uint32_t claim(){
  uint16_t empty=BLE_HS_CONN_HANDLE_NONE;
  if(!wanted || !initialized || !synced || !resuming || !allowedPeer.valid() || revokePeer ||
     recording || exporting || speaking || audioReady || Studio::busy() ||
     !conn.compare_exchange_strong(empty,localHandle))return 0;
  invalidateBackup();
  voiceGate=VoiceGate::Legacy;
  trusted=true;
  Mica::Connections::dock.live=true;
  mode(Connected);
  return session.load();
}
void release(){
  if(conn!=localHandle)return;
  Mica::Connections::dock.live=false;
  finishSession();
  if(initialized && synced && wanted && !Mica::wifiPending && !Mica::closing){
    ble_gap_adv_stop();
    advertise();
  }
}
int deliver(char *data,uint16_t n){
  if(!n || n>247 || conn!=localHandle || !linked() || revokePeer || Mica::closing)
    return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
  return dispatch(localHandle,data,n);
}
bool report(const void *p,size_t n,uint32_t ticket){
  return trusted && !revokePeer && ticket && ticket==session && Phone::send(p,n,0,true,ticket);
}
}
bool backupReady(){
  return !Mica::Portable::busy() && archiveClient && linked() && !recording && !pressed && !exporting && !audioReady && !speaking &&
         !canExport() && (!Mica::locked || VoiceBackup::background()) && !Mica::wifiPending &&
         Mica::radio==Mica::Radio::Phone && mtu(conn)>=177;
}
uint32_t backupEpoch(){return session.load();}
uint32_t nodePeer(uint8_t peer[7]){
  const auto epoch=session.load();
  if(!trusted || !linked() || revokePeer)return 0;
  portENTER_CRITICAL(&lock);
  const auto bond=allowedPeer;
  portEXIT_CRITICAL(&lock);
  if(!bond.valid() || !trusted || !linked() || session!=epoch)return 0;
  peer[0]=bond.type;
  memcpy(peer+1,bond.address,6);
  return epoch;
}
bool nodeSend(const void *p,size_t n,uint32_t epoch){
  return epoch && epoch==session && trusted && !revokePeer && !Mica::locked && n<=172 &&
    send(p,n,500,false,epoch);
}
bool backupSend(const void *p,unsigned n,uint32_t epoch){
  return epoch && epoch==session.load() && backupReady() && send(p,n,1200,VoiceBackup::background(),epoch);
}
Snapshot snapshot() {
  portENTER_CRITICAL(&lock);
  Snapshot s=state;
  portEXIT_CRITICAL(&lock);
  s.local=conn==localHandle && linked();
  s.access=canExport();
  s.permanent=persistent;
  s.resuming=resuming;
  s.saveFailed=saveFailed;
  s.forgetting=forget;
  s.session=session;
  s.streaming=recording;
  s.transferring=exporting || VoiceBackup::busyPhone();
  s.level=amplitude;
  s.answering=audioReady;
  s.chatReply=spokenTurn.visible();
  s.speaking=speaking;
  s.listeningAt=listeningAt;
  s.noMicSignal=s.listeningAt && noMicSignal;
  s.voiceGate=voiceGate.load();
  return s;
}
void refreshWeather() { forecastWanted=true; }
void enable(bool on) {
  if(on && !persistent)resuming=false;  // an explicit pairing window
  wanted=on;
}
// Unlike shutdown and temporary Wi-Fi operations, this is a user choice.
void standalone(){
  wanted=false;trusted=false;stopOnBoot=true;revokePeer=true;
}
void permanent(bool on,uint32_t ticket){
  if(!on){trusted=false;revokePeer=true;return;}
  if(ticket && ticket==session && linked() && !Mica::locked)grantSession=ticket;
}
bool alwaysOn(){return persistent && !revokePeer;}
Mica::Connections::Mobile mobile(){
  using Mica::Connections::Mobile;
  if(!wanted || stopOnBoot || forget)return Mobile::Off;
  if(linked())return Mobile::Linked;
  if(conn!=BLE_HS_CONN_HANDLE_NONE || (!persistent && !resuming))return Mobile::Pairing;
  return Mobile::Waiting;
}
void eraseBonds() {
  MDiag::log.set(false);
  Mica::Conversation::journal.clear(Mica::Conversation::standalone);
  standalone();VoiceBackup::action(VoiceBackup::ForgetPhone);forget=true;wanted=true;
}
void decline(uint32_t call) {
  if (linked() && !Mica::locked && call) {
    rejecting=call;
    Mica::withdrawCall(call);
  }
}
void cancel() { Mica::approval.clear(true); cancelled=true; pressed=false; replyUntil=0; caption(""); }
void allowNotes(bool on) { permissionUntil=millis()+600000; permission=on && linked() && !Mica::locked; }
void talk(bool down) {
  const auto gate=voiceGate.load();
  if(!down && !recording && pressed.exchange(false)){
    if(linked() && !Mica::locked)missedPress();
    return;
  }
  if(down && !recording)caption("");
  if(down && !recording && gate>VoiceGate::Ready){
    MDiag::record(MDiag::VoiceGate,int(gate));
    pressed=false;
    return;
  }
  pressed=down && linked();
}
static void pollDiagnostics(){
  // Diagnostics never interrupt recording, alarm acknowledgement, a file,
  // calendar transaction or an archive. Recheck the epoch before notifying.
  if(MDiag::log.pending && !recording && !pressed && !exporting && !audioReady && !speaking &&
      !Studio::busy() && !VoiceBackup::busyPhone()){
    const uint32_t epoch=(Mica::locked || Mica::closing || !trusted || revokePeer || !linked())?0:session.load();
    uint8_t diag[MDiag::maxBytes];
    auto n=MDiag::log.reply(diag,epoch);
    if(n && trusted && !revokePeer && send(diag,n,0,false,epoch) && n>MDiag::header)MDiag::log.lastRead=millis();
  }
}
static void pollVoice() {
  // A file transfer must never queue a microphone start for later. Give
  // the user a reason and require a new, explicit press when it finishes.
  if(pressed && !recording && (Studio::busy() || exporting || VoiceBackup::busyPhone())){
    MDiag::record(MDiag::Rejected,7);pressed=false;
    caption(tr({"Finish the transfer first","Espera a que acabe la transferencia",
      "Espera que acabi la transferència","Attendi la fine del trasferimento"}),true);
  }
  pollDiagnostics();
  if (pressed && !recording && !exporting && !Mica::locked) {
    if (mtu(conn)<VoicePacket::bytes+3) {
      MDiag::record(MDiag::Rejected,8);pressed=false;
      caption(tr({"Reconnect Bluetooth · MTU < 168","Reconecta Bluetooth · MTU < 168",
        "Reconnecta el Bluetooth · MTU < 168","Ricollega Bluetooth · MTU < 168"}),true);
      return;
    }
    cancelled=false;
    endVoice=false;
    Mica::answer.clear();
    spokenTurn.reset();
    recording=true;
    caption("");
    if (!launchVoice()) {
      MDiag::record(MDiag::Rejected,9);
      pressed=false;
      recording=false;
      caption(tr({"Low memory. Finish transfers","Falta memoria. Acaba las transferencias",
        "Falta memòria. Acaba les transferències","Memoria insufficiente. Termina i trasferimenti"}),true);
    }
  }
}
void poll() {
  pollPeer();
  pollLanguages();
  auto &alerts=Mica::WristAlerts::channel;
  alerts.session(linked() && trusted && !Mica::locked && !revokePeer && !Mica::closing?session.load():0);
  const auto &dock=Mica::Connections::dock;
  const bool automatic=Mica::Connections::automatic() || (dock.powered && dock.authorized);
  Lan::tick(allowedPeer,session.load(),trusted && linked() && !revokePeer,
            wanted && resuming && initialized && synced && !forget && !stopOnBoot && !revokePeer &&
            !Mica::wifiPending && !Mica::closing && !Mica::otaPending && Mica::radio==Mica::Radio::Phone);
  static bool wasAutomatic=false;
  static uint32_t retry;
  if(automatic && resuming && !Mica::closing && !revokePeer &&
      (!wasAutomatic || (retry && Mica::due(millis(),retry))))wanted=true;
  if(wanted || !automatic || !resuming)retry=0;
  wasAutomatic=automatic;
  if (Mica::radio!=Mica::Radio::Phone) {
    if (!wanted || Mica::wifiPending || Mica::Connections::working || Mica::radio==Mica::Radio::Scan || Mica::radio==Mica::Radio::Test ||
        Mica::radio==Mica::Radio::Voice || Mica::radio==Mica::Radio::Home || Mica::radio==Mica::Radio::Backup ||
        Mica::radio==Mica::Radio::Update || Mica::radio==Mica::Radio::Catalogue) return;
    if (!Mica::acquire(Mica::Radio::Phone)) {
      if (Mica::radio!=Mica::Radio::Sync && !persistent && !(automatic && resuming)) { wanted=false; mode(Busy); }
      return;
    }
    started=millis();
    forecastEnabled=forecastWanted=profileWanted=false;
    forecastNonce=forecastNext=0;
    mode(Starting);
    if (!start()) {
      wanted=false;
      if(forget.exchange(false))saveFailed=true;
      if(automatic && resuming)retry=(millis()+30000)|1;
      mode(Error);Mica::release();
    }
    return;
  }
  if (forget && synced) {
    Mica::Wake::shared.disconnect(true);
    if(ble_store_clear())saveFailed=true;
    wanted=false;
    forget=false;
  }
  const auto pending=conn.load();
  if(pending!=localHandle && pending!=BLE_HS_CONN_HANDLE_NONE && !linked() && Mica::due(millis(),handshakeAt+65000)){
    MDiag::record(MDiag::HandshakeTimeout);
    // A client which disappeared before CCC subscription must not own
    // the only connection slot indefinitely.
    handshakeAt=millis();
    ble_gap_terminate(pending,BLE_ERR_REM_USER_CONN_TERM);
  }
  if (!persistent && !(automatic && resuming) && !linked() && millis()-started>180000) wanted=false;
  if (Mica::locked && recording) cancel();
  if (Mica::locked || (permission && Mica::due(millis(),permissionUntil))) permission=false;
  if (!wanted || Mica::wifiPending) {
    if(!wanted && automatic && resuming && !Mica::closing && !revokePeer && !retry)
      retry=(millis()+30000)|1;
    Studio::cancel(Studio::Link::Phone);
    Mica::Wake::shared.disconnect();
    permission=pressed=false;
    endVoice=true;
    // The automatic station may be borrowing the current Phone slot.
    // Keep ownership until its worker has yielded to this handover.
    if (recording || exporting || VoiceBackup::busyPhone() || Mica::Connections::working) return;
    if (initialized) {
      if (conn!=localHandle && conn!=BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM);
      if (synced) ble_gap_adv_stop();
      nimble_port_stop();
      Ancs::end();
      nimble_port_deinit();
      agendaBatch.discard();recheckAgenda=false;
      Mica::clearCards(false);
      Mica::clearCards(true);
    }
    invalidateBackup();
    initialized=false;
    synced=secure=subscribed=trusted=displayWanted=false;
    conn=BLE_HS_CONN_HANDLE_NONE;
    mode(Off);
    Mica::release();
    return;
  }
  if (!linked()) return;
  started=millis();
  mode(Connected);
  {
    char packet[Mica::Wake::replySize];bool urgent=false;
    if(Mica::Wake::shared.response(packet,millis(),urgent) && !send(packet,strlen(packet),20,urgent))
      Mica::Wake::shared.resend();
  }
  if (!Mica::locked && !recording && !exporting) {
    char packet[Studio::replySize];
    if(Studio::response(Studio::Link::Phone,packet)) {
      if(!text(packet))Studio::cancel(Studio::Link::Phone);
      else if(packet[9]=='+')profileWanted=true;
    }
  }
  const bool locked=Mica::locked;
  if(locked!=previousLock){
    previousLock=locked;
    if(pocket())displayWanted=true;
  }
  if (locked) recheckAgenda=true;
  else if (!recording && !exporting && recheckAgenda.exchange(false)) text("C?");
  if ((!locked || pocket()) && !recording && !exporting) {
    const auto epoch=session.load();
    const bool profile=profileWanted.exchange(false);
    static uint32_t reportedTo;
    static char lastSleep[6];
    static int lastCover=-1,lastLanguages=-1;
    char sleep[6];
    describeSleep(sleep);
    const int cover=Mica::Screen::coverToSleep?1:0;
    const int languages=Mica::Speech::preference.load();
    if(displayWanted.exchange(false) || profile || (reportedTo==epoch && lastSleep[0] &&
       (strcmp(lastSleep,sleep) || lastCover!=cover || (!locked && trusted && !revokePeer && lastLanguages!=languages)))){
      char packet[24];
      describeDisplay(packet,pocket());
      if(!locked && trusted && !revokePeer){
        const char codes[]={'S','5',char('0'+languages/10),char('0'+languages%10)};
        if(send(codes,sizeof(codes),140,false,epoch))lastLanguages=languages;
        else displayWanted=true;
      }
      // S3 is the firmware announcement. S4 precedes the unchanged S2/S1 pair.
      if(send(cover?"S41":"S40",3,140,pocket(),epoch))lastCover=cover;
      else displayWanted=true;
      if(send(sleep,strlen(sleep),140,pocket(),epoch)){
        memcpy(lastSleep,sleep,sizeof(sleep));
        reportedTo=epoch;
      }else displayWanted=true;
      if(!send(packet,strlen(packet),140,pocket(),epoch))displayWanted=true;
    }
    if(profile){
      char packet[31];
      // An authenticated profile refresh advertises the installed serial.
      // No automatic download, permission request or flash transaction.
      if(!locked && trusted && !revokePeer)send(":H1",3,140,false,epoch);
      if(!locked && trusted && !revokePeer && Mica::Portable::announcement(packet,sizeof(packet))){
        send(packet,strlen(packet),140,false,epoch);
      }
      if(!locked)text("C:96");
      Mica::packAppearance(packet,Mica::options(),uint8_t(watch_language()));
      if(!send(packet,strlen(packet),140,pocket(),epoch))profileWanted=true;
    }
  }
  if (forecastNonce && millis()-forecastStart>60000) {
    forecastNonce=0;
    Mica::sync=Mica::Sync::WeatherFailed;
  }
  if (!Mica::Connections::preferWifi() && !Mica::locked && !recording && !exporting && !forecastNonce && (forecastWanted.exchange(false) ||
      (forecastEnabled && forecastNext && Mica::due(millis(),forecastNext)))) {
    const auto prefs=Mica::options();
    forecastNext=millis()+(prefs.economy?3:1)*3600000;
    if (!prefs.useWeather || !forecastEnabled) {
      text(prefs.useWeather?"W?":"W-");
      forecastEnabled=false;
    } else {
      forecastStart=millis();
      forecastNonce=(esp_random()&0x7fffffffu)|1u;
      char packet[52];
      snprintf(packet,sizeof(packet),"W%lu,%ld,%ld",(unsigned long)forecastNonce.load(),
          (long)prefs.latE4,(long)prefs.lonE4);
      Mica::sync=Mica::Sync::Forecast;
      if (!text(packet)) {forecastNonce=0;Mica::sync=Mica::Sync::WeatherFailed;}
    }
  }
  Mica::WristAlerts::Packet action;
  if(alerts.take(action)){
    if(!nodeSend(action.bytes,action.n,action.epoch))alerts.failed(action);
    Mica::Portable::wipe(action.bytes,action.n);
  }
  const uint32_t id=rejecting.exchange(0);
  Ancs::poll(id&0x80000000u ? id : 0);
  if (id && !(id&0x80000000u)) {
    char cmd[16];
    snprintf(cmd,sizeof(cmd),"R%lu",(unsigned long)id);
    text(cmd);
  }
  pollVoice();
}
}
