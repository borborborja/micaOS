#pragma once
#include "src/facts.h"

// The host copies finite records at this boundary. No access to host devices,
// filesystem, sockets, secrets or JS callbacks is imported by the WASM guest.
namespace Live {
static char feedback[161],choice[11];
static uint32_t questionAt;
static bool mayReport;
}
namespace Mica { int batteryPercent(){return -1;} }

// Audio stays in the browser. The guest owns the watch buttons, clip list,
// cursor and marks, and advances only by the frames actually captured.
API(webNoteRoom) uint32_t webNoteRoom(){return Demo::freeFrames();}
// A deliberate soft restart or design import keeps notes in the same tab.
// Rebuild the guest index from the host's captured, finite set of WAV files.
// No file data or metadata is serialized into MWEB1.
API(webNoteDate) uint32_t webNoteDate(unsigned i){return recordings_clip(i).utc;}
API(webRestoreNote) bool webRestoreNote(unsigned id,unsigned frames,uint32_t utc,unsigned kind){
  using namespace Demo;
  if(!id || id==UINT32_MAX || !frames || kind>=REC_TYPES || n>=12 || recstate!=RecordingState::Idle ||
     frames>freeFrames() || (n && id>=library[n-1].id))return false;
  library[n++]={id,frames,utc,uint8_t(kind)};
  nextId=max(nextId,id+1);return true;
}
API(webNotePauseLimit) uint32_t webNotePauseLimit(){return recordingPauseLimitMs;}
API(webNoteStart) bool webNoteStart(){
  if(!recShown || dp_locked || ringing || Mica::closing || !recordings_start(rec_kind))return false;
  rec_selected=0;return true;
}
API(webNoteReady) bool webNoteReady(){
  if(recstate!=RecordingState::Starting || !recShown || dp_locked || ringing || Mica::closing)return false;
  Demo::startedAt=uint32_t(hostTime);recstate=RecordingState::Recording;return true;
}
API(webNoteStop) void webNoteStop(){recordings_stop();}
API(webNotePause) bool webNotePause(bool pause){
  if(dp_locked || !recShown || ringing || Mica::closing)return false;
  Demo::level=0;
  return recordings_pause(pause);
}
API(webNoteMark) void webNoteMark(){if(!dp_locked && recShown)recordings_mark();}
API(webNoteAudio) bool webNoteAudio(unsigned frames,unsigned peak){
  if(recstate!=RecordingState::Recording || dp_locked || recordPaused || !frames ||
     frames>1920 || frames>Demo::freeFrames())return false;
  Demo::level=min(peak,32767u);
  recordPosition+=frames;return true;
}
API(webNoteSeek) uint32_t webNoteSeek(){auto pos=Demo::seek;Demo::seek=UINT32_MAX;return pos;}
API(webNoteProgress) void webNoteProgress(uint32_t pos,unsigned peak){
  if(recstate!=RecordingState::Playing || Demo::seek!=UINT32_MAX)return;
  recordPosition=min(recordings_clip(rec_selected).frames,pos);
  Demo::level=min(peak,32767u);
}

