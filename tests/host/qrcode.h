#pragma once
using esp_qrcode_handle_t=const uint8_t *;
struct esp_qrcode_config_t { void (*display)(esp_qrcode_handle_t); int size,level; };
constexpr int ESP_QRCODE_ECC_LOW=0;
inline int esp_qrcode_get_size(esp_qrcode_handle_t) { return 0; }
inline bool esp_qrcode_get_module(esp_qrcode_handle_t,int,int) { return false; }
inline void esp_qrcode_generate(esp_qrcode_config_t *,const char *) {}
