// Test guest only. Multiplex opaque TCP connections on UART1 alongside
// LabSerial's simulated BLE frames. All TLS, WebSocket, signing and state
// changes remain in the application just as on the ESP32-S3.
#include <Arduino.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_rom_sys.h>
#include <lwip/sockets.h>
#include <lab_serial.h>
#include <atomic>

namespace NodeLab {
constexpr unsigned slots=4;
static std::atomic<int> sockets[slots];
static std::atomic<bool> online;

void downstream(const char *msg){
  unsigned index=unsigned(msg[1]-'0');
  if(index>=slots)return;
  int fd=sockets[index];
  if(fd<0)return;
  if(*msg=='E'){shutdown(fd,SHUT_WR);return;}
  uint8_t bytes[172];
  size_t n=strlen(msg+2);
  if(!n || n%2 || n>sizeof(bytes)*2)return;
  auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
  for(unsigned i=0;i<n;i+=2)bytes[i/2]=uint8_t(digit(msg[i+2])*16+digit(msg[i+3]));
  for(unsigned i=0;i<n/2;){
    auto sent=send(fd,bytes+i,n/2-i,0);
    if(sent<=0)return;
    i+=sent;
  }
}
static void server(void *){
  int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  sockaddr_in target{};
  target.sin_family=AF_INET;
  target.sin_port=htons(8123);
  target.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  if(fd<0 || bind(fd,reinterpret_cast<sockaddr *>(&target),sizeof(target))<0 || listen(fd,4)<0 ||
     fcntl(fd,F_SETFL,O_NONBLOCK)<0){
    esp_rom_printf("MICA FAIL node loopback\n");
    vTaskDelete(nullptr);return;
  }
  for(auto &s:sockets)s=-1;
  online=true;
  const char digits[]="0123456789abcdef";
  uint8_t data[240];
  char line[2*sizeof(data)+3]="T";
  for(;;){
    int peer=accept(fd,nullptr,nullptr);
    if(peer>=0){
      bool found=false;
      for(unsigned i=0;i<slots;i++)if(sockets[i]<0){
        sockets[i]=peer;
        LabSerial::printf("O%u\n",i);
        found=true;
        break;
      }
      if(!found)close(peer);
    }
    for(unsigned i=0;i<slots;i++){
      auto conn=sockets[i].load();
      if(conn<0)continue;
      int n=recv(conn,data,sizeof(data),MSG_DONTWAIT);
      if(n>0){
        line[1]='0'+i;
        for(int j=0;j<n;j++){
          line[j*2+2]=digits[data[j]>>4];line[j*2+3]=digits[data[j]&15];
        }
        line[2*n+2]=0;
        LabSerial::println(line);
      }else if(!n || (errno!=EAGAIN && errno!=EWOULDBLOCK)){
        sockets[i]=-1;close(conn);
        LabSerial::printf("E%u\n",i);
      }
    }
    delay(2);
  }
}
bool begin(){
  auto result=esp_netif_init();
  if(result!=ESP_OK && result!=ESP_ERR_INVALID_STATE)return false;
  result=esp_event_loop_create_default();
  if(result!=ESP_OK && result!=ESP_ERR_INVALID_STATE)return false;
  if(xTaskCreatePinnedToCore(server,"node_lab",5120,nullptr,3,nullptr,0)!=pdPASS)return false;
  const auto now=millis();
  while(!online && millis()-now<2200)delay(10);
  return online;
}
} // namespace NodeLab
