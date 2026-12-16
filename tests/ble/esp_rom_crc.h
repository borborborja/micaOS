#pragma once
#include <zlib.h>
inline uint32_t esp_rom_crc32_le(uint32_t init,const uint8_t *p,size_t n) {return crc32(init,p,n);}
