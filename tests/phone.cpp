#include "ble/watch.h"

void start(){
  using namespace Phone;
  enable(true);poll();
  assert(snapshot().mode==Advertising && ble_hs_cfg.sm_mitm && ble_hs_cfg.sm_sc);
  assert((chars[0].flags&(BLE_GATT_CHR_F_WRITE_AUTHEN|BLE_GATT_CHR_F_WRITE_ENC))==12);
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_PASSKEY_ACTION);
  assert(shown==snapshot().pin);
  event(BLE_GAP_EVENT_SUBSCRIBE);
  assert(command("T1780000000")==BLE_ATT_ERR_INSUFFICIENT_AUTHEN);
  event(BLE_GAP_EVENT_ENC_CHANGE);poll();
  assert(snapshot().mode==Connected && command("T1780000000",7));
  Mica::locked=true;allowNotes(true);
  assert(command("T1780000000") && !snapshot().access);
  Mica::locked=false;
  assert(command("T1780000000")==0 && Mica::clockSet==1780000000);
  assert(command("T+1780000000")&&command("T429496729610")&&command(std::string("T1700000000\0",12)));
  assert(command("H1432:L·luna")==0);
  poll();
  assert(value(writes.back())=="H1432:L·luna");
  assert(command("H?")==0);poll();assert(value(writes.back())=="H1432:L·luna");
  assert(writes.size()>=2 && value(writes[writes.size()-2])=="C:96");
  assert(command("H1531:Corall") && Mica::settings.color==4 && !strcmp(watch_language_code(),"ca"));
  puts("BLE · authenticated link, lock gate, clock, profile echo and invalid fields OK");
}
void wristAlerts(){
  using namespace Phone;
  namespace WA=Mica::WristAlerts;
  auto &channel=WA::channel;
  auto &card=Mica::last;
  assert(trusted && linked());
  bool version=false;
  for(auto &b:writes)version|=value(b)==":H1";
  assert(version);
  Bytes packet={':','N',91,0,0,0,0,0,0,0,7,3,4,'A','p','p','P','a','u','!','H','o','l','a'};
  WA::put(packet.data()+6,1780000000);
  Mica::locked=true;assert(push(packet));Mica::locked=false;
  trusted=false;assert(push(packet));trusted=true;
  negotiated=176;assert(push(packet));negotiated=247;
  auto bad=packet;bad[12]=13;assert(push(bad));
  bad=packet;bad[10]=16;assert(push(bad));
  bad=packet;bad[16]=0;assert(push(bad));
  bad=packet;bad.back()=0xf0;assert(push(bad));
  assert(!push(packet) && card.uid==91 && card.android==(WA::mirrored|7) &&
         !strcmp(card.title,"Pau!") && !strcmp(card.action,"App") && !strcmp(card.body,"Hola"));
  unsigned progress=0;
  assert(!channel.answer(card,"") && !channel.answer(card,"\n") &&
         !channel.answer(card,std::string(WA::limit+1,'a').c_str()));
  writes.clear();
  assert(channel.answer(card,"Gràcies!") && !channel.answer(card,"Sí"));
  Bytes ack={':','A',91,0,0,0,'R',WA::Ok};
  assert(push(ack));poll();
  assert(writes.size()==1 && writes[0][1]=='R' && WA::get(writes[0].data()+2)==91 &&
         value(writes[0]).substr(6)=="Gràcies!");
  assert(!push(ack) && channel.read(progress)==WA::Ok && push(ack));
  uint32_t ids[]={91,91};assert(!channel.clear(ids,2));
  ids[1]=27;
  assert(channel.clear(ids,2));poll();
  assert(writes.back().size()==10 && writes.back()[1]=='D' && WA::get(writes.back().data()+6)==27 && push(ack));
  ack[6]='D';ack[7]=WA::Partial;assert(!push(ack) && channel.read(progress)==WA::Partial);
  Bytes head={':','I',91,0,0,0,2,1,0,0,0,0},data={':','i',91,0,0,0,0,0,0xf8,0,7,0xe0};
  assert(channel.view(card));poll();
  head[6]=129;assert(push(head));head[6]=2;
  assert(push(data) && !push(head) && push(head) && push(data) && channel.read(progress)==WA::Failed);
  WA::put(head.data()+8, Mica::Portable::update(0,data.data()+8,4));
  assert(channel.view(card));poll();
  assert(!push(head));data[6]=1;assert(push(data));data[6]=0;
  data[2]=15;assert(push(data));data[2]=91;
  WA::Picture thumbnail{};
  assert(!push(data) && channel.read(progress,&thumbnail)==WA::Ready && progress==100 &&
         thumbnail.w==2 && thumbnail.h==1 && !memcmp(thumbnail.data,data.data()+8,4));
  assert(channel.view(card));poll();channel.close();poll();assert(writes.back()[1]=='X' && push(head));
  assert(channel.answer(card,"D’acord"));
  writes.clear();Mica::locked=true;poll();Mica::locked=false;poll();
  for(auto &item:writes)assert(item[0]!=':');
  assert(channel.read(progress)==WA::Idle && push(ack));
  assert(!push({':','X',22,0,0,0}) && card.uid==91);
  assert(!push({':','X',91,0,0,0}) && !card.android);
  Mica::Card rows[4]{};
  unsigned n=4;
  rows[0].android=rows[2].android=WA::mirrored;rows[0].uid=rows[1].uid=91;
  rows[1].apple=true;rows[3].call=42;
  Mica::trimAndroid(rows,n,91);assert(n==3 && rows[0].apple && rows[1].android && rows[2].call==42);
  Mica::trimAndroid(rows,n,0);assert(n==2 && rows[0].apple && rows[1].call==42 && !rows[2].call);
  assert(!push(packet));Mica::locked=true;assert(!command(":C") && !card.android);Mica::locked=false;
  puts("BLE · authenticated notifications, scoped deletion, replies, photo integrity and lock cancellation OK");
}
void diagnostics(){
  using namespace Phone;
  assert(trusted && linked());
  Bytes req(14);req[0]='%';req[1]=1;req[2]=8;
  assert(push(req,45));
  trusted=false;assert(push(req));trusted=true;
  negotiated=176;assert(push(req));negotiated=247;
  Mica::locked=true;assert(push(req));Mica::locked=false;
  assert(!push(req));poll();
  assert(writes.back().size()==20 && writes.back()[0]=='%' && !writes.back()[18]);
  uint8_t state[MDiag::snapshotBytes]={7};
  MDiag::log.set(true);MDiag::log.update(state);MDiag::record(MDiag::Mark);
  writes.clear();
  assert(!push(req));Mica::locked=true;poll();Mica::locked=false;
  assert(!MDiag::log.pending && writes.empty());
  assert(!push(req));poll();
  assert(writes.size()==2 && value(writes[0])=="C?" && writes.back().size()==168 &&
    writes.back()[0]=='%' && writes.back()[18]==3 && writes.back()[20]==7);
  assert(!push(req));MDiag::log.set(false);poll();
  assert(writes.back().size()==20 && !writes.back()[18]);
  puts("BLE · diagnostics limited to a trusted unlocked peer, MTU and consent rechecked OK");
}
void modules() {
  using namespace Phone;
  assert(Studio::begin());Studio::poll();
  Mica::locked=true;assert(command("@?98124567"));
  Mica::locked=false;assert(!command("@?98124567"));
  Studio::poll();poll();assert(value(writes.back()).find("@98124567H|")==0);
  poll();assert(value(writes.back())=="@98124567=");
  std::ifstream file("apps/aigua.micaapp");
  std::string app(std::istreambuf_iterator<char>(file),{});
  char header[64];
  snprintf(header,sizeof(header),"@+98124567A%04x%08x",unsigned(app.size()),Studio::checksum(app.data(),app.size()));
  assert(!command(header) && command("@=98124567"));
  assert(!command("@:981245670000"+app.substr(0,128)));
  assert(!command("@:981245670080"+app.substr(128)));
  assert(!command("@=98124567"));
  Studio::poll();poll();assert(value(writes.back())=="@98124567?");
  Studio::Ticket offer;assert(Studio::pending(offer) && !strcmp(offer.title,"Gots d’aigua"));
  hostms+=500;assert(Studio::decide(offer.token,true));
  auto pos=writes.size();Studio::poll();poll();assert(value(writes[pos])=="@98124567+");
  assert(Studio::open(0));
  Studio::Screen screen;
  assert(Studio::show(screen,0) && !strcmp(screen.detail,"250 ml"));
  Studio::close();Studio::poll();
  puts("BLE · authenticated catalog, module transfer, on-wrist review and first interaction OK");
}
void cards(){
  using namespace Phone;
  assert(!command("E1780000000\tReunió\tParc"));
  assert(!strcmp(Mica::agenda.title,"Reunió"));
  assert(command("C5") && !command("C") && !Mica::agenda.title[0]);
  assert(!command("N1780000000\t"+std::string(58,'B')+"Ç\tMsg"));
  assert(strlen(Mica::last.title)==58 && !strcmp(Mica::last.body,"Msg"));
  assert(command("R1780000000#2147483648\tX\tText"));
  assert(!command("R1780000000#666\tMaria\tTrucada"));
  assert(Mica::last.call==666);
  assert(!command("R-545")&&Mica::last.call==666);
  decline(666);poll();assert(value(writes.back())=="R666" && Mica::withdrawn==666);
  Mica::settings.useWeather=true;Mica::settings.latE4=420000;
  assert(command("W+")==0);poll();
  auto weather=value(writes.back());
  assert(weather[0]=='W' && weather.substr(weather.find(','))==",420000,0");
  auto reply=weather.substr(0,weather.find(','))+","+std::to_string(time(nullptr))+",12,3,13,2,14,0,15,2";
  assert(!command(reply)&&Mica::recent.temperature[1]==13&&command(reply));
  Mica::Fact f;
  char out[161]{};
  auto request=[&](char code,time_t now){
    std::string wire="fa00bad3";wire+=code;
    assert(f.parse((const uint8_t *)wire.data(),wire.size()) && f.format(out,now));
    assert(!strncmp(out,"Kfa00bad3",9));
    return std::string(out+9);
  };
  setenv("TZ","UTC",1);tzset();
  const auto today=Mica::recent.times[0];
  assert(request('y',today+10).find("12 graus")!=std::string::npos);
  assert(request('y',today+3600).find("13 graus")!=std::string::npos);
  assert(request('y',today+14399).find("15 graus")!=std::string::npos);
  assert(request('y',today+14400)=="No hi ha cap previsió recent.");
  assert(request('y',today-1)=="No hi ha cap previsió recent.");
  Mica::settings.useWeather=false;
  assert(request('y',today+10)=="No hi ha cap previsió recent.");
  assert(request('h',0)=="Ajusta primer l’hora.");
  assert(request('d',1704067200)=="Dilluns, 01/01/2024.");
  assert(request('h',1704067200+4500)=="Són les 01:15.");
  Mica::settings.daily=true;Mica::settings.alarm=420;
  assert(request('c',today)=="Alarma diària a les 07:00.");
  Mica::settings.daily=false;
  assert(request('c',today)=="L’alarma diària està desactivada.");
  assert(!command("N1780000000\tHola\tAvís"));
  Mica::locked=true;
  assert(!f.format(out,today) && Mica::last.utc && !command("N-") && !Mica::last.utc);
  assert(!command("Y0") && !command("Y-") && command("Y1") && command("Y+com.example.app"));
  assert(command("N1780000000\tHola\tAvís") && command("N-x") && command("N-",42));
  Mica::locked=false;
  assert(!command("W-"));
  puts("BLE · agenda, call identifier, decline, UTF-8 clipping, forecast and replay OK");
}
void calendar(){
  using namespace Phone;
  assert(command("C+0,1") && command("C+1,11") && command("C+abc,1") && command("C=1"));
  assert(!command("C+23,2"));
  assert(!command("E+23,0,1797642000,1797645600,0\tReunió\tOrdis"));
  assert(!Mica::agenda.title[0] && command("C=23"));
  assert(command("E+23,1,1797642000,1797645600,0\tJoc\t"));
  assert(command("C+25,2,7") && command("C+25,2,60") && command("C+25,2,10,5"));
  assert(!command("C+25,2,10"));
  assert(!command("E+25,0,1797642000,1797645600,0\tReunió\tOrdis"));
  assert(!command("E+25,1,1797638400,1797724800,1\tFesta\t"));
  assert(!command("C=25") && command("C=25"));
  assert(Mica::size==2 && !strcmp(Mica::synced[0].body,"Ordis") && Mica::synced[1].allDay);
  assert(Mica::synced[0].lead==10 && !Mica::synced[1].lead);
  {
    using namespace Mica;
    Card list[cardCapacity],alerts[cardCapacity];
    unsigned count=0;
    AgendaAlert::replace(list,count,Mica::synced,2);
    auto at=list[0].utc;
    assert(count==2 && !AgendaAlert::next(alerts[0],list,count,at-601));
    assert(AgendaAlert::next(alerts[0],list,count,at-600));
    assert(!strcmp(alerts[0].title,"Reunió") && !strcmp(alerts[0].body,"Ordis"));
    assert(!AgendaAlert::next(alerts[1],list,count,at-599));
    AgendaAlert::replace(list,count,Mica::synced,2);
    assert(list[0].announced && !AgendaAlert::next(alerts[1],list,count,at-381));
    alerts[1].serial=123;alerts[1].received=UINT32_MAX-4000;alerts[1].call=98;
    assert(!AgendaAlert::mayInterrupt(alerts[1],38000) && AgendaAlert::mayInterrupt(alerts[1],58000));
    alerts[1].call=0;
    assert(!AgendaAlert::mayInterrupt(alerts[1],3800) && AgendaAlert::mayInterrupt(alerts[1],4800));
    assert(AgendaAlert::trim(alerts,2,list,count,at-1)==2);
    list[0].body[0]=0;
    assert(AgendaAlert::trim(alerts,2,list,count,at-30)==1 && alerts[0].serial==123 && !alerts[1].serial);
    assert(!AgendaAlert::next(alerts[1],list,count,at-50)); // Changing the place alone is not a second reminder.
    list[0].utc+=900;
    AgendaAlert::replace(list,count,Mica::synced,2);
    assert(!list[0].announced && AgendaAlert::next(alerts[1],list,count,at-1));
    assert(AgendaAlert::trim(alerts,2,list,count,at)==1 && !alerts[1].lead);
    list[0].announced=false;
    assert(!AgendaAlert::next(alerts[1],list,count,at));
    assert(AgendaAlert::next(alerts[1],list,count,at-27) && AgendaAlert::trim(alerts,2,nullptr,0,0)==1);
    puts("Calendar notice · timing, reschedule, revocation, deduplication and call priority OK");
  }
  assert(Mica::pruneAgenda(Mica::synced,2,1797645599)==2);
  assert(Mica::pruneAgenda(Mica::synced,2,1797645600)==1 && Mica::synced[0].allDay && !Mica::synced[1].title[0]);
  assert(Mica::pruneAgenda(Mica::synced,1,1797724800)==0);
  assert(!command("C+70,1") && command("E+70,0,1797642000,1797640000,0\tInvàlid\t") && command("C=70"));
  assert(!command("C+71,1") && command("E+71,1,1797642000,1797645600,0\tOrdre\t"));
  assert(!command("C+72,1") && command("E+72,0,1797642000,1797645600,0\t\tBuit"));
  assert(!command("C+73,1") && command("E+73,0,1797642000,1797645600,0\tTítol\tLloc\tExtra"));
  assert(!command("C+74,0"));hostms+=30000;assert(command("C=74"));
  assert(!strcmp(Mica::agenda.title,"Reunió"));
  assert(!command("C+75,0"));
  Mica::locked=true;poll();assert(command("C=75"));
  assert(command("C",19)&&!command("C") && !Mica::agenda.title[0]);
  Mica::locked=false;poll();assert(value(writes.back())=="C?");
  assert(!command("C+76,0")&&!command("C=76")&&Mica::size==0);
  puts("BLE · atomic agenda replacement, expiry, cancellations, sync on unlock and locked privacy clear OK");
  const auto today=uint32_t(time(nullptr));
  const auto number=[](uint32_t v){return std::to_string(v);};
  const auto start=[&](unsigned total,unsigned lead=10,unsigned days=90,unsigned partial=0){
    return "C*81,"+number(total)+","+number(lead)+","+number(today-86400)+","+number(today+(days-1)*86400)+","+number(partial);};
  const auto occurrence=[&](int i,int offset,int flags=4){
    return "E+81,"+number(i)+","+number(today+offset)+","+number(today+offset+600)+","+number(flags)+"\tActe "+number(i)+"\tOrdis";};
  assert(command(start(97)) && command(start(20,1)) && command(start(17,15,101)) && command(start(12,5,90,2)));
  assert(!command(start(96,15,90,1)));
  for(int i=0;i<96;i++)assert(!command(occurrence(i,(i-1)*1800,i==1?7:4)));
  assert(!Mica::size && !command("C=81"));
  auto *saved=Mica::calendarStore.book;
  assert(saved && saved->span.partial && saved->span.count==96 && saved->events[95].flags==4 &&
    !strcmp(saved->events[95].title,"Acte 95") && Mica::size==10);
  assert(!strcmp(Mica::agenda.title,"Acte 2") && Mica::agenda.lead==15);
  Mica::synced[1].announced=true;
  const auto rev=Mica::calendarStore.revision;
  auto advance=[&](uint32_t after){
    Mica::AgendaAlert::advance(Mica::calendarStore,Mica::synced,Mica::size,today+after);
    assert(rev==Mica::calendarStore.revision);
  };
  advance(2400);
  assert(Mica::size==10 && !strcmp(Mica::synced[0].title,"Acte 3") && Mica::synced[0].announced);
  assert(!strcmp(Mica::synced[9].title,"Acte 12") && Mica::synced[9].lead==15);
  advance(86400);
  assert(Mica::size==10 && !strcmp(Mica::synced[0].title,"Acte 49"));
  advance(2*86400);
  assert(!Mica::size && !Mica::synced[0].title[0]);
  advance(1);
  assert(Mica::size==10 && !strcmp(Mica::synced[0].title,"Acte 2"));
  assert(!command(start(1)) && command(occurrence(0,-90000)) && command("C=81"));
  assert(!command(start(1)) && command(occurrence(0,200,16)) && command("C=81"));
  assert(!command(start(2)) && !command(occurrence(0,500)) && command(occurrence(1,100)));
  assert(!command(start(2)) && !command(occurrence(0,500)) && command("C=81"));
  assert(!command(start(1)) && !command(occurrence(0,900)));
  hostms+=60000;assert(command("C=81") && Mica::calendarStore.book==saved && saved->span.count==96);
  assert(!command(start(1)) && !command(occurrence(0,600,15)) && !command("C=81"));
  assert(!saved->span.count && !saved->events[95].title[0] && Mica::size==1 && Mica::agenda.allDay && !Mica::agenda.lead);
  Mica::locked=true;assert(command(start(0)) && !command("C") && !Mica::calendarStore.info(0).count);
  Mica::locked=false;
  puts("BLE · full 96-row calendar, projection, bounds, aborted updates, erasure and lock OK");
}
void transfers(){
  using namespace Phone;
  writes.clear();
  assert(command("L")==BLE_ATT_ERR_INSUFFICIENT_AUTHOR && command("G42"));
  allowNotes(true);
  negotiated=176;assert(command("L"));negotiated=247;
  assert(command("L42")&&command("G")&&command("G-1")&&command("G4294967338"));
  assert(!command("L") && command("G42"));runJob();
  assert(value(writes[0])=="L42,72000,2,1780000000" && value(writes[1])=="L.");
  writes.clear();
  assert(!command("G42"));failures=2;runJob();
  assert(value(writes[0])=="Gogg" && writes[1][0]=='M' && writes[1][1]==0);
  Bytes final;
  for(size_t i=2;i+1<writes.size();i++){
    auto &chunk=writes[i];
    assert(chunk[0]=='O'&&chunk[1]==uint8_t(i-1)&&chunk.size()<=174);
    final.insert(final.end(),chunk.begin()+2,chunk.end());
  }
  char expected[60];snprintf(expected,sizeof(expected),"Z%zu,%08lx",final.size(),(unsigned long)crc32(0,final.data(),final.size()));
  assert(final==recordingData && value(writes.back())==expected);
  writes.clear();allowNotes(true);hostms+=599992;
  assert(!command("G42"));runJob();
  assert(value(writes.back())=="Xtransfer" && writes.size()<6 && !snapshot().access);
  assert(command("G42"));poll();
  puts("BLE · explicit consent, MTU, sequence wrap, Ogg with marks and CRC, expiry in flight OK");
}
void conversation(){
  using namespace Phone;
  writes.clear();
  assert(command("J11223344SMaduixes") && command("K12345678p"));
  negotiated=165;talk(true);poll();
  assert(!scheduled&&!snapshot().streaming && snapshot().captureFailed && strstr(snapshot().status,"MTU"));
  negotiated=247;talk(true);poll();
  assert(scheduled && snapshot().streaming);
  int phase=0,played=0;
  bool offered=false;
  onTick=[&](int n){
    if(n!=20)return;
    ++phase;
    assert(phase<140);
    if(phase==1){
      assert(!micOn&&fill&&snapshot().answering);
      assert(writes.size()==27 && value(writes[0])=="Bca" && value(writes.back())=="F");
      for(int i=1;i<=25;i++)assert(writes[i][0]=='V' && writes[i][1]==i-1 && writes[i].size()==165);
      assert(command("K00000000p") && command("KABCDEF12y") && command("K01234567a"));
      assert(!command("K01234567p") && command("K01234567h"));
      assert(!command("J11223344SMaduixes"));
      assert(command("J11223344SMaduixes"));
      assert(!Mica::approval.choose(0x11223344,true,millis()));
    }
    if(phase==2)assert(value(writes.back())=="K01234567Bateria al 71 per cent.");
    if(phase==22) {
      auto data=Mica::approval.view();
      assert(data.kind=='S' && data.mobile && data.token==0x11223344);
      assert(Mica::approval.choose(data.token,true,millis()));offered=true;
    }
    if(phase==23){
      assert(value(writes.back())=="J11223344+");
      assert(!command("AAfegit a la compra"));
      assert(!command("Z+Primera part.") && !Mica::answer.ready());
      assert(!command("Z- Una mica més."));
      assert(!command("Z. Ja està!") && Mica::answer.ready());
      assert(!snapshot().chatReply); // unquoted Pocket help stays private to the reader
      Mica::Answer::Text full;
      assert(Mica::answer.copy(full) && !strcmp(full.value,"Primera part. Una mica més. Ja està!"));
      assert(!command("QTard") && !strcmp(snapshot().status,"Afegit a la compra"));
      for(int i=1;i<=25;i++){
        auto packet=writes[i];packet[0]='P';
        if(i==1){packet[1]=7;assert(push(packet));packet[1]=0;packet[4]=255;assert(push(packet));packet[4]=0;}
        assert(!push(packet));
        if(i<10)assert(!snapshot().speaking);
        else assert(snapshot().speaking);
      }
      assert(!command("D"));
    }
    if(phase>=23) {
      int16_t block[480];
      int len=fill(block,480);
      if(len>0)played+=len;
    }
  };
  runJob();onTick=nullptr;
  assert(offered && played==12000 && !snapshot().streaming && !fill && !micOn);
  assert(!strcmp(snapshot().status,"Afegit a la compra"));
  assert(command("J11223344SMaduixes"));
  writes.clear();talk(true);poll();
  onTick=[](int){Phone::cancel();};runJob();onTick=nullptr;
  assert(value(writes.back())=="I" && snapshot().status[0]==0 && !fill);
  puts("BLE · real capture worker, 25 frames, 200 ms prefill, speaker, private action acknowledgement, interruption OK");
}
void silent(bool occupied=false,bool noOutput=false){
  using namespace Phone;
  uint32_t stamp;
  const auto previous=Mica::Conversation::journal.count(Mica::Conversation::standalone,stamp);
  writes.clear();Mica::settings.speech=occupied||noOutput?0:1;speakerInUse=occupied;
  audioInitOk=!noOutput;
  if(noOutput)inputFixture=[](int16_t *,size_t){inputFixture=nullptr;return HALO_AUDIO_OVERRUN;};
  talk(true);poll();
  assert(snapshot().streaming);
  bool answered=false;
  onTick=[&](int n){
    if(n!=20 || answered)return;
    assert(!micOn && !fill && snapshot().answering && !speaker);
    assert(value(writes[0])=="BcaT" && value(writes.back())=="F");
    auto unexpected=writes[1];unexpected[0]='P';
    assert(!push(unexpected) && !snapshot().speaking);
    assert(!command("QNever a final question"));
    if(noOutput)assert(!command("q!"));
    else assert(!command("q+Ei, ") && !command("q.com estàs?"));
    assert(!command("Z+Bon ") && !snapshot().chatReply);
    assert(Mica::Conversation::journal.count(Mica::Conversation::standalone,stamp)==previous);
    assert(!command("Z.dia!") && snapshot().chatReply && snapshot().streaming);
    assert(Mica::Conversation::journal.count(Mica::Conversation::standalone,stamp)==previous+1);
    assert(command("q=duplicate") && command("Z=duplicate"));
    assert(!command("ABon dia!") && !command("D"));
    assert(command("q=late"));
    answered=true;
  };
  runJob();onTick=nullptr;
  assert(answered && !snapshot().streaming && Mica::answer.ready() && !fill && !micOn);
  assert(!strcmp(snapshot().status,"Bon dia!"));
  Mica::Conversation::Thread chat;
  assert(Mica::Conversation::journal.snapshot(Mica::Conversation::standalone,chat,stamp) && chat.count==previous+1);
  assert(!Mica::Conversation::journal.count(0,stamp));
  if(!noOutput)assert(!strcmp(chat.turns[previous].question,"Ei, com estàs?"));
  assert(!strcmp(chat.turns[chat.count-1].reply,"Bon dia!"));
  if(noOutput)assert(!*chat.turns[previous].question);
  Mica::settings.speech=0;speakerInUse=false;audioInitOk=true;
  puts("BLE · text-only response with no output buffer or speaker claim OK");
}
void radio(){
  using namespace Phone;
  authenticated=true;
  enable(true);poll();assert(snapshot().mode==Advertising);
  Mica::wifiPending=true;poll();
  assert(snapshot().mode==Off && Mica::radio==Mica::Radio::Off);
  for(auto purpose:{Mica::Radio::Voice,Mica::Radio::Home}){
    assert(Mica::acquire(purpose));Mica::wifiPending=false;poll();
    assert(snapshot().mode==Off && Mica::radio==purpose);
    Mica::release();poll();assert(snapshot().mode==Advertising);
    Mica::wifiPending=true;poll();
  }
  enable(false);Mica::wifiPending=false;poll();
  assert(snapshot().mode==Off && Mica::radio==Mica::Radio::Off);
  puts("BLE · automatic return only to an enabled companion after Wi-Fi voice or Home Assistant OK");
}
void rebootPhone(){
  using namespace Phone;
  assert(Peer::load().policy==Peer::Last);
  enable(false);poll();assert(snapshot().mode==Off);
  remember({});resuming=false;resumePeer();poll();
  assert(snapshot().mode==Advertising && snapshot().resuming && !alwaysOn());
  Mica::locked=true;
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);
  event(BLE_GAP_EVENT_ENC_CHANGE);poll();
  assert(linked() && command("^P") && command("^L") && !command("^R") && command("Sa0"));
  assert(!backupReady() && !archiveClient);
  Mica::locked=false;poll();
  assert(!command("T1780000000"));
  puts("BLE · ordinary boot returns to the last bond without granting locked settings OK");
}
void automaticReturn(){
  using namespace Phone;
  namespace C=Mica::Connections;
  assert(mobile()==C::Mobile::Linked);
  event(BLE_GAP_EVENT_DISCONNECT);
  C::order=C::Order::Bluetooth;Mica::locked=true;poll();
  assert(mobile()==C::Mobile::Waiting && !alwaysOn());
  hostms+=605000;
  poll();assert(snapshot().mode==Advertising && mobile()==C::Mobile::Waiting);
  terminated=0;event(BLE_GAP_EVENT_CONNECT);hostms+=64999;
  poll();assert(!terminated);
  hostms+=1;poll();assert(terminated==22);
  event(BLE_GAP_EVENT_DISCONNECT);poll();assert(mobile()==C::Mobile::Waiting);
  event(BLE_GAP_EVENT_CONNECT);
  assert(mobile()==C::Mobile::Pairing);
  event(BLE_GAP_EVENT_SUBSCRIBE);
  assert(mobile()!=C::Mobile::Linked);
  event(BLE_GAP_EVENT_ENC_CHANGE);poll();
  assert(mobile()==C::Mobile::Linked && !alwaysOn() && command("Sa0"));
  C::working=true;Mica::wifiPending=true;poll();
  assert(Mica::radio==Mica::Radio::Phone);
  C::working=false;poll();assert(Mica::radio==Mica::Radio::Off);
  Mica::wifiPending=false;poll();
  assert(snapshot().mode==Advertising && mobile()==C::Mobile::Waiting);
  C::order=C::Order::Manual;hostms+=181000;poll();
  assert(snapshot().mode==Off && mobile()==C::Mobile::Off);
  C::order=C::Order::Wifi;poll();assert(mobile()==C::Mobile::Waiting);
  Mica::locked=false;
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);event(BLE_GAP_EVENT_ENC_CHANGE);poll();
  C::order=C::Order::Manual;poll();
  assert(mobile()==C::Mobile::Linked && !alwaysOn());
  puts("BLE · automatic order resumes the bonded phone across a long loss and a busy station, without locked grants OK");
}
void persistentPhone(){
  using namespace Phone;
  const auto saved=Mica::options();
  const auto ticket=snapshot().session;
  assert(!alwaysOn() && command("^P"));
  bonded=false;
  permanent(true,ticket);poll();
  assert(!alwaysOn() && snapshot().saveFailed);
  bonded=true;Mica::locked=true;permanent(true,ticket);poll();
  assert(!alwaysOn() && command("Sa0"));
  Mica::locked=false;
  permanent(true,ticket);poll();
  assert(alwaysOn() && snapshot().permanent && !command("S?"));
  assert(Peer::load().policy==Peer::Always);
  poll();assert(value(writes.back()).find("S110")==0);
  assert(value(writes[writes.size()-2])=="S210-");
  assert(value(writes[writes.size()-3])=="S40" && !Mica::Screen::coverToSleep);
  assert(value(writes[writes.size()-4])=="S500");
  assert(command("Sl11") && command("Sl00") && command("Sl10!") && command("Sl15") && command("Slx1"));
  const auto displayLanguage=watch_language();
  assert(!command("Sl21") && !Mica::Speech::preference && command("Sl30"));
  Mica::locked=true;poll();Mica::locked=false;
  assert(!Mica::Speech::preference);
  assert(!command("Sl21"));++session;poll();
  assert(!Mica::Speech::preference);
  assert(!command("Sl21"));poll();
  assert(Mica::Speech::selected().pack()==21 && value(writes[writes.size()-4])=="S521");
  assert(watch_language()==displayLanguage && !strcmp(Mica::Speech::selected().code(),"es"));
  assert(Mica::Speech::save({1,2}));
  poll();assert(value(writes[writes.size()-4])=="S512");
  assert(!command("Sc1") && Mica::Screen::coverToSleep);
  poll();assert(value(writes[writes.size()-3])=="S41");
  assert(command("v0") && command("v9") && command("v11") && !command("v8"));
  assert(command("v1/") && command("v1/0") && command("v1/-1") && command("v1/4294967296"));
  assert(snapshot().voiceGate==VoiceGate::OpenPocket);
  assert(!command("v1/4294967295") && snapshot().voiceGate==VoiceGate::Ready);
  assert(!command("v7"));
  assert(snapshot().voiceGate==VoiceGate::Recover);
  talk(true);poll();
  assert(!snapshot().streaming && !micOn);
  assert(!command("v3"));
  assert(snapshot().voiceGate==VoiceGate::Chat);
  talk(true);poll();
  assert(!snapshot().streaming && !micOn);
  assert(!command("v1") && snapshot().voiceGate==VoiceGate::Ready);
  exporting=true;talk(true);pollVoice();
  assert(!snapshot().streaming && snapshot().captureFailed && strstr(snapshot().status,"transferència"));
  exporting=false;pollVoice();
  assert(!snapshot().streaming && !micOn && !pressed); // never start a delayed recording
  talk(true);talk(false);pollVoice();
  assert(!snapshot().streaming && snapshot().captureFailed && strstr(snapshot().status,"Escoltant"));
  writes.clear();talk(true);pollVoice();talk(false);runJob();
  assert(!micOn && !snapshot().streaming && snapshot().captureFailed && strstr(snapshot().status,"Escoltant"));
  assert(value(writes.back())=="Xvoice");
  for(auto &b:writes)assert(b[0]!='F');
  silent(false,true);
  for(auto issue:{WatchMicIssue::Missing,WatchMicIssue::Memory,WatchMicIssue::Bus}){
    micIssue=issue;writes.clear();
    talk(true);poll();assert(snapshot().streaming && !snapshot().captureFailed);
    runJob();
    assert(!micOn && !fill && !snapshot().streaming && snapshot().captureFailed);
    assert(strstr(snapshot().status,issue==WatchMicIssue::Missing?"ES7210":issue==WatchMicIssue::Memory?"memòria":"I2S"));
    for(auto &b:writes)assert(b[0]!='B' && b[0]!='F');
  }
  micIssue=WatchMicIssue::None;
  inputFixture=[](int16_t *dst,size_t frames){
    std::fill_n(dst,2*frames,0);
    micFrames+=frames;hostms+=frames/24;
    if(micFrames==480*25)assert(!snapshot().noMicSignal);
    if(micFrames>=480*60){assert(snapshot().noMicSignal);Phone::talk(false);}
    return int(frames);
  };
  writes.clear();talk(true);poll();runJob();inputFixture=nullptr;
  assert(!micOn && !fill && !snapshot().streaming && strstr(snapshot().status,"sense senyal"));
  assert(!snapshot().noMicSignal && snapshot().captureFailed);
  assert(value(writes.back())=="Xvoice");
  for(auto &b:writes)assert(b[0]!='F');
  // A quiet real input after flat samples must clear the warning immediately.
  inputFixture=[](int16_t *dst,size_t frames){
    std::fill_n(dst,2*frames,0);
    micFrames+=frames;hostms+=frames/24;
    if(micFrames==480*55){assert(snapshot().noMicSignal);dst[0]=dst[1]=1;}
    if(micFrames==480*56){assert(!snapshot().noMicSignal);cancel();}
    return int(frames);
  };
  talk(true);poll();runJob();inputFixture=nullptr;
  assert(!micOn && !snapshot().noMicSignal && !snapshot().captureFailed && !snapshot().streaming);
  writes.clear();talk(true);poll();
  onTick=[](int n){if(n==20 && Phone::snapshot().answering)hostms+=90500;};
  runJob();onTick=nullptr;
  assert(!micOn && !fill && !snapshot().streaming && strstr(snapshot().status,"Sense resposta"));
  assert(value(writes.back())=="I");
  puts("BLE · chat permission, no DAC, recovered DMA overrun, silent input and specific mic errors OK");
  assert(command("Sc2") && command("Sc10") && !command("Sc0") && !Mica::Screen::coverToSleep);
  assert(command("Sr0"));
  Mica::Screen::sensorReady=true;
  Mica::locked=true;poll();
  assert(!command("^P") && !command("H?") && !command("H1432:L·luna"));
  assert(!command("Sa0") && !command("Si3") && !command("Sd4") && !command("Sv80"));
  assert(!command("Sb3") && !command("Sq1") && !command("Se1") && !command("Sg2"));
  assert(!command("Sr0") && !Mica::Screen::raiseToWake);
  assert(command("Sr2") && command("Sr00") && command("Sl3") && command("S2"));
  assert(command("Sl30") && Mica::Speech::selected().pack()==12);
  assert(command("Sa2") && command("Sd5") && command("Si-") && command("Sv999") && command("Sb9"));
  assert(command("Sg3") && command("Se11") && command("S-") && command("Sv1x"));
  assert(command("T1780000000") && command("L") && command("G13") && command("@?98124567"));
  poll();
  assert(value(writes.back())=="H1432:L·luna");
  assert(value(writes[writes.size()-2])=="S1110341123080");
  assert(value(writes[writes.size()-3])=="S201-");
  Mica::Screen::raiseToWake=true;poll();
  assert(value(writes[writes.size()-2])=="S211-");
  assert(!snapshot().access);
  event(BLE_GAP_EVENT_DISCONNECT);
  enable(false);poll();
  remember({});resuming=false;resumePeer();poll();
  assert(alwaysOn() && snapshot().mode==Advertising);
  hostms+=605000;
  poll();assert(alwaysOn() && snapshot().mode==Advertising);
  peerIdentity.val[0]++;
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);
  event(BLE_GAP_EVENT_ENC_CHANGE);
  assert(terminated==22 && !linked() && command("^P") && command("S?"));
  event(BLE_GAP_EVENT_DISCONNECT);peerIdentity.val[0]--;
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);
  event(BLE_GAP_EVENT_ENC_CHANGE);poll();
  assert(linked() && !command("^P") && !command("S?"));
  Mica::locked=false;poll();
  permanent(false,0);poll();
  permanent(true,ticket);poll();
  assert(!alwaysOn());
  Mica::locked=true;poll();
  assert(command("^P") && command("H?") && command("S?") && command("Sr0"));
  Mica::locked=false;Mica::change(saved);poll();
  puts("BLE · pocket consent, locked settings only, timeout, other bond, reconnect and revocation OK");
}
void unpair(){
  using namespace Phone;
  allowNotes(true);
  assert(snapshot().access);
  ble_gap_event stale;
  stale.type=BLE_GAP_EVENT_DISCONNECT;stale.disconnect.conn.conn_handle=17;
  assert(!Phone::event(&stale,nullptr)&&snapshot().access);
  assert(!command("@+01020304A002000000000"));assert(Studio::busy());
  event(BLE_GAP_EVENT_DISCONNECT);Studio::poll();assert(!Studio::busy());
  assert(!snapshot().access && snapshot().mode==Advertising && !Mica::agenda.title[0]);
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);
  authenticated=false;
  event(BLE_GAP_EVENT_ENC_CHANGE);
  assert(terminated==22 && command("H?"));
  event(BLE_GAP_EVENT_DISCONNECT);
  eraseBonds();poll();assert(snapshot().mode==Off&&erased==1&&Mica::radio==Mica::Radio::Off);
  resumePeer();poll();assert(!wanted && !Peer::load().valid() && snapshot().mode==Off);
  Mica::Connections::order=Mica::Connections::Order::Bluetooth;
  poll();assert(!wanted && mobile()==Mica::Connections::Mobile::Off);
  enable(true);poll();assert(mobile()==Mica::Connections::Mobile::Pairing);
  hostms+=181000;poll();assert(mobile()==Mica::Connections::Mobile::Off);
  Mica::Connections::order=Mica::Connections::Order::Manual;
  puts("BLE · stale disconnect ignored, unauthenticated peer denied and bonds erased OK");
}
int main(){
  Mica::Conversation::begin();
  std::ifstream ogg("build/test.ogg",std::ios::binary);
  Bytes clip((std::istreambuf_iterator<char>(ogg)),std::istreambuf_iterator<char>());
  assert(!clip.empty());
  for(int i=0;i<10;i++)recordingData.insert(recordingData.end(),clip.begin(),clip.end());
  start();wristAlerts();diagnostics();modules();cards();calendar();transfers();conversation();silent();silent(true);rebootPhone();automaticReturn();persistentPhone();unpair();radio();
}
