// Only the AP and nearby radios are unavailable in QEMU. The actual
// ESP-IDF HTTP server listens on the guest's own TCP loopback interface.
#include "panel_radio.h"
#include <esp_netif.h>
#include <esp_event.h>

namespace Mica::PanelRadio {
bool begin(PortalInfo &session) {
  const auto status=esp_netif_init();
  if(status!=ESP_OK && status!=ESP_ERR_INVALID_STATE)return false;
  const auto loop=esp_event_loop_create_default();
  if(loop!=ESP_OK && loop!=ESP_ERR_INVALID_STATE)return false;
  strcpy(session.ssid,"micaOS-test");
  strcpy(session.pass,"disposable");
  strcpy(session.pin,"042155");
  return true;
}
bool search(List &result) {
  return result.add(reinterpret_cast<const uint8_t *>("Casa de prova"),-45,true) &&
         result.add(reinterpret_cast<const uint8_t *>("Escola · convidats"),-66,false);
}
bool listen(List &result){return search(result);}
void end() {}
}
