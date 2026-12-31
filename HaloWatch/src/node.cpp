#include "node.h"
#if defined(ARDUINO_ARCH_ESP32) || defined(MICA_NODE_TEST)
#include "node_gateway.h"
#include "conversation.h"
#include "diagnosis.h"
#include "node_ws.h"
#include "device.h"
#include "phone.h"
#include "tls_space.h"
#include "text_wire.h"
#include "watch_audio.h"
#include <Preferences.h>
#include <atomic>
#include <mutex>
#include <new>

namespace Mica::Node {
namespace {
constexpr char space[]="mica-node";
constexpr char key[]="binding";
constexpr char voiceKey[]="voice";
constexpr char agentsKey[]="agents";
// Keep the identity blob byte-for-byte compatible with earlier releases.
// A change of gateway, identity or paired phone must not inherit consent
// to send audio to the previous server.
struct VoiceProfile {
  char url[MaxURL]={},device[65]={};
  uint8_t peer[7]={};
  VoiceMode mode=VoiceMode::Legacy;
  VoiceProfile()=default;
  VoiceProfile(const Binding &link,VoiceMode choice):mode(choice){
    strcpy(url,link.current.url);
    strcpy(device,link.device.id);
    memcpy(peer,link.current.peer,sizeof(peer));
  }
  bool matches(const Binding &link) const {
    return link.current.paired() &&
      !strncmp(url,link.current.url,sizeof(url)) && !strncmp(device,link.device.id,sizeof(device)) &&
      !memcmp(peer,link.current.peer,sizeof(peer));
  }
};
struct Destinations {
  VoiceProfile owner;
  Agents::Profiles profiles;
};
constexpr size_t queueSize=4;
struct Line {uint32_t epoch=0;char text[MaxLine]={};};

// SPSC queue. NimBLE never signs, parses JSON, writes NVS or waits on TLS.
struct Mail {
  Fragments frames;
  Line incoming[queueSize];
  std::atomic<uint8_t> in{0},out{0};
  std::atomic<bool> wanted{false},reviewing{false};
  std::atomic<bool> hold{false},speak{false},startMic{false},cancelMic{false};
  std::mutex guard;
  Status screen;
  Action command=Action::None;
  uint32_t review=0;
  char question[MaxQuestion+1]={},response[MaxAnswer]={};
};
Mail *mail;
bool save(const Record &record){
  Preferences store;
  if(closing || !store.begin(space,false))return false;
  const bool ok=store.putBytes(key,&record,sizeof(record))==sizeof(record);
  if(ok && !record.node[0] && store.isKey(voiceKey))store.remove(voiceKey);
  if(ok && !record.node[0] && store.isKey(agentsKey))store.remove(agentsKey);
  store.end();
  return ok;
}
void *jsonAlloc(size_t n){
  return TLS::nodeOwner.load()==xTaskGetCurrentTaskHandle()?ps_malloc(n):malloc(n);
}
bool send(const char *text,uint32_t epoch){
  size_t n=strlen(text);
  if(!n || n>=MaxLine)return false;
  uint8_t packet[172]={'#'};
  unsigned seq=0;
  while(n){
    auto part=n<170?n:170;
    packet[1]=uint8_t(seq++ | (n==part?128:0));
    memcpy(packet+2,text,part);
    const bool ok=Phone::nodeSend(packet,part+2,epoch);
    sodium_memzero(packet+2,part);
    if(!ok)return false;
    n-=part;
    text+=part;
  }
  return true;
}
const char *name(Phase phase){
  switch(phase){
    case Phase::Empty:return "empty";
    case Phase::Review:return "review";
    case Phase::Paused:return "paused";
    case Phase::Connecting:return "connect";
    case Phase::Approval:return "approval";
    case Phase::Online:return "online";
    case Phase::NodeOnly:return "node";
    case Phase::Refused:return "denied";
    case Phase::Storage:return "storage";
    case Phase::Expired:return "expired";
    case Phase::Clock:return "clock";
    case Phase::Certificate:return "tls";
    case Phase::Interrupted:return "stopped";
    case Phase::Fault:return "error";
    default:return "waiting";
  }
}
struct Worker {
  Binding link{save};
  Gateway<SecureSocket> node{Channel::Node},chat{Channel::Chat};
  Phase phase=Phase::Empty;
  Route route=Route::Offline;
  uint8_t peer[7]={};
  uint32_t epoch=0,lastRetry=0,delayMs=0,turn=0,started=0;
  bool prevLock=false;
  int observedPhase=-1,observedRoute=-1,observedVoice=-1;
  Clip *clip=nullptr;
  PcmClip pcm;
  Realtime realtime;
  Dictation speech;
  Voice voice=Voice::Idle;
  WatchMicIssue micIssue=WatchMicIssue::None;
  VoiceMode mode=VoiceMode::Legacy;
  Agents::Profiles profiles;
  Speech::Languages inputLanguages;
  bool voiceTurn=false,noMicSignal=false,published=false;
  uint16_t level=0;
  int16_t stereo[960]={};
  char scratch[MaxLine]={},packet[MaxLine]={},input[MaxQuestion+1]={},response[MaxAnswer]={};

