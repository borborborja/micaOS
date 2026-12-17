#include "mini.h"
#include "pet.h"
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace Mini;
std::string readApp(std::string id) {
  std::ifstream file("apps/"+id+".micaapp",std::ios::binary);
  assert(file);
  return std::string(std::istreambuf_iterator<char>(file),{});
}
int main() {
  Program app;
  std::mt19937 rng{0x0198407a};
  unsigned tested=0;
  auto accept=[&](const std::string &bytes) {return app.load(bytes.data(),bytes.size(),0x42552);};
  for(auto id:{focusId,tasksId}){
    auto pkg=readApp(id);
    assert(accept(pkg) && !strcmp(app.info.id,id));
    assert(!accept(pkg+"\n"));
    pkg[pkg.find("|1|")+1]='2';assert(!accept(pkg));
  }
  const auto native=readApp(homeId);
  assert(accept(native) && !strcmp(app.info.id,homeId));
  std::string forged=native;
  forged[forged.find("|1|")+1]='2';
  assert(!accept(forged) && !accept(native+"\n"));
  for(auto id:{"aigua","punts","daus","respira","compta","llengua","repartim","series"}) {
    auto src=readApp(id);
    assert(accept(src) && !strcmp(app.info.id,id));
    std::string dos;
    for(char c:src){if(c=='\n')dos+='\r';dos+=c;}
    assert(accept(dos));
    while(dos.back()=='\n'||dos.back()=='\r')dos.pop_back();
    assert(accept(dos));
    for(unsigned repeat=0;repeat<2500;++repeat) {
      auto broken=src;
      for(unsigned j=0;j<1+repeat%7;++j)broken[rng()%broken.size()]=char(rng());
      if(!accept(broken))continue;
      Session rt;
      for(int k=0;k<32;k++){
        rt.tick(app,rng());
        assert(app.valid(rt.state));
        auto &panel=app.page[rt.state.page];
        char buf[48];
        rt.format(buf,panel.detail,3599);
        assert(strlen(buf)<sizeof(buf));
        assert(app.press(rt.state,rng()%panel.count,rt.seed));
        assert(app.valid(rt.state));
      }
      ++tested;
    }
  }
  assert(accept(readApp("repartim")));
  for(unsigned total:{0,1,7,10,113,9999})for(unsigned people:{0,1,2,3,7,63,9999}){
    Session bill;
    bill.state.reg[0]=total;bill.state.reg[1]=people;
    assert(app.press(bill.state,2,bill.seed) && bill.state.page==1);
    const auto each=bill.state.reg[2],count=bill.state.reg[1];
    assert(count==std::max(1u,people) && each==total/count);
    assert(app.press(bill.state,0,bill.seed) && bill.state.page==2);
    assert(bill.state.reg[2]==total%count && total==each*count+bill.state.reg[2]);
    assert(app.press(bill.state,0,bill.seed) && bill.state.reg[2]==each);
    assert(app.press(bill.state,1,bill.seed) && bill.state.page==3);
    assert(app.press(bill.state,0,bill.seed) && bill.state.reg[0]==std::min(total+1,9999u));
    assert(app.press(bill.state,2,bill.seed) && bill.state.page==0);
  }
  assert(accept(readApp("aigua")));
  Session glass;
  for(int n=0;n<11;n++)assert(app.press(glass.state,0,glass.seed));
  assert(glass.state.reg[0]==8 && glass.state.reg[1]==2000);
  assert(app.press(glass.state,1,glass.seed) && glass.state.reg[1]==1750);
  assert(app.press(glass.state,2,glass.seed) && glass.state.reg[0]==0);
  assert(!app.press(glass.state,8,glass.seed));
  assert(accept(readApp("respira")));
  Session breath;breath.entered=UINT32_MAX-1000;
  assert(app.press(breath.state,0,breath.seed) && breath.state.page==1);
  assert(!breath.tick(app,2998) && breath.tick(app,2999) && breath.state.page==2);
  assert(breath.tick(app,9000) && breath.state.page==3);
  assert(accept(readApp("daus")));
  for(int i=0;i<200;++i) {
    assert(app.press(glass.state,0,glass.seed));
    assert(glass.state.reg[0]>=1 && glass.state.reg[0]<=6);
    assert(glass.state.reg[2]==glass.state.reg[0]+glass.state.reg[1]);
  }
  const std::string prefix="MICA1|t|1|0|Test|Prova\nS|0123456789abcdef|{a}|{b}|-|0\nB|B|";
  for(auto op:{"","/0","a/0","x=5","a=e","a--1","a+10000","a?0","a%0","a=a?","b?c","a+1 ","a+1  b=1",":2",":1 a=1","a=1\nE|llegeix","b+0|x","b=1\n\n","a=5\nB|Alien|system(cmd)"})assert(!accept(prefix+op));
  assert(!accept(prefix+std::string("b=1\0x",5)) && !accept(prefix+std::string(2048,'b')));
  assert(accept(prefix+"a=9999 a*9999 b=2 b/c c=6 c%b"));
  Session work;
  assert(app.press(work.state,0,work.seed));
  assert(work.state.reg[0]==9999 && !work.state.reg[1] && !work.state.reg[2]);
  for(unsigned frames:{Pet::base,Pet::full}) {
    std::vector<uint8_t> atlas(Pet::header+frames*Pet::stride);
    auto *p=atlas.data();memcpy(p,"MPX1",4);p[4]=frames;p[6]=3;memcpy(p+8,"Gat",3);
    Pet::Info info;
    assert(!Pet::read(p,atlas.size(),1,info));
    for(unsigned i=0;i<frames;i++)memset(p+Pet::header+i*Pet::stride,0x12,8);
    assert(Pet::read(p,atlas.size(),1,info));
    for(int mood=Mica::Idle;mood<=Mica::Hum;++mood)
      for(int dir=-1;dir<=16;++dir) {
        auto index=Pet::frame(info,Mica::Mood(mood),Mica::Tone::Calm,rng(),dir);
        assert(index<frames);
        if(frames==Pet::full && dir>=0 && dir<16)assert(index==57+dir);
        Pet::Pose out;
        Pet::copy(out,info,p,index);
        assert(out.pixels[0]==0x12 && out.pixels[9]==0);
      }
    p[6]=25;assert(!Pet::read(p,atlas.size(),1,info));
    p[6]=3;p[5]=12;assert(!Pet::read(p,atlas.size(),1,info));
    p[5]=0;assert(!Pet::read(p,atlas.size()-1,1,info));
  }
  std::cout<<"8 apps, 20000 mutations ("<<tested<<" valid), bounded actions, timers and MPX1 frames OK\n";
}
