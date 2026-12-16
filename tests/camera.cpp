#include "casa_video.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <random>
#include <thread>
#include <vector>

using namespace Casa::Video;
using Bytes=std::vector<uint8_t>;

static unsigned marker(const Bytes &src,int code) {
  for(unsigned i=0;i+1<src.size();++i)if(src[i]==0xff && src[i+1]==code)return i;
  assert(false);return 0;
}
static void framing(const Bytes &file) {
  auto framer=std::make_unique<Framer>();
  auto &f=*framer;
  auto send=[&](const Bytes &bytes){
    f.reset();
    for(auto byte:bytes) {
      auto part=f.feed(byte);
      if(part!=Part::More)return part;
    }
    return Part::More;
  };
  assert(file.size()<maxJPEG && send(file)==Part::Complete && f.count==file.size());
  assert(f.width==640 && f.height==480 && f.shift==1 && !memcmp(f.jpeg,file.data(),f.count));
  assert(f.feed(0)==Part::Invalid);
  const auto sof=marker(file,0xc0);
  const auto sos=marker(file,0xda);
  Bytes b(file.begin(),file.end()-1);
  assert(send(b)==Part::More && f.feed(0xd9)==Part::Complete);
  b=file;
  // Metadata may contain arbitrary marker bytes, including a thumbnail.
  b.insert(b.begin()+2,{0xff,0xe1,0,9,0xff,0xd8,0xff,0xd9,0xff,0xda,0xff});
  // Entropy-coded data may contain stuffed FF and restart markers.
  b.insert(b.end()-2,{0xff,0x00,0xff,0xd0,0x03,0xff,0xd7});
  Bytes preamble={'-','-','H','A','\r','\n','\r','\n'};
  Bytes multipart;
  for(unsigned i=0;i<2;++i) {
    multipart.insert(multipart.end(),preamble.begin(),preamble.end());
    multipart.insert(multipart.end(),b.begin(),b.end());
  }
  unsigned count=0;
  f.reset();
  for(auto c:multipart){
    auto part=f.feed(c);
    if(part==Part::Complete){
      assert(!memcmp(f.jpeg,b.data(),b.size()) && f.count==b.size());
      f.reset();++count;
    }else assert(part==Part::More);
  }
  assert(count==2);
  assert(send(Bytes(4097,0))==Part::Invalid);
  assert(send({0xff,0xd8,0xff,0xe1,0,1})==Part::Invalid);
  assert(send({0xff,0xd8,0xff,0xd9})==Part::Invalid);
  for(unsigned which:{sof,sos}){
    b=file;b[which+3]=0;assert(send(b)==Part::Invalid);
  }
  b=file;b[sof+1]=0xc2;assert(send(b)==Part::Invalid); // progressive
  b=file;b[sof+4]=12;assert(send(b)==Part::Invalid);
  b=file;b[sos+4]=1;assert(send(b)==Part::Invalid);
  b=file;b[sof+9]=4;assert(send(b)==Part::Invalid);
  auto size=[&](unsigned w,unsigned h,Part expected,unsigned shift){
    b=file;
    b[sof+7]=uint8_t(w>>8);b[sof+8]=uint8_t(w);
    b[sof+5]=uint8_t(h>>8);b[sof+6]=uint8_t(h);
    assert(send(b)==expected);
    if(expected==Part::Complete)assert(f.shift==shift);
  };
  size(0,320,Part::Invalid,0);size(320,2,Part::Invalid,0);
  size(1921,12,Part::Large,0);size(65535,65535,Part::Large,0);
  size(1920,1081,Part::Large,0);size(1920,1080,Part::Complete,2);
  size(480,270,Part::Complete,0);size(481,271,Part::Complete,1);
  size(1440,1440,Part::Complete,2);size(1441,1439,Part::Complete,3);
  size(1080,1920,Part::Complete,2);size(400,300,Part::Complete,0);
  b=file;b.insert(b.end()-2,maxJPEG-b.size(),42);
  assert(send(b)==Part::Complete && f.count==maxJPEG);
  b.insert(b.end()-2,42);assert(send(b)==Part::Large);
  // Deterministic edits to header, lengths and prefixes. Nothing except
  // a complete bounded frame may reach esp_jpeg_decode.
  std::mt19937 rnd(0x331aca);
  b=file;
  for(int n=0;n<6000;++n){
    const auto at=rnd()%(sos+14);
    b[at]=uint8_t(rnd());
    auto part=send(b);
    if(part==Part::Complete){
      assert(f.count<=maxJPEG && f.shift<=3 && f.width && f.height);
      const auto round=(1u<<f.shift)-1u;
      auto w=(f.width+round)>>f.shift,h=(f.height+round)>>f.shift;
      assert(w*h<=maxPixels && w<=480 && h<=480);
    }
    b[at]=file[at];
  }
}

static void queue() {
  constexpr unsigned iterations=2500;
  static_assert(sizeof(Feed)<520000 && sizeof(Framer)<230000);
  auto *pipe=Feed::make(2);
  assert(pipe && !pipe->pull() && pipe->tile==2);
  pipe->retain();
  std::thread producer([&]{
    for(unsigned tick=1;tick<=iterations;++tick) {
      Plane *next=nullptr;
      while(!(next=pipe->write()))std::this_thread::yield();
      for(unsigned j=0;j<18000;j+=13)next->pixels[j]=uint16_t(tick);
      pipe->submit(180,100,false);
    }
    pipe->drop();
  });
  unsigned seen=0;
  while(seen<iterations) {
    const auto *plane=pipe->pull();
    if(!plane || plane->stamp==seen){std::this_thread::yield();continue;}
    ++seen;
    assert(plane->stamp==seen && plane->width==180 && !plane->still);
    if((seen%3)==0)std::this_thread::yield();
    for(unsigned j=0;j<18000;j+=13)assert(plane->pixels[j]==seen);
  }
  producer.join();
  assert(pipe->references==1 && pipe->write());
  pipe->abort=true;
  assert(!pipe->pull() && !pipe->write());
  pipe->drop();
  hostms=UINT32_MAX-20000;
  pipe=Feed::make(1);
  assert(pipe && pipe->write());
  hostms+=duration-1;
  pipe->submit(32,32,true);
  assert(pipe->pull()->still);
  ++hostms;
  assert(pipe->ended() && !pipe->pull() && !pipe->write());
  pipe->drop();
}

int main(int argc,char **argv) {
  assert(argc==2);
  std::ifstream in(argv[1],std::ios::binary);
  Bytes file((std::istreambuf_iterator<char>(in)),{});
  assert(!file.empty());
  framing(file);
  queue();
  std::cout<<"Camera framing, 6000 mutations, 2500 concurrent frames, 45 s deadline and wraparound OK\n";
}