  bool owns() const {return epoch && !locked && (!link.shown().url[0] || !memcmp(peer,link.shown().peer,7));}
  void targets(){
    // All agent IDs have a restricted ASCII alphabet. Emit no credentials
    // or chat text here, and keep the extension optional for old clients.
    const size_t n=strlen(packet);
    if(n && packet[n-1]=='}' && link.current.paired() && !link.review)
      snprintf(packet+n-1,sizeof(packet)-n+1,",\"agents\":{\"a\":\"%s\",\"b\":\"%s\",\"c\":\"%s\",\"provider\":%u,"
        "\"alternate\":%lu,\"current\":%u,\"revision\":%lu}}",profiles.first,profiles.second,profiles.third,
        unsigned(profiles.provider),(unsigned long)profiles.alternate,unsigned(profiles.current),(unsigned long)profiles.revision);
  }
  void state(){
    if(!epoch || locked)return;
    if(!owns()){send("{\"op\":\"state\",\"phase\":\"other\"}",epoch);return;}
    const auto &r=link.shown();
    snprintf(packet,sizeof(packet),"{\"op\":\"state\",\"phase\":\"%s\",\"ticket\":%lu,\"id\":\"%s\","
      "\"url\":\"%s\",\"enabled\":%s,\"route\":\"%s\",\"setup\":%s,\"chat\":%s,\"voice\":%u}",
      name(phase),(unsigned long)link.ticket,r.url[0]?link.device.id:"",r.url,r.enabled?"true":"false",
      route==Route::Pocket?"pocket":route==Route::Wifi?"wifi":"none",
      link.review?"true":"false",r.chat[0]?"true":"false",unsigned(mode));
    targets();
    send(packet,epoch);
  }
  void screen(){
    if(MDiag::log.enabled){
      if(observedPhase!=int(phase))MDiag::record(MDiag::NodePhase,observedPhase=int(phase));
      if(observedRoute!=int(route))MDiag::record(MDiag::NodeRoute,observedRoute=int(route));
      if(observedVoice!=int(voice))MDiag::record(MDiag::NodeVoice,observedVoice=int(voice));
    }
    Status s;
    s.phase=phase;s.review=link.waiting()?link.review:0;
    s.paired=link.current.node[0];s.active=link.selected().enabled;
    s.pocket=route==Route::Pocket;
    s.chat=(s.pocket?link.chatUp:node.ready() && link.current.chat[0]) && !locked;
    s.thinking=turn!=0 || voice==Voice::Opening || voice==Voice::Recording;
    if(turn && !locked && voice!=Voice::Synthesizing)s.task=chat.activity.current;
    s.voice=voice;s.level=level;s.voiceMode=mode;s.micIssue=micIssue;
    s.noMicSignal=voice==Voice::Recording && noMicSignal;
    if(s.active && s.paired)s.profiles=profiles;
    Endpoint endpoint;
    if(endpoint.parse(link.shown().url)){
      if(endpoint.port==443)strcpy(s.host,endpoint.host);
      else snprintf(s.host,sizeof(s.host),"%s:%u",endpoint.host,unsigned(endpoint.port));
    }
    snprintf(s.fingerprint,sizeof(s.fingerprint),"%.8s",link.device.id);
    std::lock_guard<std::mutex> hold(mail->guard);
    s.thinking|=*mail->question || mail->startMic;
    s.reply=mail->response[0];
    mail->screen=s;
    mail->reviewing=s.review!=0;
  }
  void clearClip(){
    if(clip){sodium_memzero(clip,sizeof(Clip));free(clip);clip=nullptr;}
    if(pcm.data){void *block=pcm.data;pcm.clear();free(block);}
  }
  bool voiceAllowed(){
    return !closing && !locked && !mail->cancelMic && choose()==Route::Wifi;
  }
  void record(){
    if(turn || !mail->hold || !voiceAllowed() || !node.ready() || !link.current.chat[0]){
      MDiag::record(MDiag::Rejected,turn?6:!mail->hold?13:11);return;
    }
    MDiag::record(MDiag::NodeVoiceMode,int(mode));
    if(mode==VoiceMode::Android || profiles.viaPhone()){
      mail->hold=false;voice=Voice::NeedPhone;return;
    }
    inputLanguages=Speech::selected();
    voice=Voice::Opening;
    phase=Phase::Online;
    screen();
    const bool live=mode==VoiceMode::Realtime;
    const bool raw=mode==VoiceMode::Note || live;
    void *block=ps_malloc(raw?PcmClip::bytes(live):sizeof(Clip));
    micIssue=block?WatchMicIssue::None:WatchMicIssue::Memory;
    if(!block || !watch_mic_start(micIssue)){
      if(!block)MDiag::record(MDiag::MicProblem,int(micIssue));
      MDiag::record(MDiag::MicStart,0);
      mail->hold=false;free(block);voice=Voice::MicError;return;
    }
    noMicSignal=false;
    voice=Voice::Recording;
    screen();
    bool signal=false;
    MDiag::record(MDiag::MicStart,1);
    MDiag::Levels levels;
    if(raw)pcm.start(static_cast<uint8_t *>(block),live);
    else clip=new(block) Clip{};
    const uint32_t at=millis();
    uint32_t heardAt=at;
    unsigned overruns=0;
    while(mail->hold && voiceAllowed() && !elapsed(millis(),at,voiceSeconds*1000u) &&
          (raw?!pcm.full():clip->used<voiceLimit)){
      int n=watch_mic_read(stereo,480,22);
      if(n==HALO_AUDIO_OVERRUN){
        MDiag::record(MDiag::MicOverrun,++overruns);
        if(overruns<=2 && !elapsed(millis(),heardAt,200))continue;
      }
      if(n<0 || n>480 || (!n && elapsed(millis(),heardAt,200))){
        MDiag::record(MDiag::MicProblem,6);micIssue=WatchMicIssue::Bus;voice=Voice::MicError;break;
      }
      signal=signal || watch_mic_signal(stereo,n);
      noMicSignal=!signal && elapsed(millis(),at,1000);
      levels.sample(stereo,n);
      if(n>0){heardAt=millis();level=raw?pcm.consume(stereo,n):clip->consume(stereo,n);}
      else delay(2);
      screen();
    }
    watch_mic_stop();levels.finish();
    mail->hold=false;
    sodium_memzero(stereo,sizeof(stereo));level=0;
    if(!voiceAllowed() || voice==Voice::MicError || (raw?!pcm.audibleLength():clip->used<voiceRate/4)){
      if(voice!=Voice::MicError)voice=voiceAllowed()?Voice::NoSpeech:Voice::Interrupted;
      clearClip();return;
    }
    if(!signal){
      micIssue=WatchMicIssue::NoSignal;
      MDiag::record(MDiag::MicProblem,int(micIssue));
      voice=Voice::MicError;clearClip();return;
    }
    voice=raw?Voice::Sending:Voice::Dictating;voiceTurn=true;
    started=millis();turn=newTicket();screen();
    if(!chat.target(profiles) || chat.start(link.current,started)!=Result::Idle)finish(false);
  }
  // The text is final before optional TTS or playback. Stopping the speaker
  // must neither discard the answer nor add the same turn a second time.
  void publishText(){
    if(published || !*response)return;
    std::lock_guard<std::mutex> hold(mail->guard);
    if(locked || closing)return;
    Conversation::journal.add(profiles.current,input,response);
    strcpy(mail->response,response);
    published=true;
  }
  void finish(bool ok){
    if(!turn)return;
    MDiag::record(MDiag::NodeTurn,ok);
    turn=0;
    if(voiceTurn){
      chat.closeVoice(realtime);
      Speaker::stop();clearClip();speech.reset();
      if(voice!=Voice::NoSpeech && voice!=Voice::NoTranscript && voice!=Voice::TextReply &&
         voice!=Voice::NoteError && voice!=Voice::TalkError)
        voice=ok?Voice::Idle:Voice::Interrupted;
      voiceTurn=false;
    }
    chat.stop();
    if(ok)publishText();
    if(!locked)phase=published?Phase::Online:Phase::Interrupted;
    published=false;
    sodium_memzero(response,sizeof(response));
    sodium_memzero(input,sizeof(input));
  }
  void abort(){
    if(turn && route==Route::Pocket && owns()){
      snprintf(packet,sizeof(packet),"{\"op\":\"abort\",\"ticket\":%lu,\"rid\":%lu}",
        (unsigned long)link.ticket,(unsigned long)turn);
      send(packet,epoch);
    }else if(turn)chat.cancel();
    finish(false);
  }
  void close(){
    finish(false);
    mail->startMic=false;mail->hold=false;
    chat.stop();node.stop();
    link.resetLink();
    delayMs=0;
  }
  void idle(){
    phase=!link.current.node[0]?Phase::Empty:!link.current.enabled?Phase::Paused:Phase::Waiting;
  }
  void loadVoice(){
    Preferences store;
    VoiceProfile profile;
    mode=VoiceMode::Legacy;
    profiles=Agents::Profiles{};
    if(!store.begin(space,true))return;
    if(store.isKey(voiceKey) && store.getBytesLength(voiceKey)==sizeof(profile) &&
       store.getBytes(voiceKey,&profile,sizeof(profile))==sizeof(profile) &&
       validMode(unsigned(profile.mode)) && profile.matches(link))
      mode=profile.mode;
    Destinations saved{};
    // The old record ends just after the revision. Leave the extension
    // zeroed, and validate both versions against the current owner.
    constexpr size_t previous=offsetof(Destinations,profiles)+offsetof(Agents::Profiles,third);
    const size_t size=store.isKey(agentsKey)?store.getBytesLength(agentsKey):0;
    if((size==previous || size==sizeof(saved)) &&
       store.getBytes(agentsKey,&saved,size)==size &&
       saved.owner.matches(link) && saved.profiles.valid())profiles=saved.profiles;
    store.end();
  }
  void setProfiles(Agents::Profiles next){
    const auto phone=Phone::snapshot();
    if(!next.valid() || locked || closing || !link.current.paired() || !link.current.enabled ||
       link.review || turn || *input || mail->hold || mail->startMic ||
       phone.streaming || phone.speaking || phone.answering)return;
    next.advance();
    Destinations saved{VoiceProfile(link,mode),next};
    Preferences store;
    if(!store.begin(space,false)){phase=Phase::Storage;return;}
    const bool ok=store.putBytes(agentsKey,&saved,sizeof(saved))==sizeof(saved);
    store.end();
    if(!ok){phase=Phase::Storage;return;}
    if(strcmp(next.first,profiles.first))Conversation::journal.clear(0);
    if(strcmp(next.second,profiles.second))Conversation::journal.clear(1);
    if(next.provider!=profiles.provider || next.alternate!=profiles.alternate || strcmp(next.third,profiles.third))
      Conversation::journal.clear(Agents::other);
    profiles=next;
    voice=Voice::Idle;
    Mica::answer.clear();
    std::lock_guard<std::mutex> hold(mail->guard);
    sodium_memzero(mail->response,sizeof(mail->response));
  }
  void setVoice(uint64_t choice){
    if(!validMode(choice) || locked || closing || link.review || !link.current.paired() ||
       turn || mail->hold || mail->startMic || Phone::snapshot().streaming)return;
    VoiceProfile profile(link,VoiceMode(choice));
    if(profile.mode!=mode){
      Preferences store;
      if(!store.begin(space,false)){phase=Phase::Storage;return;}
      const bool ok=store.putBytes(voiceKey,&profile,sizeof(profile))==sizeof(profile);
      store.end();
      if(!ok){phase=Phase::Storage;return;}
      mode=profile.mode;
      MDiag::record(MDiag::NodeVoiceMode,int(mode));
    }
    voice=Voice::Idle;
  }
  void change(Route choice){
    if(choice==route)return;
    const bool interrupted=turn!=0;
    close();route=choice;
    if(!link.waiting() && phase!=Phase::Storage && phase!=Phase::Expired && phase!=Phase::Refused)idle();
    if(interrupted)phase=Phase::Interrupted;
    if(epoch && !locked)state();
  }
  void handle(Action what,uint32_t code){
    if(what==Action::None || locked)return;
    switch(what){
      case Action::Allow:
        if(!link.waiting() || code!=link.review || !owns())return;
        if(!link.approve(code,epoch,millis())){
          link.drop();phase=Phase::Storage;
        }else{
          // The confirmation screen explicitly offers Bluetooth first.
          Connections::order=Connections::Order::Bluetooth;
          phase=Phase::Connecting;
          route=Route::Pocket;
        }
        break;
      case Action::Cancel:
        if(!link.waiting() || code!=link.review)return;
        send("{\"op\":\"cancelled\"}",epoch);
        link.drop();idle();break;
      case Action::Pause:
      case Action::Resume:
        if(!link.current.node[0] || link.review)return;
        abort();close();
        if(link.enable(what==Action::Resume))idle();
        else phase=Phase::Storage;
        break;
      case Action::Forget:
        abort();close();
        voice=Voice::Idle;
        phase=link.forget()?Phase::Empty:Phase::Storage;
        if(phase==Phase::Empty){
          mode=VoiceMode::Legacy;profiles=Agents::Profiles{};
          Conversation::journal.clear();
        }
        {std::lock_guard<std::mutex> hold(mail->guard);
         sodium_memzero(mail->response,sizeof(mail->response));
         sodium_memzero(mail->question,sizeof(mail->question));}
        break;
      case Action::Retry:
        if(link.waiting())return;
        close();idle();break;
      case Action::Abort:abort();break;
      case Action::SetVoice:setVoice(code);break;
      case Action::SelectAgent:
        if(profiles.enabled(code)){
          auto next=profiles;next.current=uint8_t(code);setProfiles(next);
        }
        break;
      default:return;
    }
    state();
  }
  void accepted(Channel ch,uint32_t request,const cJSON *auth){
    Phase problem;
    const VoiceProfile previous(link,mode);
    if(!link.grant(ch,request,auth,millis(),problem)){
      link.failed(ch);phase=problem;state();return;
    }
    if(ch==Channel::Node){
      if(!previous.matches(link))Conversation::journal.clear();
      loadVoice();
    }
    phase=link.chatUp?Phase::Online:link.needsChat()||link.current.chat[0]?Phase::Connecting:Phase::NodeOnly;
    snprintf(packet,sizeof(packet),"{\"op\":\"accepted\",\"ticket\":%lu,\"rid\":%lu,\"chat\":%s,"
      "\"available\":%s,\"setup\":%s,\"voice\":%u}",(unsigned long)link.ticket,(unsigned long)request,
      ch==Channel::Chat?"true":"false",link.current.chat[0]?"true":"false",link.needsChat()?"true":"false",unsigned(mode));
    targets();
    send(packet,epoch);
  }
  void receive(const cJSON *p){
    if(!epoch || locked || !cJSON_IsObject(p))return;
    if(is(p,"op","pair")){
      uint64_t ttl=number(p,"ttl");
      if(turn || ttl>600000 || !link.offer(value(p,"url"),value(p,"code"),ttl,peer,epoch,millis())){
        send("{\"op\":\"busy\"}",epoch);return;
      }
      close();phase=Phase::Review;
      state();return;
    }
    if(is(p,"op","info")){state();return;}
    if(!owns())return;
    if(is(p,"op","cancel") && link.review){
      link.drop();idle();state();return;
    }
    if(link.review && (link.waiting() || link.expired(millis())))return;
    if(is(p,"op","pause") || is(p,"op","resume")){
      if(is(p,"id",link.device.id) && is(p,"url",link.current.url))
        handle(is(p,"op","pause")?Action::Pause:Action::Resume,0);
      return;
    }
    if(route!=Route::Pocket)return;
    if(is(p,"op","route")){
      if(!turn && is(p,"id",link.device.id) && link.open(peer,epoch,value(p,"url")))phase=Phase::Connecting;
      state();return;
    }
    if(!link.ticket || number(p,"ticket")!=link.ticket)return;
    if(is(p,"op","agents")){
      const auto a=value(p,"a"),b=value(p,"b"),c=field(p,"c")?value(p,"c"):profiles.third;
      const auto provider=number(p,"provider"),current=number(p,"current"),alternate=number(p,"alternate");
      const auto integer=[&](const char *name,uint64_t n){
        const auto *v=field(p,name);
        return cJSON_IsNumber(v) && v->valuedouble==double(n);
      };
      if(link.chatUp && is(p,"id",link.device.id) && is(p,"url",link.current.url) &&
         number(p,"previous")==profiles.revision && Agents::validId(a) &&
         integer("current",current) && integer("alternate",alternate) && integer("provider",provider) &&
         cJSON_IsString(field(p,"b")) && (!*b || Agents::validId(b)) && current<Agents::slots &&
         (!field(p,"c") || cJSON_IsString(field(p,"c"))) && (!*c || Agents::validId(c)) &&
         provider<=6 && alternate<=UINT32_MAX){
        Agents::Profiles next;
        strcpy(next.first,a);strcpy(next.second,b);strcpy(next.third,c);
        next.provider=uint8_t(provider);next.alternate=uint32_t(alternate);
        next.current=uint8_t(current);next.revision=profiles.revision;
        setProfiles(next);
      }
      state();return;
    }
    if(is(p,"op","voice")){
      const auto *previous=field(p,"previous");
      if(link.chatUp && is(p,"id",link.device.id) && is(p,"url",link.current.url) &&
         cJSON_IsNumber(previous) && previous->valuedouble==unsigned(mode))setVoice(number(p,"mode"));
      state();return;
    }
    const uint64_t request=number(p,"rid");
    if(request>UINT32_MAX)return;
    const auto ch=cJSON_IsTrue(field(p,"chat"))?Channel::Chat:Channel::Node;
    if(is(p,"op","sign")){
      if(!link.sign(scratch,sizeof(scratch),ch,request,value(p,"nonce"),number(p,"ts"),millis())){
        phase=Phase::Refused;state();return;
      }
      int prefix=snprintf(packet,sizeof(packet),"{\"op\":\"signed\",\"ticket\":%lu,\"rid\":%lu,\"request\":",
        (unsigned long)link.ticket,(unsigned long)request);
      if(prefix>0 && size_t(prefix)+strlen(scratch)+2<=sizeof(packet)){
        strcpy(packet+prefix,scratch);strcat(packet,"}");
        send(packet,epoch);
      }
      sodium_memzero(scratch,sizeof(scratch));
      sodium_memzero(packet,sizeof(packet));
    }else if(is(p,"op","grant")){
      accepted(ch,request,field(p,"auth"));
    }else if(is(p,"op","failed")){
      link.failed(ch);finish(false);
      if(is(p,"why","approval"))phase=Phase::Approval;
      else if(is(p,"why","denied")){
        if(link.enrolling())link.drop();
        phase=ch==Channel::Chat && link.current.node[0]?Phase::NodeOnly:Phase::Refused;
      }else phase=Phase::Waiting;
      state();
    }else if(is(p,"op","step") && turn && turn==request && link.chatUp){
      const auto task=number(p,"task");
      if(cJSON_IsNumber(field(p,"task")) && task<=unsigned(Task::Model) &&
         field(p,"task")->valuedouble==double(task))chat.activity.current=Task(task);
    }else if(is(p,"op","reply") && turn && turn==request && link.chatUp){
      const char *text=value(p,"text");
      response[0]=0;
      append(response,sizeof(response),text);
      finish(response[0]);
    }
  }
  void startTurn(){
    if(turn || !*input || locked)return;
    if(profiles.viaPhone()){sodium_memzero(input,sizeof(input));phase=Phase::Interrupted;return;}
    const bool mobile=route==Route::Pocket && link.chatUp && link.ticket && owns();
    if(!mobile && !(route==Route::Wifi && node.ready() && link.current.chat[0])){
      phase=Phase::Interrupted;
      sodium_memzero(input,sizeof(input));
      return;
    }
    voice=Voice::Idle;started=millis();turn=newTicket();
    if(mobile){
      cJSON *item=cJSON_CreateString(input);
      char *escaped=item?cJSON_PrintUnformatted(item):nullptr;
      cJSON_Delete(item);
      int n=escaped?snprintf(packet,sizeof(packet),"{\"op\":\"ask\",\"ticket\":%lu,\"rid\":%lu,\"revision\":%lu,\"text\":%s}",
        (unsigned long)link.ticket,(unsigned long)turn,(unsigned long)profiles.revision,escaped):0;
      if(escaped)cJSON_free(escaped);
      if(n<=0 || size_t(n)>=sizeof(packet) || !send(packet,epoch))finish(false);
      sodium_memzero(packet,sizeof(packet));
    }else if(!chat.target(profiles) || chat.start(link.current,started)!=Result::Idle)finish(false);
  }
  void offline(Result problem){
    const bool sent=turn!=0;
    finish(false);
    chat.stop();node.stop();
    phase=sent?Phase::Interrupted:problem==Result::Denied?Phase::Refused:
      problem==Result::BadTLS?Phase::Certificate:Phase::NoNetwork;
    lastRetry=millis();
    delayMs=problem==Result::Denied?300000:!delayMs?5000:delayMs>60000?120000:delayMs*2;
  }
  void wifi(){
    if(node.closed()){
      if(delayMs && !elapsed(millis(),lastRetry,delayMs))return;
      if(!validTime(time(nullptr))){phase=Phase::Clock;return;}
      phase=Phase::Connecting;screen();
      auto result=node.start(link.current,millis());
      if(result!=Result::Idle)offline(result);
      return;
    }
    auto result=node.read(link,millis(),scratch,sizeof(scratch),response);
    if(result==Result::Ready){
      delayMs=0;
      phase=link.current.chat[0]?Phase::Online:Phase::NodeOnly;
    }else if(result!=Result::Idle){
      offline(result);return;
    }
    if(!turn)return;
    if(voiceTurn && !voiceAllowed()){abort();return;}
    if(voice==Voice::Playing){
      if(!Speaker::busy())finish(true);
      return;
    }
    if(chat.closed())return;
    auto answer=chat.read(link,millis(),scratch,sizeof(scratch),response,voiceTurn?&speech:nullptr,&realtime);
    if(voiceTurn && !voiceAllowed()){abort();return;}
    if(voice==Voice::Sending && realtime.active && realtime.offset>=pcm.used)voice=Voice::Thinking;
    if(answer==Result::Ready){
      if(voiceTurn){
        if(mode==VoiceMode::Note){
          const bool sent=chat.note(speech,pcm,[this](){
            return voiceAllowed() && !elapsed(millis(),started,30000);
          },inputLanguages);
          clearClip();
          if(!sent)finish(false);
          else {voice=Voice::Thinking;started=millis();}
        }else if(mode==VoiceMode::Realtime){
          if(!chat.realtime(realtime,pcm,mail->speak,inputLanguages))finish(false);
        }else if(!clip || !chat.dictate(speech,*clip,inputLanguages))finish(false);
        return;
      }
      // Check the route and lock one last time, after the TLS handshake.
      if(locked || !Connections::associated || (Phone::mobile()==Connections::Mobile::Linked &&
         !Connections::preferWifi()) || !chat.sendQuestion(input,scratch,sizeof(scratch)))finish(false);
      sodium_memzero(scratch,sizeof(scratch));
    }else if(answer==Result::Transcript){
      voice=Voice::Thinking;
      started=millis();
      input[0]=0;append(input,sizeof(input),speech.text);
      const bool sent=chat.sendQuestion(speech.text,scratch,sizeof(scratch));
      sodium_memzero(scratch,sizeof(scratch));
      speech.reset();clearClip();
      if(!sent)finish(false);
    }else if(answer==Result::Answer){
      if(voiceTurn && mode==VoiceMode::Note)splitQuote(response,input,sizeof(input));
      if(voiceTurn && mode==VoiceMode::Realtime){input[0]=0;append(input,sizeof(input),realtime.question);}
      publishText();
      if(voiceTurn && mode!=VoiceMode::Note && mode!=VoiceMode::Realtime && mail->speak && chat.speak(speech,response)){
        voice=Voice::Synthesizing;started=millis();
      }else finish(true);
    }else if(answer==Result::Play){
      if(voiceTurn && mode==VoiceMode::Realtime){input[0]=0;append(input,sizeof(input),realtime.question);}
      publishText();
      chat.closeVoice(realtime);chat.stop();speech.reset();clearClip();
      if(Speaker::play()){voice=Voice::Playing;started=millis();}
      else{voice=Voice::TextReply;finish(true);}
    }else if(answer!=Result::Idle){
      if(voiceTurn && voice==Voice::Synthesizing){voice=Voice::TextReply;finish(true);return;}
      if(answer==Result::NoSpeech)voice=Voice::NoSpeech;
      if(answer==Result::NoTranscript)voice=Voice::NoTranscript;
      if(voiceTurn && mode==VoiceMode::Note && answer==Result::Failed)voice=Voice::NoteError;
      if(voiceTurn && mode==VoiceMode::Realtime && answer==Result::Failed)voice=Voice::TalkError;
      finish(false);
      if(answer==Result::Denied)phase=Phase::NodeOnly;
    }
  }
  Route choose() const {
    if(link.review)return epoch?Route::Pocket:Route::Offline;
    if(!link.current.enabled || !link.current.node[0] || closing || otaPending)return Route::Offline;
    if(epoch && link.samePeer(peer) && !Connections::preferWifi())return Route::Pocket;
    auto slot=radio.load();
    if(Connections::associated && !wifiPending && (slot==Radio::Off || slot==Radio::Phone || slot==Radio::Sync))
      return Route::Wifi;
    return Route::Offline;
  }
  void tick(){
    const uint32_t previous=epoch;
    epoch=Phone::nodePeer(peer);
    const bool blocked=locked;
    if(previous!=epoch || (blocked && !prevLock)){
      if(link.review){link.drop();idle();}
      if(route==Route::Pocket){
        finish(false);link.resetLink();
        if(link.current.enabled)phase=Phase::Waiting;
      }
    }
    if(blocked){
      if(turn)abort();
      if(!prevLock){
        std::lock_guard<std::mutex> hold(mail->guard);
        sodium_memzero(mail->response,sizeof(mail->response));
        sodium_memzero(mail->question,sizeof(mail->question));
      }
    }
    if(link.expired(millis())){link.drop();phase=Phase::Expired;state();}
    change(choose());
    if(!blocked && (prevLock || previous!=epoch) && route==Route::Pocket)state();
    prevLock=blocked;
    Action what=Action::None;
    uint32_t review=0;
    {
      std::lock_guard<std::mutex> hold(mail->guard);
      what=mail->command;mail->command=Action::None;review=mail->review;
      if(mail->question[0]){
        if(!turn && !blocked)strcpy(input,mail->question);
        sodium_memzero(mail->question,sizeof(mail->question));
      }
    }
    handle(what,review);
    for(unsigned i=0;i<queueSize && mail->out.load()!=mail->in.load();i++){
      auto &line=mail->incoming[mail->out.load()];
      if(!locked && line.epoch==epoch && epoch){
        Json json(line.text);
        receive(json.p);
      }
      sodium_memzero(&line,sizeof(line));
      mail->out=(mail->out.load()+1)%queueSize;
    }
    change(choose());
    if(!blocked && *input && !turn)startTurn();
    if(mail->startMic.exchange(false) && !blocked && !turn)record();
    if(turn && elapsed(millis(),started,voice==Voice::Synthesizing?30000u:96000u)){
      if(voice==Voice::Synthesizing){voice=Voice::TextReply;finish(true);}
      else abort();
    }
    if(route==Route::Wifi)wifi();
    screen();
  }
};
void task(void *arg){
  auto &work=*static_cast<Worker *>(arg);
  TLS::nodeOwner=xTaskGetCurrentTaskHandle();
  if(sodium_init()<0){
    work.phase=Phase::Fault;work.screen();
    TLS::nodeOwner=nullptr;
    vTaskDelete(nullptr);return;
  }
  Preferences store;
  if(store.begin(space,true)){
    Record rec;
    if(store.getBytesLength(key)!=sizeof(rec) || store.getBytes(key,&rec,sizeof(rec))!=sizeof(rec) ||
       !work.link.load(rec))work.phase=Phase::Storage;
    else work.idle();
    rec.clear();
    store.end();
  }
  if(work.link.current.node[0])work.loadVoice();
  for(;;){
    if(!closing)work.tick();
    else if(work.route!=Route::Offline){work.close();work.route=Route::Offline;}
    delay(work.route==Route::Wifi?10:work.link.review || work.turn?25:120);
  }
}
} // namespace

void begin(){
  // Install once before any other task starts parsing JSON. Only this
  // task's gateway snapshots use PSRAM. All allocations use ordinary free.
  cJSON_Hooks hooks{jsonAlloc,free};
  cJSON_InitHooks(&hooks);
  void *area=ps_malloc(sizeof(Mail));
  if(!area)return;
  mail=new(area) Mail{};
  Preferences store;
  if(store.begin(space,true)){mail->wanted=store.getBytesLength(key)>0;store.end();}
}
void poll(){
  static bool started=false;
  if(!mail || started || !mail->wanted || closing)return;
  started=true;
  void *area=ps_malloc(sizeof(Worker));
  if(!area || xTaskCreatePinnedToCore(task,"mica_node",16384,new(area) Worker{},2,nullptr,0)!=pdPASS){
    free(area);
    std::lock_guard<std::mutex> hold(mail->guard);
    mail->screen.phase=Phase::Fault;
  }
}
bool receive(const void *p,size_t n,uint32_t epoch){
  if(!mail || locked || closing)return false;
  auto &frames=mail->frames;
  const auto result=frames.add(p,n,epoch,millis());
  if(result==Fragments::Invalid)return false;
  if(result==Fragments::More)return true;
  auto next=(mail->in.load()+1)%queueSize;
  if(next==mail->out.load()){frames.reset();return false;}
  auto &line=mail->incoming[mail->in.load()];
  line.epoch=epoch;memcpy(line.text,frames.data,frames.used+1);
  frames.reset();
  mail->in=next;
  mail->wanted=true;
  return true;
}
bool reviewing(){return mail && mail->reviewing.load();}
Status status(){
  if(!mail){Status s;s.phase=Phase::Fault;return s;}
  std::lock_guard<std::mutex> hold(mail->guard);
  return mail->screen;
}
void action(Action what,uint32_t review){
  if(!mail || locked || closing)return;
  std::lock_guard<std::mutex> hold(mail->guard);
  mail->command=what;
  mail->review=review;
}
bool ask(const char *text){
  if(!mail || locked || closing || !*text || strlen(text)>MaxQuestion ||
     !cleanText(reinterpret_cast<const uint8_t *>(text),strlen(text)))return false;
  std::lock_guard<std::mutex> hold(mail->guard);
  if(!mail->screen.chat || mail->screen.profiles.viaPhone() || mail->screen.thinking || *mail->question)return false;
  strcpy(mail->question,text);
  mail->response[0]=0;
  mail->screen.thinking=true;mail->screen.reply=false;
  return true;
}
bool answer(char *buffer,size_t cap){
  if(!mail || locked || closing || !cap)return false;
  std::lock_guard<std::mutex> hold(mail->guard);
  if(!mail->response[0])return false;
  buffer[0]=0;append(buffer,cap,mail->response);
  return true;
}
void dismissReply(){
  if(!mail)return;
  std::lock_guard<std::mutex> hold(mail->guard);
  sodium_memzero(mail->response,sizeof(mail->response));
  mail->screen.reply=false;
}
bool talk(bool down,bool spoken){
  if(!mail)return false;
  if(!down){mail->hold=false;return true;}
  if(locked || closing)return false;
  std::lock_guard<std::mutex> hold(mail->guard);
  auto &s=mail->screen;
  if(!s.chat || s.pocket || s.thinking || mail->hold || mail->startMic)return false;
  sodium_memzero(mail->response,sizeof(mail->response));
  s.reply=false;s.thinking=true;
  mail->speak=spoken;mail->cancelMic=false;mail->hold=true;mail->startMic=true;
  return true;
}
void cancelVoice(){
  if(mail){mail->cancelMic=true;mail->hold=false;mail->startMic=false;}
}
} // namespace Mica::Node
#endif
