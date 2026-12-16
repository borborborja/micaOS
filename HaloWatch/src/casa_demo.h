#pragma once
#ifndef ARDUINO_ARCH_ESP32
#include "casa_video.h"

// Local, procedural footage for the simulator. No image, host names or
// network access are needed. Draw directly into the same RGB565 planes.
namespace Casa::Demo {
inline void garden(Video::Feed &video,bool still,unsigned elapsed) {
  auto *dst=video.write();
  if(!dst)return;
  constexpr int w=192,h=120;
  const auto box=[&](int x,int y,int width,int height,unsigned hex) {
    const auto pixel=__builtin_bswap16(uint16_t(((hex>>8)&0xf800)|((hex>>5)&0x07e0)|((hex>>3)&0x001f)));
    for(int j=y;j<y+height && j<h;++j)if(j>=0)
      for(int i=x;i<x+width && i<w;++i)if(i>=0)dst->pixels[j*w+i]=pixel;
  };
  const auto bush=[&](int x,int y,int r,unsigned tone){
    for(int j=-r;j<=r;j+=2){
      int dx=r;
      while(dx>0 && dx*dx+j*j>r*r)dx--;
      box(x-dx,y+j,2*dx+1,2,tone);
    }
  };
  box(0,0,w,64,0x88DAF4);box(0,38,w,26,0xBCEAF3);
  bush(155,19,12,0xFFEE9B);
  for(unsigned i=0;i<4;i++) {
    int x=int((elapsed/190+i*68+31)%266)-40,y=9+(i%3)*8;
    box(x,y,30,4,0xF5FFF2);box(x+6,y-4,17,5,0xF5FFF2);box(x+10,y-7,8,4,0xF5FFF2);
  }
  for(int x=-5;x<212;x+=11)bush(x,63-x%17,16,0x5EAC98);
  box(0,62,w,58,0x82C776);
  box(0,67,w,3,0x61A86D);box(0,81,w,2,0x65AD70);
  for(int i=0;i<56;i++){
    int x=(i*127)%w,y=72+(i*53)%48;
    box(x,y,4,2,0xACDC77);
    if(!(i%4))box(x+1,y-2,2,2,0xFFFFBB);
  }
  for(int k=0;k<15;k++)box(73-k*3,74+k*3,25+k*6,3,0xE2B480);
  box(35,47,95,31,0xFFE0AE);box(35,47,95,6,0xEFB087);
  box(115,17,8,20,0xBC6150);box(113,16,12,4,0x874157);
  for(int k=0;k<8;k++){
    box(46-2*k,24+3*k,72+4*k,3,0xCC5340);
    for(int i=48-2*k;i<115+2*k;i+=7)box(i,24+3*k,5,2,0xFA8262);
  }
  box(28,48,108,3,0x873944);
  for(int x:{46,103}){
    box(x-3,56,22,14,0x147783);box(x+2,55,12,16,0x613C46);
    for(int i=0;i<4;i++)box(x+3+(i%2)*5,57+(i/2)*6,4,5,0x98D7DB);
    box(x-1,70,19,2,0xC47560);
  }
  bush(85,62,7,0x8B493A);box(78,61,15,17,0x8B493A);
  box(81,61,9,17,0xAE5B41);box(87,68,2,2,0xFFD579);
  box(73,78,25,3,0xAF735E);box(70,81,31,3,0xFFE1B7);
  for(int x:{15,153,181}) {
    box(x-4,54,9,27,0x834648);box(x-1,54,4,24,0xAF6A48);
    bush(x,48,20,0x287360);bush(x-6,43,15,0x379D67);bush(x+5,35,13,0x6CB45C);
    bush(x-8,43,3,0xFFD163);bush(x+8,55,3,0xFF9953);bush(x+3,33,3,0xFFCA49);
  }
  for(int x:{-6,9,26,34,132,147,167,184,199}){
    bush(x,82+x%5,11,0x227260);bush(x+6,79+x%5,9,0x419A65);
    box(x,80,4,4,0xFFB387);box(x+6,75,3,4,0xFFE3AE);box(x+10,84,5,3,0xFF7566);
  }
  const int step=elapsed/145,walk=(int(elapsed/55)+14)%284;
  const bool right=walk<142;
  const int x=22+(right?walk:284-walk);
  const int y=101-(step%2);
  const auto fur=[&](int a,int b,int dx,int dy,unsigned c){
    box(x+(right?a:-a-dx),y+b,dx,dy,c);
  };
  box(x-14,108,33,3,0xA97E61);
  constexpr unsigned ginger=0xE96C31,orange=0xFFA242,cream=0xFFF0C4;
  fur(-15,-4,9,4,ginger);fur(-18,-10,5,9,orange);fur(-18,-13+(step%3),5,4,cream);
  for(int i:{-8,4})fur(i+(step%2)*2,2,5,6+(step%2),ginger);
  fur(-10,-6,20,10,orange);fur(-7,1,16,4,cream);
  for(int i:{-7,-2,3})fur(i,-6,2,4,ginger);
  fur(3,-11,15,13,orange);fur(3,-15,4,5,orange);fur(14,-15,4,5,orange);
  fur(6,-3,13,5,cream);fur(13,-4,2,2,0xAC5039);
  for(int i:{8,15})fur(i,-8,2,step%37==0?1:3,0x503142);
  video.submit(w,h,still);
}
} // namespace Casa::Demo
#endif
