// Included from the QEMU-only copy of phone.cpp. The BLE host is emulated
// over a local socket. No client of the shipping firmware can set these flags.
#include "wifi_station.h"
namespace NodeLab {void downstream(const char *msg);int choose(bool);bool ready(uint32_t);}
extern std::atomic<bool> simulateNoOutput;
extern std::atomic<bool> simulateNoClock;
bool simulatedMicEnabled();
namespace Phone {
static int labCommand(const char *msg){
  if(LabSerial::portable && !strcmp(msg,"bond")){
    Peer p;p.policy=Peer::Last;p.address[0]=42;remember(p);
    wanted=trusted=secure=subscribed=true;conn=1;Mica::radio=Mica::Radio::Phone;
    return 0;
  }
  if(LabSerial::node){
    namespace N=Mica::Node;
    if(!strcmp(msg,"bond")){
      // This block is compiled only into the isolated QEMU image.
      Peer p;p.policy=Peer::Last;p.address[0]=42;
      remember(p);
      wanted=trusted=secure=subscribed=true;conn=1;
      Mica::radio=Mica::Radio::Phone;
      RouteLab::mobile=Mica::Connections::Mobile::Linked;
      return 0;
    }
    if(!strcmp(msg,"drop")){
      trusted=secure=subscribed=wanted=false;conn=BLE_HS_CONN_HANDLE_NONE;
      ++session;Mica::radio=Mica::Radio::Off;
      RouteLab::mobile=Mica::Connections::Mobile::Off;
      return 0;
    }
    if(!strcmp(msg,"lock")){Mica::locked=true;return 0;}
    if(!strcmp(msg,"unlock")){Mica::locked=false;return 0;}
    if(!strcmp(msg,"diag-start")){MDiag::log.set(true);MDiag::record(MDiag::Mark);return 0;}
    if(!strcmp(msg,"diag-stop")){MDiag::log.set(false);return 0;}
    if(!strcmp(msg,"allow"))return NodeLab::choose(true);
    if(!strcmp(msg,"decline"))return NodeLab::choose(false);
    if(!strcmp(msg,"ask"))return N::ask("node-fixture")?0:1;
    if(!strcmp(msg,"history-on") || !strcmp(msg,"history-off")){
      using namespace Mica::Conversation;
      choose(!strcmp(msg,"history-on")?Retention::Permanent:Retention::Temporary);
      return 0;
    }
    if(!strcmp(msg,"activity")){
      const auto s=N::status();
      LabSerial::printf("R%u %u %u\n",unsigned(s.profiles.current),unsigned(s.thinking),unsigned(s.task));
      return 0;
    }
    if(!strcmp(msg,"history")){
      using namespace Mica::Conversation;
      auto *book=static_cast<Thread *>(ps_malloc(sizeof(Thread)));
      if(!book)return 1;
      uint32_t stamp;
      bool quote=journal.snapshot(1,*book,stamp) && book->count &&
        !strcmp(book->turns[0].question,"Què tal?") && !strcmp(book->turns[0].reply,"node-ok");
      free(book);
      auto p=N::status().profiles;
      LabSerial::printf("R%u %u %u %d %d %d %u %u %d\n",unsigned(p.current),unsigned(p.revision),
        unsigned(retention.load()),int(saving.load()),int(storageError.load()),int(journal.changed()),
        journal.count(0,stamp),journal.count(1,stamp),int(quote));
      return 0;
    }
    if(!strncmp(msg,"agent-",6) && strlen(msg)==7){
      N::action(N::Action::SelectAgent,msg[6]-'0');return 0;
    }
    if(!strcmp(msg,"voice-stall")){
      simulateNoOutput=simulateNoClock=true;
      talk(true);pollVoice();
      const auto now=millis();
      while(recording && millis()-now<1400)delay(10);
      simulateNoClock=false;
      const auto s=snapshot();
      return !simulatedMicEnabled() && !s.streaming && !s.answering && strstr(s.status,"I2S")?0:1;
    }
    if(!strcmp(msg,"voice-press") || !strcmp(msg,"voice-duplex")){
      simulateNoOutput=!strcmp(msg,"voice-press");
      talk(true);pollVoice();return recording?0:1;
    }
    if(!strcmp(msg,"voice-release")){talk(false);return 0;}
    if(!strcmp(msg,"voice-finished")){
      const auto s=snapshot();
      if(s.streaming || s.answering || strcmp(s.status,"node-ok"))return 1;
      simulateNoOutput=false;return 0;
    }
    if(!strcmp(msg,"voice"))return N::talk(true,true)?0:1;
    if(!strcmp(msg,"is-speech-12"))return Mica::Speech::preference==12?0:1;
    if(!strncmp(msg,"mode-",5) && strlen(msg)==6){
      N::action(N::Action::SetVoice,msg[5]-'0');return 0;
    }
    if(!strncmp(msg,"is-mode-",8) && strlen(msg)==9)
      return unsigned(N::status().voiceMode)==unsigned(msg[8]-'0')?0:1;
    if(!strcmp(msg,"silent"))return N::talk(true,false)?0:1;
    if(!strcmp(msg,"release"))return N::talk(false,true)?0:1;
    if(!strcmp(msg,"cancel")){N::cancelVoice();return 0;}
    if(!strcmp(msg,"forget")){N::action(N::Action::Forget);return 0;}
    if(!strcmp(msg,"status")){
      auto s=N::status();
      LabSerial::printf("R%u %d %d %d %d %d %u %s\n",unsigned(s.phase),
        s.pocket,s.chat,s.thinking,s.reply,int(Mica::Connections::associated.load()),unsigned(s.voice),
        s.review?(NodeLab::ready(s.review)?"visible":"pending"):s.fingerprint);
      return 0;
    }
    if(!strcmp(msg,"answer")){
      char answer[96]={};
      return N::answer(answer,sizeof(answer)) && !strcmp(answer,"node-ok")?0:1;
    }
  }
  if(!strcmp(msg,"connect")){
    // This transport replaces BLE_GAP_EVENT_CONNECT. Start a fresh handshake
    // window even when the previous browser session lasted over 65 seconds.
    wanted=true;secure=subscribed=false;
    started=millis();handshakeAt=started;conn=1;
    Mica::radio=Mica::Radio::Phone;
    return 0;
  }
  if(!strcmp(msg,"subscribe")){subscribed=true;return 0;}
  if(!strcmp(msg,"secure")){secure=true;return 0;}
  if(!strcmp(msg,"calendar")){
    const auto span=Mica::Diary::info();
    const auto first=Mica::Diary::read(0,span.revision);
    const auto last=Mica::Diary::read(2,span.revision);
    return span.count==3 && !span.partial && !strcmp(first.title,"Classe de prova") && !first.place[0] &&
      !strcmp(last.title,first.title) && last.start>first.start && Mica::cardCount(true)==1?0:1;
  }
  if(!strcmp(msg,"calendar-clear"))return Mica::Diary::info().count||Mica::cardCount(true)?1:0;
  if(!strcmp(msg,"consent")){allowNotes(true);return canExport()?0:1;}
  if(!strcmp(msg,"revoke")){allowNotes(false);return canExport()?1:0;}
  if(!strcmp(msg,"disconnect")){
    Studio::cancel(Studio::Link::Phone);
    subscribed=secure=profileWanted=false;conn=BLE_HS_CONN_HANDLE_NONE;
    wanted=false;
    return 0;
  }
  if(msg[0]!='W')return 255;
  const size_t n=strlen(msg+1);
  if(!n || n%2 || n>sizeof(LabSerial::bytes)*2)return 254;
  LabSerial::length=uint16_t(n/2);
  auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
  for(unsigned i=0;i<n;i+=2)
    LabSerial::bytes[i/2]=uint8_t(digit(msg[i+1])*16+digit(msg[i+2]));
  ble_gatt_access_ctxt ctx{};
  ctx.op=BLE_GATT_ACCESS_OP_WRITE_CHR;
  return writeCommand(1,0,&ctx,nullptr);
}
}
void LabSerial::pollGATT(){
  if(node)Phone::pollDiagnostics();
  static char scratch[352];
  static unsigned pos=0;
  while(available()){
    const char c=read();
    if(c=='\n'){
      scratch[pos]=0;
      if(node && (scratch[0]=='T'||scratch[0]=='E'))NodeLab::downstream(scratch);
      else {
        const int status=Phone::labCommand(scratch);
        // RouteLab replaces Phone::poll(). Drain its deferred language write
        // here, after the simulated GATT callback has returned.
        if(node)Phone::pollLanguages();
        LabSerial::printf("A%d\n",status);
      }
      pos=0;
    }else if(pos+1<sizeof(scratch))scratch[pos++]=c;
  }
}
