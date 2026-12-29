#pragma once
#include <random>

// Exercise the production enrollment, persistence and revocation path, with
// a synthetic PMU and station. Only the test executable can start a listener,
// explicitly on loopback. Nothing inspects the workstation's Wi-Fi or bonds.
constexpr int WL_CONNECTED=3,MALLOC_CAP_8BIT=2;
inline struct {
  bool ok=true,usb=true,present=true;
  int percent=50;
} powerSample;
inline auto halo_battery(){return powerSample;}
inline struct {
  int status() const {return WL_CONNECTED;}
  std::string SSID() const {return "Prova";}
  uint32_t localIP() const {return htonl(0xc0000201);}
  uint32_t subnetMask() const {return htonl(0xffffff00);}
} WiFi;
inline void esp_fill_random(uint8_t *p,size_t n){
  static std::random_device rng;
  while(n--)*p++=uint8_t(rng());
}
using TaskHandle_t=void *;
inline TaskHandle_t xTaskGetCurrentTaskHandle(){return nullptr;}
namespace Mica::TLS {inline TaskHandle_t pocketOwner;}
inline bool issueOnly=true;
inline int xTaskCreatePinnedToCoreWithCaps(void (*run)(void *),const char *,int,void *arg,
                                          int,TaskHandle_t *,int,int){
  if(issueOnly)run(arg);
  return pdPASS;
}
inline void vTaskDeleteWithCaps(void *){}
