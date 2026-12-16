#include "scene.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <random>
#include <string>
#include <vector>

using Bytes=std::vector<uint8_t>;
using namespace Scene;
static Bytes file(const std::string &name) {
  std::ifstream in("build/designs/"+name+".mic2",std::ios::binary);
  assert(in.good());
  return Bytes(std::istreambuf_iterator<char>(in),{});
}
static void formulaTest(){
  auto bytes=file("formules");
  Program p;
  assert(p.load(bytes.data(),bytes.size(),0) && p.pageCount==1 && p.face);
  Data data;
  data.value[Hour24]=10;data.value[Minute]=8;data.value[Weather]=1;data.value[Battery]=73;
  data.names[0]="10:08";data.names[2]="DS";
  Context ctx{p,data,p.initial,false};
  Reader r{p.pages->start,p.end};
  const float expected[]={7,9,1,1005,2,-2,1,0,1,1,3,-3,3,-2,-1,7,1,-1,1000000,0,0,1,1,0,608,1,1,1};
  for(auto value:expected){
    Node n;assert(ctx.layer(r,n) && n.kind==Circle && fabsf(n.x-value)<.01f);
  }
  Node text,number;
  assert(ctx.layer(r,text) && !strcmp(text.text,"10:08 DS 08 001 0002 01:07"));
  assert(ctx.layer(r,number) && !strcmp(number.text,"12.3|1.25|-2"));
  assert(r.p==p.pages->targets-1);
  Session session;Route route;
  assert(!session.tap(p,data,188,233,200,route));
  assert(session.tap(p,data,189,233,200,route) && route.effect==App && !strcmp(route.id,"ritme"));
  const auto raw=file("tria");
  assert(p.load(raw.data(),raw.size(),0) && !p.face && p.pageCount==2);
  session={};unsigned seen=0;
  for(unsigned i=0;i<120;i++){
    route={};
    const uint32_t now=i?i*5000:UINT32_MAX-1900;
    assert(session.tap(p,data,233,233,now,route) && route.effect==None);
    const auto &s=session.state;
    assert(s.page==1 && s.reg[0]>=1 && s.reg[0]<=6 && s.reg[1]==i+1 && s.reg[2]==2*s.reg[0]);
    seen|=1u<<s.reg[0];
    session.clock(p,data,now+3000);assert(data.value[Elapsed]==3 && data.value[Left]==1);
    assert(!p.valid(s) && !session.tick(p,now+3999));
    assert(session.tick(p,now+4000) && s.page==0 && p.valid(s));
  }
  assert(seen==126);
}
static unsigned checked=0,accepted=0;
static void exercise(const Bytes &bytes){
  ++checked;Program p;
  if(!p.load(bytes.data(),bytes.size(),1234))return;
  ++accepted;
  assert(p.valid(p.initial));
  for(unsigned n=0;n<p.pageCount;n++){
    const auto &page=p.pages[n];Data d;
    d.value[Hour]=23;d.value[Minute]=59;d.value[Battery]=-1;d.value[Second]=58;
    d.names[0]="23:59";d.names[1]="SÁB, 25 DIC";
    Session s;s.state=p.initial;s.state.page=uint8_t(n);
    for(unsigned i=0;i<p.vars;i++)s.state.reg[i]=65535;
    Context ctx{p,d,s.state,p.face && n==1};
    Reader r{page.start,p.end};
    for(unsigned j=0;j<page.count;j++){
      Node x;
      assert(ctx.layer(r,x) && isfinite(x.x) && isfinite(x.y) && isfinite(x.opacity));
      assert(x.kind<=Companion && !x.text[80]);
      for(auto value:x.arg)assert(isfinite(value) && fabsf(value)<=1000000.1f);
    }
    assert(r.good && r.p+1==page.targets);
    for(int pos:{0,120,233,375,465}){
      Route result{};
      s.tap(p,d,pos,pos,1234,result);
      assert(s.state.page<p.pageCount && result.effect<=App);
    }
    s.tick(p,UINT32_MAX);
    assert(s.state.page<p.pageCount);
  }
}
int main(){
  formulaTest();
  for(const char *id:{"vespre","tirada","a","b"}){
    auto b=file(std::string("manual-")+id);Program p;
    assert(p.load(b.data(),b.size(),0));
    Data data;Session session{};session.state=p.initial;
    Route route;
    if(!strcmp(id,"a"))assert(!session.tap(p,data,233,233,0,route));
    else if(!strcmp(id,"b"))assert(session.tap(p,data,233,233,0,route) && session.state.reg[0]==2);
    else if(p.face)assert(session.tap(p,data,233,233,0,route) && route.effect==Assistant);
    else {
      assert(session.tap(p,data,233,208,0,route) && session.state.reg[1]==1);
      assert(session.state.reg[0]>=1 && session.state.reg[0]<=6);
      assert(session.tap(p,data,233,364,0,route) && session.state.reg[1]==0);
    }
  }
  std::mt19937 rng{52165};
  for(const char *id:{"face-marea","face-meridia","face-radar","face-refugi","app-ritme","app-pot","tria","formules","app-llanterna"}){
    auto b=file(id);Program p;
    assert(p.load(b.data(),b.size(),0));
    for(unsigned len=0;len<b.size();++len)assert(!p.load(b.data(),len,0));
    b.push_back(0);assert(!p.load(b.data(),b.size(),0));b.pop_back();
    assert(!p.load(nullptr,b.size(),0) && !p.load(b.data(),maxBytes+1,0));
    for(auto &byte:b){
      for(int bit=0;bit<8;bit++){
        byte^=1u<<bit;exercise(b);byte^=1u<<bit;
      }
    }
    for(unsigned i=0;i<1400;i++){
      auto changed=b;
      const unsigned changes=1+rng()%8;
      for(unsigned j=0;j<changes;j++)changed[rng()%b.size()]=uint8_t(rng());
      exercise(changed);
    }
  }
  printf("MICA2 · arithmetic, text, clock wrap, dice, %u mutated programs (%u still valid), no unbounded reads\n",checked,accepted);
}
