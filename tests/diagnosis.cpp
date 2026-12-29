#include "diagnosis.h"
#include <cassert>
#include <thread>
#include <vector>

int main(){
  namespace D=MDiag;
  auto &j=D::log;
  uint8_t input[14]={'%',1},out[D::maxBytes]={},s[D::snapshotBytes]={7};
  assert(!j.enabled && !j.rows && !j.size());
  D::record(D::Mark);assert(!j.size());
  uint8_t report[D::reportBytes]={};
  assert(!j.report(report,sizeof(report)));
  assert(!j.request(input,sizeof(input),4));
  D::put32(input+2,0xfedcba98);
  assert(!j.request(input,13,4)&&!j.request(input,14,0));
  input[1]=0;assert(!j.request(input,14,4));input[1]=1;
  assert(j.request(input,14,4) && j.reply(out,4)==20);
  assert(!memcmp(out,input,6) && !D::read32(out+6) && !out[18] && !out[19]);
  j.set(true);assert(j.enabled && j.size()==1 && j.rows);
  assert(j.request(input,14,4)&&j.reply(out,4)==0&&j.pending);
  s[2]=4;s[3]=3;s[7]=3;s[17]=72;
  j.update(s);
  unsigned initial=j.size();assert(initial>12);
  assert(!j.report(nullptr,sizeof(report))&&!j.report(report,sizeof(report)-1));
  assert(j.report(report,sizeof(report))==D::header+D::snapshotBytes+initial*9);
  assert(report[0]=='%' && report[1]==1 && !D::read32(report+2) && !D::read32(report+6));
  assert(report[18]==1 && report[19]==initial && !memcmp(report+D::header,s,sizeof(s)));
  assert(j.pending && j.size()==initial);
  for(unsigned i=0;i<30;i++)j.update(s);
  assert(j.size()==initial);
  assert(j.reply(out,4)==168 && !j.pending && out[18]==3 && out[19]==12);
  assert(!memcmp(out+20,s,sizeof(s)) && out[64]==D::Enabled && !D::read32(out+14));
  uint32_t stream=D::read32(out+6);
  assert(stream && stream==j.activeStream());
  assert(j.request(input,14,4)&&j.reply(out,5)==0&&!j.pending);
  assert(j.request(input,14,5));hostms+=5001;
  assert(!j.reply(out,5)&&!j.pending);
  D::put32(input+6,stream);D::put32(input+10,12);
  for(unsigned i=0;i<350;i++)D::record(D::MicProblem,-int(i));
  assert(j.size()==D::capacity&&j.request(input,14,5));
  assert(j.reply(out,5)==168&&D::read32(out+14)==j.count-D::capacity);
  assert(int32_t(D::read32(out+65))==-158);
  for(unsigned i=0;i<16;++i){
    assert(j.request(input,14,5)&&j.reply(out,5)==168);
    assert(out[19]==12&&out[18]==(i==15?1:3));
    assert(int32_t(D::read32(out+65))==-158-int(12*i));
    D::put32(input+10,D::read32(out+14)+out[19]);
  }
  assert(j.request(input,14,5)&&j.reply(out,5)==60&&!out[19]);
  hostms=0xfffffff0;D::record(D::Mark);
  assert(j.request(input,14,5));hostms=24;
  assert(j.reply(out,5)==69 && D::read32(out+10)-D::read32(out+60)==40);
  j.set(false);
  assert(!j.rows&&!j.enabled&&!j.size()&&!j.activeStream());
  j.set(true,true);j.update(s);assert(j.activeStream()!=stream);
  assert(j.request(input,14,5)&&j.reply(out,5)==168&&!D::read32(out+14));
  assert(D::read32(out+65)==1);
  int16_t pcm[]={-32768,32767,500,500,0,0};
  D::Levels l;l.sample(pcm,3);l.sample(pcm,0);l.finish();
  assert(l.frames==3 && l.empty==1 && l.peak[0]==32768 && l.peak[1]==32767 && l.peak[2]==500);
  assert(j.rows[j.count-1].type==D::VoiceLevel && j.rows[j.count-1].value==333);
  j.set(false);j.set(true);l.finish();assert(j.size()==1);
  std::vector<std::thread> writers;
  for(int n=0;n<3;n++)writers.emplace_back([]{for(int i=0;i<4000;i++)MDiag::record(MDiag::Mark);});
  for(auto &t:writers)t.join();
  assert(j.size()==D::capacity && j.count==12001);
  j.set(false);
  puts("Diagnostics · consent, pages, retry, ring overflow, uptime wrap, stereo levels and erase OK");
}
