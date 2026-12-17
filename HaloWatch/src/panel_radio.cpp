#include "panel_radio.h"
#include <WiFi.h>
#include <esp_wifi.h>

namespace Mica::PanelRadio {
bool begin(PortalInfo &session) {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  if (!WiFi.mode(WIFI_AP)) return false;
  // Generate only after the RF subsystem has started. A new SSID prevents
  // a phone from reusing a saved password after the previous session.
  snprintf(session.ssid,sizeof(session.ssid),"micaOS-%04X",unsigned(esp_random()&65535));
  snprintf(session.pass,sizeof(session.pass),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
  snprintf(session.pin,sizeof(session.pin),"%06lu",(unsigned long)(esp_random()%1000000));
  if (!WiFi.softAP(session.ssid,session.pass,6,false,1,false,WIFI_AUTH_WPA2_PSK,WIFI_CIPHER_TYPE_CCMP)) return false;
  wifi_config_t actual{};
  if (esp_wifi_get_config(WIFI_IF_AP,&actual)!=ESP_OK ||
      actual.ap.authmode!=WIFI_AUTH_WPA2_PSK || actual.ap.pairwise_cipher!=WIFI_CIPHER_TYPE_CCMP ||
      actual.ap.max_connection!=1 || memcmp(actual.ap.ssid,session.ssid,strlen(session.ssid)+1) ||
      memcmp(actual.ap.password,session.pass,strlen(session.pass)+1)) return false;
  // AP_START can precede the interface address on first boot.
  const auto started=millis();
  while (WiFi.softAPIP()!=IPAddress(192,168,4,1)) {
    if (millis()-started>=1500) return false;
    delay(15);
  }
  return true;
}

bool search(List &result) {
  // The driver requires a station interface for scanning. No STA connection
  // is made. Listen for beacons only and discard the driver's list immediately.
  if (!WiFi.mode(WIFI_AP_STA)) return false;
  const bool ok=listen(result);
  if (!WiFi.mode(WIFI_AP)) { portalClose(); return false; }
  return ok;
}

bool listen(List &result) {
  wifi_scan_config_t request{};
  request.scan_type=WIFI_SCAN_TYPE_PASSIVE;
  request.scan_time.passive=120;
  request.home_chan_dwell_time=60;
  uint16_t n=List::limit*2;
  auto *records=static_cast<wifi_ap_record_t *>(ps_calloc(n,sizeof(wifi_ap_record_t)));
  bool ok=records && esp_wifi_scan_start(&request,true)==ESP_OK &&
          esp_wifi_scan_get_ap_records(&n,records)==ESP_OK;
  if (ok) {
    for(unsigned i=0;i<n;++i) {
      const auto &r=records[i];
      if(r.authmode==WIFI_AUTH_OPEN || r.authmode==WIFI_AUTH_WPA2_PSK ||
          r.authmode==WIFI_AUTH_WPA_WPA2_PSK || r.authmode==WIFI_AUTH_WPA3_PSK ||
          r.authmode==WIFI_AUTH_WPA2_WPA3_PSK)
        result.add(r.ssid,r.rssi,r.authmode!=WIFI_AUTH_OPEN);
    }
  } else esp_wifi_clear_ap_list();
  free(records);
  return ok;
}

void end() {
  // softAPdisconnect() first resets a running AP to an open network.
  // Stop the non-persistent driver directly instead.
  WiFi.mode(WIFI_OFF);
}
}
