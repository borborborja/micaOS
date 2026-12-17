// QEMU has no Wi-Fi. Connect the guest's own TCP loopback to an opaque
// UART1 byte stream, consumed by a disposable Home Assistant or WebDAV server.
// All HTTP, certificates, authentication and JSON stay in production code.
#include "casa_radio.h"
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_rom_sys.h>
#include <lwip/sockets.h>
#include <soc/soc.h>
#include <soc/uart_reg.h>

namespace Casa::Radio {
namespace {
static std::atomic<bool> ready;
static void byteOut(unsigned value) {
  while(REG_GET_FIELD(UART_STATUS_REG(1),UART_TXFIFO_CNT)>=120)delay(1);
  REG_WRITE(UART_FIFO_REG(1),value&255u);
}
static unsigned available(){return REG_GET_FIELD(UART_STATUS_REG(1),UART_RXFIFO_CNT);}
static uint8_t byteIn(){
  while(!available())delay(1);
  return uint8_t(REG_READ(UART_FIFO_REG(1)));
}
static void length(unsigned n){byteOut(n);byteOut(n>>8);}
static void relay(void *ptr) {
  const int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  sockaddr_in target{};
  target.sin_family=AF_INET;
  target.sin_port=htons(8123);
  target.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  if(fd<0 || bind(fd,reinterpret_cast<sockaddr *>(&target),sizeof(target))<0 || listen(fd,3)<0) {
    esp_rom_printf("MICA FAIL loopback %d\n",errno);
    vTaskDelete(nullptr);return;
  }
  ready=true;
  uint8_t buffer[1024];
  for(;;) {
    int peer=accept(fd,nullptr,nullptr);
    if(peer<0){delay(5);continue;}
    length(0xffff);
    bool sent=false,received=false;
    const auto since=millis();
    while(!sent || !received) {
      if(!sent) {
        const auto n=recv(peer,buffer,sizeof(buffer),MSG_DONTWAIT);
        if(n>0) {
          length(unsigned(n));
          for(int i=0;i<n;i++)byteOut(buffer[i]);
        } else if(!n || (errno!=EAGAIN && errno!=EWOULDBLOCK) || millis()-since>300000) {
          length(0);
          sent=true;
        }
      }
      if(!received && available()>=2) {
        unsigned n=byteIn();n|=unsigned(byteIn())<<8;
        if(!n) {
          received=true;
          shutdown(peer,SHUT_WR);
        } else {
          while(n) {
            unsigned part=min(n,unsigned(sizeof(buffer)));
            for(unsigned i=0;i<part;i++)buffer[i]=byteIn();
            for(unsigned pos=0;!sent && pos<part;){
              const auto written=send(peer,buffer+pos,part-pos,0);
              if(written<=0){length(0);sent=true;}
              else pos+=unsigned(written);
            }
            n-=part;
          }
        }
      } else delay(1);
    }
    close(peer);
  }
}
}
// Only the HTTPS update fixture drives the emulated UART1 at 4 Mbaud.
// The default 115200 baud holds up the TLS peer for over four minutes.
void fastRelay(){REG_WRITE(UART_CLKDIV_REG(1),10);}
static Issue loopback(bool (*stopping)()) {
  if(ready)return Issue::Ok;
  const auto status=esp_netif_init();
  if(status!=ESP_OK && status!=ESP_ERR_INVALID_STATE)return Issue::Wifi;
  const auto loop=esp_event_loop_create_default();
  if(loop!=ESP_OK && loop!=ESP_ERR_INVALID_STATE)return Issue::Wifi;
  if(xTaskCreatePinnedToCore(relay,"HA relay",4608,nullptr,3,nullptr,0)!=pdPASS)return Issue::Memory;
  const auto since=millis();
  while(!ready && !stopping() && millis()-since<2500)delay(10);
  return ready?Issue::Ok:Issue::Wifi;
}
Issue join(const Profile &profile,bool (*stopping)()) {
  if(strcmp(profile.view.host,"127.0.0.1") || profile.view.port!=8123 || !profile.view.tls || !profile.view.custom)
    return Issue::Network;
  return loopback(stopping);
}
bool joinDav(bool (*stopping)()){return loopback(stopping)==Issue::Ok;}
void leave(){}
} // namespace Casa::Radio
