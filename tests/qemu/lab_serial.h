#pragma once
// Only in the QEMU test copy. Replace the physical USB endpoint with the
// guest's UART1 FIFO, keeping hc_loop, the command parser and Studio intact.
#include <Arduino.h>
#include <mutex>
#include <soc/soc.h>
#include <soc/uart_reg.h>
namespace LabSerial {
inline bool active;
inline unsigned available(){return REG_GET_FIELD(UART_STATUS_REG(1),UART_RXFIFO_CNT);}
inline char read(){return char(REG_READ(UART_FIFO_REG(1)));}
inline void text(const char *s){
  for(;*s;s++){
    while(REG_GET_FIELD(UART_STATUS_REG(1),UART_TXFIFO_CNT)>=120)delay(1);
    REG_WRITE(UART_FIFO_REG(1),uint8_t(*s));
  }
}
// Export packets come from a worker, acknowledgements from the loop task.
inline std::mutex uartLock;
inline void println(const char *s){std::lock_guard<std::mutex> hold(uartLock);text(s);text("\r\n");}
inline void printf(const char *fmt,...){
  char out[1440]; // 1 KiB portable USB block with base64 and framing
  va_list args;
  va_start(args,fmt);vsnprintf(out,sizeof(out),fmt,args);va_end(args);
  std::lock_guard<std::mutex> hold(uartLock);text(out);
}
}
namespace LabSerial {
// Only a synthetic GATT transport. The instrumented ROM still calls the
// firmware's writeCommand, notification, approval and persistence code.
inline bool gatt;
inline bool portable;
inline bool node;
inline uint8_t bytes[172];
inline uint16_t length;
inline int packet(char *out,uint16_t *n){
  memcpy(out,bytes,length);*n=length;
  return 0;
}
inline bool notify(const void *payload,size_t n){
  if(n>182)return false;
  const auto *p=static_cast<const uint8_t *>(payload);
  char line[367]={'N'};
  static const char digits[]="0123456789abcdef";
  for(size_t i=0;i<n;++i){line[1+i*2]=digits[p[i]>>4];line[2+i*2]=digits[p[i]&15];}
  println(line);
  return true;
}
void pollGATT();
}
