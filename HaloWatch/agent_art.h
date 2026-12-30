#pragma once
#include "src/node.h"
#include "spirit.h"

namespace AgentArt {
using Mica::Agents::Profiles;
static uint32_t color(unsigned slot){return slot==1?0xFFB676:slot==2?0xBDB0FF:tint();}
static const char *name(const Profiles &p){return p.custom()?p.label(p.current):ui.name;}
static void paint(Layer &l,unsigned slot,float x,float y,float s,Mica::Mood mood,uint32_t accent,
                  uint32_t ms,float level=0,float gaze=0,Mica::Tone tone=Mica::Tone::Calm){
  if(slot==0){draw_spirit(l,x,y,s,mood,accent,ms,level,gaze,tone);return;}
  if(l.companion(x,y,4.9f*s,mood,tone,ms,-1,false,slot))return;
  const bool cat=slot==1;
  const auto main=color(slot);
  const uint32_t dark=cat?0x3E231E:0x211F46,face=cat?0xFFE5BD:0xDEDBFF;
  const bool thinking=mood==Mica::Thinking,listen=mood==Mica::Listening;
  const float t=ms%60000*.001f;
  const float bob=3*sinf(t*2.7f);
  const float blink=halo_clamp01(fabsf(float(ms%3850)-1660)/88);
  const float look=gaze*9+(thinking?-8:3*sinf(1.7f*t));
  const float eyes=thinking?-12:listen?-5:1;
  y+=bob*s;
  auto dot=[&](float a,float b,float r,uint32_t c){l.disc(x+a*s,y+b*s,r*s,c);};
  auto rect=[&](float a,float b,float w,float h,float r,uint32_t c){
    l.pill(x+a*s,y+b*s,w*s,h*s,c,1,r*s);
  };
  if(cat){
    // Ginger kitten. Bent ears and white cheeks remain visible at 48 px.
    for(int sign:{-1,1}){
      for(int i=0;i<5;i++){
        dot(sign*(58-3*i),-62+8*i,14+4*i,main);
        if(i>=2)dot(sign*(58-3*i),-69+8*i,4+3*i,0xCC6654);
      }
    }
    rect(0,5,170,132,62,main);
    for(int i=-1;i<2;++i)rect(i*18,-44,8,i?21:30,4,0xBF623A);
    dot(-21,32,31,face);dot(21,32,31,face);
    for(int sign:{-1,1}){
      dot(61*sign,17,8,0xF6876D);
      rect(82*sign,21,24,4,2,face);
      rect(81*sign,33,19,4,2,face);
      rect(43*sign,65,41,20,10,face);
    }
    rect(0,21,18,11,6,dark);
  }else{
    // Pocket's violet rover has a glass visor and a bobbing antenna.
    rect(0,-65,7,32,3,face);dot(0,-81,10,0x95ECD0);
    for(int sign:{-1,1}){
      rect(sign*90,1,18,57,9,main);
      rect(sign*85,1,11,39,5,dark);
      rect(sign*43,62,38,19,9,main);
    }
    rect(0,0,166,123,40,main);
    rect(0,1,143,93,30,dark);
    rect(-48,-53,27,5,2,face);
  }
  for(int sign:{-1,1}){
    float px=sign*34+look;
    rect(px,eyes,cat?20:17,5+blink*(listen?31:24),10,cat?dark:0xA0FFEA);
    if(cat&&blink>.6f)dot(px-3,eyes-7,4,0xFFF9E5);
  }
  const bool speaking=mood==Mica::Speaking;
  if(cat||speaking)rect(0,34,17,5+(speaking?14*level:0),6,dark);
  if(!cat)rect(0,29,25,5+(speaking?12*level:0),4,face);
  if(listen||speaking||thinking)for(int i=-1;i<2;i++)
    rect(108+i*9,-4,5,7+level*14+4*sinf(t*10+i),3,accent);
}
static bool pick(const Profiles &profiles,int slot){
  if(!profiles.enabled(slot)||Mica::locked||Phone::snapshot().streaming)return false;
  Mica::Node::action(Mica::Node::Action::SelectAgent,slot);
  return true;
}
static bool choose(const Profiles &p){
  if(!p.multiple())return false;
  if(tapped(388,234,80,103))return pick(p,p.next());
  if(p.enabled(1) && p.enabled(2) && tapped(78,234,80,103))
    return pick(p,(p.current+2)%3);
  return false;
}
static void shortcuts(Layer &l,const Profiles &p){
  if(!p.multiple())return;
  for(unsigned i=1;i<=unsigned(p.enabled(1)&&p.enabled(2)?2:1);++i){
    const auto slot=i==1?p.next():(p.current+2)%3;
    const auto c=color(slot);
    const int x=i==1?388:78;
    l.pill(x,230,78,94,0x1B2529,1,32);
    const bool portrait=(slot!=0 || ui.pixel) && l.companion(x,217,1.52f,Mica::Idle,Mica::Tone::Calm,0,-1,false,slot);
    if(!portrait && slot==0){
        l.pill(x,218,49,35,c,1,16);l.pill(x,218,39,25,0x162529,1,13);
        l.disc(x-8,218,3,c);l.disc(x+8,218,3,c);l.pill(x+4,196,10,7,c);
    }else if(!portrait && slot==1){
      l.disc(x-14,206,7,c);l.disc(x+14,206,7,c);
      l.pill(x,219,47,35,c,1,17);
      l.disc(x-9,217,3,0x472722);l.disc(x+9,217,3,0x472722);
      l.pill(x,227,12,8,0xFFE5BD);
    }else if(!portrait){
      l.pill(x,218,48,36,c,1,10);l.pill(x,218,39,26,0x211F46,1,8);
      l.disc(x-9,218,3,0x95ECD0);l.disc(x+9,218,3,0x95ECD0);l.disc(x,196,4,c);
    }
    l.label(t20,p.label(slot),x,254,c,.93f,68);
  }
}
}