API(webSync) void webSync(uint32_t epoch) {
  if(Mica::validTime(epoch)){hostTime=epoch;Demo::elapsed=0;fc_check=true;}
}
API(webAwake) void webAwake(){
  pw_active_us=esp_timer_get_time();
  if(pw_mode!=PW_ACTIVE && !dp_locked)pw_cmd_wake=true;
}
API(webRevision) uint32_t webRevision(){return Studio::revision();}
API(webLoad) bool webLoad(unsigned i,unsigned n) {
  if(i>=Studio::storageSlots || n>sizeof(Live::bytes) || n<=Studio::Files::header)return false;
  const auto header=Studio::Files::prefix(Live::bytes);
  if(n<=header || !Studio::Files::validSize(i,n-header))return false;
  Studio::Files::disk[i].assign(Live::bytes,Live::bytes+n);
  Casa::wipe(Live::bytes,n);
  return true;
}
API(webHome) int webHome(){return Studio::homeSlot();}
API(webHomePage) int webHomePage(){return House::live?House::live->page:-1;}
API(webHomeId) uint32_t webHomeId(){
  using namespace Casa::Web;
  return current(seq)?seq:0;
}
API(webHomeTask) int webHomeTask(){
  using namespace Casa;
  using namespace Casa::Web;
  if(!current(seq))return 0;
  if(stream)return 100+int(stream->tile);
  if(status.stage==Stage::Acting)return (desired?20:10)+status.changed;
  return status.stage==Stage::Loading?1:0;
}
API(webValue) bool webValue(uint32_t id,unsigned tile,int issue,int power){
  using namespace Casa;
  using namespace Casa::Web;
  if(!current(id) || stream || tile>=view.count || view.tiles[tile].camera() ||
     (status.stage!=Stage::Loading && (status.stage!=Stage::Acting || int(tile)!=status.changed)) ||
     issue<0 || issue>int(Issue::BadVideo) || power< -1 || power>1)return false;
  auto &v=status.values[tile];
  const auto *raw=reinterpret_cast<const char *>(Live::bytes);
  Live::bytes[sizeof(v.text)-1]=Live::bytes[sizeof(v.text)+sizeof(v.unit)-1]=0;
  strlcpy(v.text,raw,sizeof(v.text));strlcpy(v.unit,raw+sizeof(v.text),sizeof(v.unit));
  v.issue=Issue(issue);v.power=issue?-1:int8_t(power);v.at=millis();
  if(status.stage==Stage::Loading)++status.done;
  return true;
}
API(webDone) void webDone(uint32_t id,int issue) {
  using namespace Casa;
  using namespace Casa::Web;
  if(!current(id) || issue<0 || issue>int(Issue::BadVideo))return;
  if(stream || issue)finish(Issue(issue));
  else {status.stage=Stage::Ready;status.done=view.count;status.issue=Issue::Ok;since=millis();}
}
API(webStill) void webStill(uint32_t id){
  using namespace Casa::Web;
  if(current(id) && stream){stream->fallback=true;jpeg.reset();}
}
// Feed one block, stopping at an image boundary. Positive results count the
// bytes consumed through EOI. Zero means the whole block was consumed.
API(webFeed) int webFeed(uint32_t id,unsigned n){
  using namespace Casa;
  using namespace Casa::Web;
  if(!current(id) || !stream || stream->ended() || n>sizeof(Live::bytes))return -16;
  if(jpeg.step==Video::Framer::End)jpeg.reset();
  for(unsigned i=0;i<n;++i)switch(jpeg.feed(Live::bytes[i])){
    case Video::Part::Large:return -10;
    case Video::Part::Invalid:return -18;
    case Video::Part::Complete:return int(i+1);
    default:break;
  }
  return 0;
}
API(webJPEG) const uint8_t *webJPEG(){return Casa::Web::jpeg.jpeg;}
API(webBytes) unsigned webBytes(){return Casa::Web::jpeg.count;}
API(webDimensions) uint32_t webDimensions(){
  auto &f=Casa::Web::jpeg;
  unsigned round=(1u<<f.shift)-1u;
  return (((f.width+round)>>f.shift)<<16)|((f.height+round)>>f.shift);
}
API(webPlane) uint16_t *webPlane(uint32_t id){
  using namespace Casa::Web;
  auto *buffer=current(id) && stream?stream->write():nullptr;
  return buffer?buffer->pixels:nullptr;
}
API(webSubmit) bool webSubmit(uint32_t id,bool still){
  using namespace Casa::Web;
  uint32_t dims=webDimensions();
  unsigned w=dims>>16,h=dims&65535u;
  if(!webPlane(id) || !w || !h || w>480 || h>480 || w*h>Casa::Video::maxPixels)return false;
  stream->submit(w,h,still);return true;
}
API(webCancelHome) void webCancelHome(){
  if(House::live){House::live->wifi.cancel();House::live->confirming=false;House::stopVideo();}
  Casa::cancel();
}

