#pragma once

// Keep this system indicator independent of the installed face. It uses
// the same PMU sample as Battery, and never wakes the panel or polls I²C.
namespace Charge {
enum State:uint8_t { Off, Charging, Full, Usb };
static State state(const HaloBattery &b){
  if(!b.ok)return Off;
  if(b.present && b.charging)return Charging;
  if(!b.usb)return Off;
  return b.present && b.full?Full:Usb;
}
static void badge(Layer &out,const HaloBattery &b,float x,float y,bool dim=false){
  const State mode=state(b);
  if(mode==Off)return;
  const bool usb=mode==Usb,percent=b.present && b.percent>=0;
  const uint32_t ink=usb?(dim?0xA29675:0xFFCE8A):(dim?0x72A48D:0x7DF3BA);
  const float width=percent?(usb?110:mode==Full?96:88):56;
  out.pill(x,y,width,29,dim?0:usb?0x362814:0x0B3025);
  if(usb)out.label(t20,"USB",x-(percent?26:0),y,ink,.88f);
  else out.label(ic24,mode==Full?"\uf00c":"\uf0e7",x-(percent?(mode==Full?29:25):0),y,ink,.80f);
  if(percent){
    char level[8];
    snprintf(level,sizeof(level),"%d%%",b.percent);
    out.label(t20,level,x+(usb?21:10),y,ink,1,51);
  }
}
static Layer layer;
static bool visible;
static void layout(const HaloView &v,const HaloBattery &b,bool dim=false){
  const bool show=state(b)!=Off;
  if(!show && !visible)return;
  if(!layer.begin(v))return;
  // Leave the date, unlock prompt and touch targets where they are. In
  // ambient mode the badge follows the same minute shift as the hands.
  badge(layer,b,CX,dim?32:22,dim);
  layer.finish();
  visible=show;
}
}
