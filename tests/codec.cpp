#include "note_format.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace NoteFormat;

int main(int argc, char **argv) {
  // Optional 24 kHz mono s16le input exercises the exact on-device
  // encoder and container with a synthetic spoken note instead of a sine.
  assert(argc == 2 || argc == 3);
  Header meta;
  meta.set(3, 1797724800, 0xafe31234);
  assert(meta.valid() && get32(meta.bytes + 8) == 1797724800);
  assert(meta.frames(0) == 0 && meta.frames(15) == 0 && meta.frames(16 + stride - 1) == 0);
  assert(meta.frames(16 + 24 * stride + 1) == samples * 24);
  meta.bytes[4] = 9;
  assert(meta.frames(100) == 0);
  int err = 0;
  auto *enc = opus_encoder_create(rate,1,OPUS_APPLICATION_VOIP,&err);
  assert(err == OPUS_OK && encoderInit(enc));
  auto *dec = opus_decoder_create(rate,1,&err);
  assert(err == OPUS_OK);
  FILE *out = fopen(argv[1],"wb");
  assert(out);
  Ogg ogg(71);
  auto flush = [&](size_t n) { assert(fwrite(ogg.data,1,n,out) == n); };
  flush(ogg.header());
  flush(ogg.tags());
  if (argc == 3) {
    FILE *source = fopen(argv[2],"rb");
    assert(source);
    assert(!fseek(source,0,SEEK_END));
    const auto length = ftell(source);
    assert(length > 0 && length < rate * 2 * 300 && !(length % 2));
    rewind(source);
    const auto frames = unsigned((length/2 + samples - 1) / samples);
    for (unsigned j = 0; j < frames; j += Ogg::batch) {
      const auto count = frames-j < Ogg::batch ? frames-j : Ogg::batch;
      for (unsigned i = 0; i < count; ++i) {
        int16_t mono[samples]{};
        assert(fread(mono,sizeof(*mono),samples,source)>0);
        Packet packet{};
        assert(packet.encode(enc,mono,i==27));
        ogg.add(count,i,packet);
      }
      flush(ogg.wrap(j+count==frames ? 4 : 0,(j+count)*960,count,payload));
    }
    assert(ftell(out)==long(Ogg::bytes(frames)));
    assert(!fclose(source) && !fclose(out));
    opus_encoder_destroy(enc);
    opus_decoder_destroy(dec);
    return 0;
  }
  unsigned marks = 0;
  double energy = 0;
  for (int j = 0; j < 3; ++j) {
    for (unsigned i = 0; i < Ogg::batch; ++i) {
      int16_t mono[samples], decoded[samples];
      for (int k = 0; k < samples; ++k)
        mono[k] = int16_t(11000 * sin((i*samples+k) * (2*M_PI*450/rate)));
      Packet packet{};
      assert(packet.encode(enc,mono,i==27));
      marks += packet.flag;
      assert(packet.decode(dec,decoded));
      for (auto v:decoded) energy += v * double(v);
      ogg.add(Ogg::batch,i,packet);
    }
    flush(ogg.wrap(j==2 ? 4 : 0,(j+1)*48000,Ogg::batch,payload));
  }
  assert(marks == 3 && energy / (rate*3) > 1e5);
  assert(ftell(out)==long(Ogg::bytes(Ogg::batch*3)));
  assert(!fclose(out));
  opus_encoder_destroy(enc);
  opus_decoder_destroy(dec);
  printf("Opus voice packets, marks, framing and incomplete writes OK\n");
}