API(webIntent) unsigned webIntent(){
  const auto &p=Phone::sample;
  if(!assistantShown || dp_locked || ringing || pw_mode!=PW_ACTIVE || Mica::closing)return 0;
  return p.listeningAt?2:p.streaming?3:1;
}
API(webTalk) bool webTalk(bool on){
  if(!webIntent() || (on && !assistant_mobile() && !WatchClaw::active()))return false;
  if(on && (Mica::approval.view().token || assistantSettings || answerView.active()))return false;
  if(WatchClaw::active())WatchClaw::push(on);
  Phone::talk(on);webAwake();return true;
}
// A keyboard turn enters the same response reader without a microphone event.
API(webQuestion) bool webQuestion(){
  if(webIntent()!=1 || Mica::approval.view().token || assistantSettings || answerView.active())return false;
  auto &p=Phone::sample;
  Mica::answer.clear();
  p.listeningAt=p.level=0;
  p.speaking=false;
  p.streaming=p.answering=true;
  Live::mayReport=false;
  webAwake();
  return true;
}
API(webReadReply) void webReadReply(){
  if(webIntent()==1 && !Mica::approval.view().token && !assistantSettings && Mica::answer.ready())
    answerView.open();
}
API(webLevel) void webLevel(unsigned level){Phone::sample.level=min(level,32767u);}
API(webEnd) void webEnd(bool clear){
  auto &p=Phone::sample;
  p.speaking=p.streaming=p.answering=false;
  p.listeningAt=p.level=0;
  pressing=pressBoot=bootLatched=false;
  bootVoice=BootVoice::Off;
  WatchClaw::push(false);
  Mica::approval.clear(true);
  Live::mayReport=false;
  if(clear){p.status[0]=0;Mica::answer.clear();answerView.close();}
}
API(webMessage) bool webMessage(int kind,unsigned n){
  if(n>1841 || !webIntent())return false;
  auto &p=Phone::sample;
  auto *b=Live::bytes;
  switch(kind) {
    case 'U':case 'A':case 'E':
      if(n>=sizeof(p.status) || (n && !Mica::cleanText(b,n)))return false;
      memcpy(p.status,b,n);p.status[n]=0;
      if(kind=='U'){Mica::answer.clear();Live::questionAt=millis();}
      Live::mayReport=kind=='U' && n;
      return true;
    case 'W':p.answering=true;return true;
    case 'V':p.speaking=true;p.answering=false;return true;
    case 'X':p.speaking=false;p.answering=false;return true;
    case 'Z':return Mica::answer.part(b,n);
    case 'J':return Mica::approval.receive(true,b,n,millis());
    default:return false;
  }
}
API(webChoice) const char *webChoice(){
  return Mica::approval.response(true,millis(),Live::choice)?Live::choice+1:nullptr;
}
API(webFact) const char *webFact(){
  Mica::Fact q;
  if(!Live::mayReport || millis()-Live::questionAt>=7000)return nullptr;
  Live::mayReport=false;
  return q.parse(Live::bytes,9) && q.format(Live::feedback,hostTime)?Live::feedback+1:nullptr;
}
// Reuse the board codec for an opt-in Pocket-compatible voice relay.
// The 20 ms frames are 16 kHz IMA ADPCM on BLE and mono 24 kHz PCM at
// the TLS bridge. This scratch area is separate from all Studio files.
#include "src/voice_packet.h"
namespace Live {
static VoicePacket::Codec encoder;
static int16_t pcm[480],narrow[320];
static uint8_t adpcm[VoicePacket::bytes];
}
API(webResetAudio) void webResetAudio(){
  Live::encoder={};
  memset(Live::pcm,0,sizeof(Live::pcm));
  memset(Live::narrow,0,sizeof(Live::narrow));
  memset(Live::adpcm,0,sizeof(Live::adpcm));
}
API(webPCM) int16_t *webPCM(){return Live::pcm;}
API(webADPCM) uint8_t *webADPCM(){return Live::adpcm;}
API(webDecode) bool webDecode(unsigned seq){
  using namespace Live;
  VoicePacket::Codec decoder;
  if(adpcm[0]!='V' || adpcm[1]!=uint8_t(seq) || !decoder.unpack(narrow,adpcm))return false;
  VoicePacket::upsample(pcm,narrow);
  return true;
}
API(webEncode) void webEncode(unsigned seq){
  using namespace Live;
  for(unsigned i=0;i<160;i++){
    const int a=pcm[3*i],b=pcm[3*i+1],c=pcm[3*i+2];
    narrow[i*2]=(2*a+b)/3;
    narrow[i*2+1]=(2*c+b)/3;
  }
  encoder.pack(adpcm,narrow,uint8_t(seq));adpcm[0]='P';
}
