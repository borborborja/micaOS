#include "note_format.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace NoteFormat;

int main(int argc, char **argv) {
  assert(argc == 2);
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
  assert(!fclose(out));
  opus_encoder_destroy(enc);
  opus_decoder_destroy(dec);
  printf("Opus voice packets, marks, framing and incomplete writes OK\n");
}
