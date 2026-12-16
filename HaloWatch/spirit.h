#pragma once
#include "layer.h"

// A floating seed. The two leaves, pupils, reflections and orbiting sparks
// share the same local coordinates at every size and during transitions.
static void draw_spirit(Layer &out, float x, float y, float s, Mica::Mood mood,
                        uint32_t color, uint32_t ms, float level = 0, float gaze = 0, Mica::Tone tone = Mica::Tone::Calm) {
  using namespace Mica;
  const float t = (ms % 60000) * .001f;
  const bool gentle=tone==Tone::Gentle,question=tone==Tone::Question;
  const bool sleep=mood==Drowsy,delight=mood==Joy || mood==Spark || tone==Tone::Joyful || tone==Tone::Excited;
  const float bob = sinf(t*(sleep || gentle ? 1.5f : 2.8f))*3-(tone==Tone::Excited ? fabsf(sinf(5*t))*8:0);
  const float roll = sinf(t*1.6f)*2;
  const float glance = question ? 6 : mood==Curious ? 11 : mood==Thinking ? -8 : sinf(t*1.8f)*2;
  const float look = (glance + gaze*11);
  const float up = gentle ? 3 : question ? -9 : mood==Reading || mood==Sunrise ? 10 : mood==Thinking || mood==Stargaze ? -8 : sleep ? 6 : -2;
  const float blink = sleep ? .08f : halo_clamp01(fabsf(float(ms%3620)-1510)/82.f);
  y += s*bob;
  const auto X=[&](float a){return x+s*a;};
  const auto Y=[&](float b){return y+s*b;};
  const auto dot=[&](float a,float b,float r,uint32_t c){out.disc(X(a),Y(b),s*r,c);};
  const auto box=[&](float a,float b,float w,float h,uint32_t c,float radius=-1) {
    out.pill(X(a),Y(b),s*w,s*h,c,1,radius<0?-1:s*radius);
  };
  const uint32_t seam=halo_dim(color,132), ink=0x0C161Cu;
  const auto star=[&](float a,float b,float r,uint32_t c) {
    box(a,b,r*2,r*.46f,c);
    box(a,b,r*.46f,r*2,c);
  };
  if (!sleep) {
    star(-115,-46+roll,8+roll,0xFBD897);
    star(118,2-roll,5+.6f*roll,color);
    dot(-106,6,2.7f,seam);
    dot(98,-50-roll,4,0xFBD897);
  }
  if (mood==Orbit || mood==Thinking || mood==Spark || tone==Tone::Excited) {
    for (int i=0;i<5;i++) {
      const float a=t*3-i*.19f;
      dot(133*sinf(a),83*cosf(a),6-i,color);
    }
  }
  int direction=-1;
  if(halo_finger.down && !Mica::locked && s>.75f) {
    const auto dx=halo_finger.x-x,dy=halo_finger.y-y;
    if(dx*dx+dy*dy>400)direction=int(lroundf(atan2f(dx,-dy)*8/HALO_PI)+16)%16;
  }
  if(ui.pixel && out.companion(x,y,4.9f*s,mood,tone,ms,direction)) {
    if(mood==Speaking || mood==Listening) {
      for(int i=-2;i<=2;++i) {
        const float h=4+level*(9+6*sinf(t*19+i));
        box(105+i*7,62,4,h,color,0);
      }
    }
    return;
  }
  const float ey=-8+up;
  if (ui.pixel) {
    // All four edges snap together at any scale, including the small mascot.
    const float unit=s*7.f;
    const auto cell=[&](int a,int b,int w,int h,uint32_t c) {
      const auto x0=roundf(x+a*unit),x1=roundf(x+(a+w)*unit);
      const auto y0=roundf(y+b*unit),y1=roundf(y+(b+h)*unit);
      out.pill((x0+x1)*.5f,(y0+y1)*.5f,x1-x0,y1-y0,c,1,0);
    };
    const auto step=[&](int a,int b,int w,int h,uint32_t c) {
      cell(a+3,b,w-6,h,c);
      cell(a+1,b+1,w-2,h-2,c);
      cell(a,b+3,w,h-6,c);
    };
    const int dx=lroundf(look/7.f),dy=lroundf(ey/7.f);
    const int nod=roll>1 ? 1 : roll<-1 ? -1 : 0;
    const uint32_t light=0xE2FFF0,glint=0xF5FFFA;
    // Sprout, little feet and a three-bar level meter.
    cell(-1,-10,2,4,seam);
    cell(-4,-11,3,2,seam);
    cell(-5,-11,3,1,color);
    cell(0,-11,4,2,color);
    cell(2,-12+nod,4,2,color);
    cell(3,-12+nod,2,1,light);
    cell(-7,6,14,4,seam);
    cell(-6,7,12,3,ink);
    for (int i=-1;i<=1;i++) {
      const int h=(mood==Speaking || mood==Listening)?1+lroundf(level*(1.3f+.7f*sinf(t*19+i))):2-abs(i);
      cell(2*i-1,10-h,1,h,color);
    }
    for (int side : {-1,1}) {
      const int a=side<0?-15:11,b=delight ? -3-nod : 4+nod*side;
      cell(a,b+1,4,3,seam);
      cell(a,b,4,3,color);
      cell(a+1,b-1,2,2,light);
      cell(side<0?-7:4,9,3,2,color);
    }
    // A dark 20 by 11 window in a stepped two-tone shell.
    step(-13,-8,26,16,seam);
    step(-13,-8,26,15,color);
    step(-12,-8,24,14,light);
    step(-11,-7,22,13,color);
    step(-10,-6,20,11,ink);
    cell(-7,-6,5,1,0x354752);
    cell(-8,-5,2,1,0x354752);
    for (int side : {-1,1}) {
      const int a=side*5+dx;
      const uint32_t eye=mood==Oops ? 0xFFA8A4 : color;
      if (delight) {
        cell(a-2,dy,4,1,eye);
        cell(a-1,dy-1,2,1,eye);
        cell(a-1,dy,2,1,ink);
      } else {
        const int h=1+lroundf(blink*(gentle ? 1 : (question || mood==Curious) && side==-1 ? 4 : 3));
        if (gentle) cell(a-(side<0?1:2),dy-3,3,1,eye);
        if (question && side>0) cell(a-2,dy-4,4,1,eye);
        if (h==1) cell(a-2,dy,4,1,eye);
        else cell(a-1,dy-h/2,2,h,eye);
        if (h>2) cell(a-1,dy-h/2,1,1,glint);
      }
      if (delight || mood==Idle) cell(a-1+side,dy+2,2,1,0xFF9DA5);
    }
    if (mood==Speaking || mood==Oops) cell(dx-1,dy+1,2,2+lroundf(level),color);
    else if (!sleep) {
      cell(dx-2,dy+1,1,1,color);cell(dx+1,dy+1,1,1,color);
      cell(dx-1,dy+2,2,1,color);
    }
  } else {
    // The leaf antenna inclines in the direction of the gaze.
    box(0,-54,8,35,seam);
    dot(0,-67,5,color);
    out.arc(X(20+roll),Y(-59),s*20,s*12,4.76f,6.12f,color);
    dot(18+roll,-79,6,color);
    out.arc(X(-16+roll),Y(-57),s*16,s*10,.07f,1.30f,seam);
    box(0,40,118,71,seam,34);
    box(0,36,116,70,color,34);
    box(0,49,42,30,ink,15);
    for (int i=-1;i<=1;i++) {
      float h = (mood==Speaking || mood==Listening ? 7+level*14+3*sinf(t*19+i) : 11-abs(i)*5);
      box(8*i,51,4,h,color);
    }
    for (int side : {-1,1}) {
      const float h=delight ? -10-8*roll : 42+side*roll;
      const float a=(delight ? 103 : 78)*side;
      box(a,h+4,25,38,seam);
      box(a,h,25,38,color);
      box(a-3,h-7,11,9,0xDBFDF6);
    }
    box(0,0,180,118,seam,51);
    box(0,-5,180,116,color,51);
    box(-4,-10,168,104,0xF0FFEF,46);
    box(look*.32f,-2+up*.25f,157,92,seam,41);
    box(look*.32f,-5+up*.25f,157,92,ink,42);
    out.arc(X(-36+look*.32f),Y(-11),s*31,s*4,-1.28f,-.2f,0x31404B);
    for (int side : {-1,1}) {
      const float a=side*33+look;
      const float b=ey+side*roll*.4f;
      if (delight) {
        out.arc(X(a),Y(b+6),s*12,s*7,-1.36f,1.36f,color);
      } else {
        const float h = fmaxf(5,blink*(gentle?15:(question || mood==Curious) && side==-1 ? 41 : 31));
        if(gentle || (question && side>0)) box(a+side*2,b-22,18,4,color);
        box(a,b,sleep ? 23 : 15,h,mood==Oops ? 0xFFA8A4 : color);
        if (h>17) box(a-2,b-h*.5f+6,6,8,0xF4FEF9);
      }
      if (delight || mood==Idle) box(a+side*11,b+20,15,5,0xFEADA1);
    }
    if (mood==Speaking || mood==Oops) box(look,ey+17,19,8+level*14,color);
    else if (!sleep) out.arc(X(look),Y(ey+7),s*9,s*4,2.1f,4.18f,color);
  }
  if (mood==Reading) {
    box(-25,58,50,37,0xFCD793,7);
    box(25,58,50,37,0xF6AF7C,7);
    for (int i=0;i<2;i++) box(-25,52+i*10,30,3,ink);
  }
  if (mood==Sunrise) {
    // A warm mug, a curling wisp and a morning ray.
    out.arc(X(24),Y(57),s*11,s*6,.17f,HALO_PI-.17f,0xF5A76A);
    box(0,57,51,39,0xFFBD72,11);
    box(0,42,49,10,0xFFE6A5);
    box(0,42,38,5,0x994B35);
    for (int i=0;i<6;i++) dot(14+sinf(t*4+i)*4,32-fmodf(t*17+i*4,24),2.1f,0xAEC6BA);
    star(-101,-12+roll,7,0xFFD589);
  }
  if (mood==Bubbles) {
    box(0,ey+17,10,9,color);
    for (int i=0;i<4;i++) {
      const float k=fmodf(t*.39f+i*.25f,1);
      const float a=16+116*k,b=ey+17+25*sinf(k*4.2f)-53*k;
      out.arc(X(a),Y(b),s*(5+14*k),3*s,0,2*HALO_PI,i&1?color:0xACD5FF);
      dot(a-2-5*k,b-2-5*k,1.8f,0xECFFFF);
    }
  }
  if (mood==Stargaze) {
    for (int i=0;i<4;i++) star((i&1?1:-1)*(65+24*(i>>1)),-63+(i%3)*16,5+sinf(t*3+i)*3,0xFCE1AC);
    const auto k=fmodf(t*.46f,1.f);
    if (k<.52f) {
      for (int i=0;i<9;i++) dot(-130+510*k-i*6,-76+46*k-i*1.1f,4-i*.38f,0xFFD18C);
    }
  }
  if (mood==Hum) {
    for (int i=0;i<2;i++) {
      const float k=fmodf(t*.54f+i*.5f,1),a=97+29*k,b=44-96*k;
      dot(a,b,6,0xD6B4FF);
      box(a+4,b-10,4,23,0xD6B4FF);
      box(a+8,b-20,12,4,0xD6B4FF);
    }
    box(0,ey+17,13,9+4*sinf(t*14),color);
  }
  if (sleep) {
    out.label(t24,"z",X(94),Y(-32-roll),color,s*.96f);
    out.label(t24,"Z",X(113),Y(-52-roll),color,s*.78f);
  }
}
