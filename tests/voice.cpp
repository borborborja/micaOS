#include "voice_packet.h"
#include <cassert>
#include <cstdio>
#include <cmath>

int main(int argc, char **argv) {
  assert(argc==2);
  FILE *fp=fopen(argv[1],"wb");
  assert(fp);
  VoicePacket::Codec codec;
  int16_t mono[320],decoded[320],data[960],play[480];
  uint8_t packet[VoicePacket::bytes];
  double energy=0,error=0;
  for(unsigned j=0;j<800;j++){
    for(unsigned i=0;i<320;i++)mono[i]=int16_t((i*2027+j*199)%37000-18500);
    codec.pack(packet,mono,j);
    assert(packet[0]=='V' && packet[1]==(uint8_t)j);
    assert(fwrite(packet,1,sizeof(packet),fp)==sizeof(packet));
    VoicePacket::Codec dec;
    assert(dec.unpack(decoded,packet));
    if(j==0){packet[4]=89; assert(!dec.unpack(decoded,packet));}
    for(int k=0;k<480;k++)data[k*2]=data[k*2+1]=int16_t(12500*sin((k+j*480)*M_PI/20.0));
    VoicePacket::downsample(mono,data);VoicePacket::upsample(play,mono);
    for(int k=0;k<480;k++){energy+=double(data[k*2])*data[k*2];error+=pow(data[k*2]-play[k],2);}
  }
  assert(energy>error*500);
  assert(fclose(fp)==0);
  printf("Bluetooth audio, resampling, invalid index and 800 packets OK\n");
}
