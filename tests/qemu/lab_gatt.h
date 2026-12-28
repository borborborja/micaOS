// Included from the QEMU-only copy of phone.cpp. The BLE host is emulated
// over a local socket. No client of the shipping firmware can set these flags.
namespace Phone {
static int labCommand(const char *msg){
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
  static char scratch[352];
  static unsigned pos=0;
  while(available()){
    const char c=read();
    if(c=='\n'){
      scratch[pos]=0;
      const int status=Phone::labCommand(scratch);
      LabSerial::printf("A%d\n",status);
      pos=0;
    }else if(pos+1<sizeof(scratch))scratch[pos++]=c;
  }
}
