#pragma once

// Append-only voice format. No seek or header rewrite after a power cut.
// A complete record is one flag byte and a fixed 20 ms Opus packet.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <opus.h>

namespace NoteFormat {
constexpr int rate = 24000;
constexpr int samples = rate / 50;
constexpr int payload = 40;
constexpr int stride = payload + 1;
constexpr int headerSize = 16;

inline void put32(uint8_t *dest, uint32_t value) {
  for (int i = 0; i < 4; ++i) dest[i] = uint8_t(value >> (i * 8));
}

inline uint32_t get32(const uint8_t *src) {
  uint32_t value = 0;
  for (int i = 0; i < 4; ++i) value |= uint32_t(src[i]) << (8 * i);
  return value;
}

struct Header {
  uint8_t bytes[headerSize] = {'M','I','C','A',1,0,stride,20};
  void set(uint8_t kind, uint32_t utc, uint32_t nonce) {
    bytes[5] = kind;
    put32(bytes + 8, utc);
    put32(bytes + 12, nonce);
  }
  bool valid() const {
    return !memcmp(bytes, "MICA\1", 5) && bytes[5] <= 3 && bytes[6] == stride && bytes[7] == 20;
  }
  uint32_t frames(uint32_t size) const {
    return valid() && size >= headerSize ? (size - headerSize) / stride * samples : 0;
  }
};

inline bool encoderInit(OpusEncoder *encoder) {
  return encoder && opus_encoder_init(encoder, rate, 1, OPUS_APPLICATION_VOIP) == OPUS_OK &&
    opus_encoder_ctl(encoder, OPUS_SET_BITRATE(16000)) == OPUS_OK &&
    opus_encoder_ctl(encoder, OPUS_SET_VBR(0)) == OPUS_OK &&
    opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(0)) == OPUS_OK &&
    opus_encoder_ctl(encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE)) == OPUS_OK &&
    opus_encoder_ctl(encoder, OPUS_SET_MAX_BANDWIDTH(OPUS_BANDWIDTH_WIDEBAND)) == OPUS_OK;
}

struct Packet {
  uint8_t flag;
  uint8_t bytes[payload];
  bool encode(OpusEncoder *encoder, const int16_t *mono, bool mark) {
    flag = mark;
    return opus_encode(encoder, mono, samples, bytes, payload) == payload;
  }
  bool decode(OpusDecoder *decoder, int16_t *mono) const {
    return flag <= 1 && opus_decode(decoder, bytes, payload, mono, samples, 0) == samples;
  }
};
static_assert(sizeof(Packet) == stride && sizeof(Header) == headerSize, "unexpected padding");

// Emit ordinary Ogg Opus without a second file on the watch. Each packet
// fits one lacing value. Match the encoder's lookahead in 48 kHz units.
struct Ogg {
  static constexpr unsigned batch = 50;
  // OpusHead, OpusTags, one lacing value per packet and one header per page.
  static size_t bytes(size_t packets) {
    return 47+50+(payload+1)*packets+27*((packets+batch-1)/batch);
  }
  uint32_t serial, page = 0;
  uint8_t data[27 + batch * (1 + payload)];
  explicit Ogg(uint32_t id) : serial(id) {}
  size_t wrap(uint8_t flags, uint32_t end, unsigned count, unsigned len) {
    memset(data, 0, 27);
    memcpy(data, "OggS", 4);
    data[5] = flags;
    put32(data + 6, end);
    put32(data + 14, serial);
    put32(data + 18, page++);
    data[26] = count;
    memset(data + 27, len, count);
    const size_t size = 27 + count * (1 + len);
    uint32_t hash = 0;
    for (size_t j = 0; j < size; ++j) {
      hash ^= uint32_t(data[j]) << 24;
      for (int k = 0; k < 8; ++k)
        hash = hash & 0x80000000u ? (hash << 1) ^ 0x04c11db7u : hash << 1;
    }
    put32(data + 22, hash);
    return size;
  }
  size_t header() {
    static const uint8_t head[] = {'O','p','u','s','H','e','a','d',1,1,56,1,192,93,0,0,0,0,0};
    memcpy(data + 28, head, sizeof(head));
    return wrap(2, 0, 1, sizeof(head));
  }
  size_t tags() {
    static const uint8_t tags[] = {'O','p','u','s','T','a','g','s',6,0,0,0,'m','i','c','a','O','S',0,0,0,0};
    memcpy(data + 28, tags, sizeof(tags));
    return wrap(0, 0, 1, sizeof(tags));
  }
  void add(unsigned count, unsigned i, const Packet &packet) {
    memcpy(data + 27 + count + i * payload, packet.bytes, payload);
  }
};
}
