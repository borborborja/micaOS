#pragma once
#include <cmath>
#include <stdint.h>

namespace HaloRaise {
// The interrupt only says that something moved. Look for a rotation of
// the display (either wrist), or a straight lift and braking, followed
// by a short, steady reading pose. No fixed mounting polarity is assumed.
struct Gesture {
  float xTurn=0,yTurn=0,firstZ=0,lastZ=0;
  uint32_t previous=0,liftAt=0;
  unsigned steady=0,up=0,brake=0;
  bool tilted=false,impact=false;

  static int16_t word(const uint8_t *p){return int16_t(p[0]|(uint16_t(p[1])<<8));}
  bool sample(const uint8_t *data,uint32_t elapsed){
    // Consecutive AX_L .. GZ_H, ±8 g and ±512 degrees/s, little endian.
    const float x=word(data)/4096.f,y=word(data+2)/4096.f,z=word(data+4)/4096.f;
    const float gx=word(data+6)/64.f,gy=word(data+8)/64.f,gz=word(data+10)/64.f;
    const float a2=x*x+y*y+z*z,az=std::fabs(z);
    // Some lots do not output any accelerometer data until both
    // sensors are ready. An empty first frame is not a free fall.
    if(elapsed<95 && a2==0)return false;
    const unsigned dt=previous?elapsed-previous:0;
    if(!previous)firstZ=az;
    if(dt>65){steady=0;up=brake=0;}
    previous=elapsed;
    if(a2>2.6f*2.6f || a2<.35f*.35f)impact=true;
    // A straight pickup from a table has little angular velocity.
    if(a2>1.10f*1.10f && az>.65f){
      if(!up)liftAt=elapsed;
      ++up;
    }
    if(up>=2 && elapsed-liftAt>=120 && a2<.90f*.90f && az>.55f)++brake;
    // Wait for the gyroscope to settle (60 ms + 3/ODR). Ignore spins
    // about the screen normal. Integrate signed rate, not vibration.
    if(elapsed>=95 && dt && dt<=65){
      xTurn+=gx*dt*.001f;
      yTurn+=gy*dt*.001f;
      if(xTurn*xTurn+yTurn*yTurn>10*10 ||
         (az-firstZ>.22f && gx*gx+gy*gy>35*35))tilted=true;
      if(az>.45f && a2>.84f*.84f && a2<1.16f*1.16f &&
         std::fabs(z-lastZ)<.075f && gx*gx+gy*gy+gz*gz<36*36)steady+=dt;
      else steady=0;
    }
    lastZ=z;
    return !impact && steady>=70 && (tilted || brake>=2);
  }
};

// QMI8658A, sections 5.10 and 12. WoM has NO sensor output. Stop it
// through CTRL9, run 6DOF briefly, then restore low-power WoM even on
// cancellation or a failed transfer. Advance from the frame task only.
// No delays, I2C in ISRs, or additional tasks during light sleep.
struct Probe {
  enum Phase {Idle,Stop,Command,Acknowledge,Stream,Reset};
  Phase phase=Idle;
  uint8_t threshold=150;
  bool restoring=false,failed=false;
  unsigned retries=0;
  uint32_t since=0,last=0;
  Gesture gesture;
  bool busy() const {return phase!=Idle;}
  bool start(uint32_t now){
    if(busy() || failed)return false;
    phase=Stop;
    restoring=false;
    since=now;
    retries=0;
    gesture={};
    return true;
  }
  void enter(Phase next,uint32_t now){phase=next;since=now;}
  template<class Bus> void recover(Bus &bus,uint32_t now){
    // A reset also shuts down a gyroscope whose stop write was lost.
    restoring=true;
    if(++retries>2){
      bus.write(8,0);
      bus.write(2,0x40);
      failed=true;
      phase=Idle;
      return;
    }
    bus.write(0x60,0xB0);
    enter(Reset,now);
  }
  template<class Bus> bool stop(Bus &bus,uint32_t now){
    if(!bus.write(2,0x40) || !bus.write(8,0)){recover(bus,now);return false;}
    enter(Command,now);
    return true;
  }
  template<class Bus> bool tick(Bus &bus,uint32_t now,bool listen){
    const uint32_t elapsed=now-since;
    uint8_t raw[12];
    switch(phase){
      case Idle:return false;
      case Stop:
        if(!listen){phase=Idle;return false;}
        stop(bus,now);
        return false;
      case Reset:
        if(elapsed<20)return false;
        if(bus.read(0x4D,raw,1) && raw[0]==0x80)stop(bus,now);
        else if(elapsed>120)recover(bus,now);
        return false;
      case Command:
        if(elapsed<18)return false;  // 2/ODR after CTRL7 shutdown
        if(!listen)restoring=true;
        if((restoring && !bus.write(3,0x2C)) ||
           !bus.write(0x0B,restoring?threshold:0) || !bus.write(0x0C,0xA0) ||
           !bus.write(0x0A,8))recover(bus,now);
        else {enter(Acknowledge,now);ack=false;}
        return false;
      case Acknowledge:
        if(!bus.read(0x2D,raw,1) || elapsed>170){recover(bus,now);return false;}
        if(!ack){
          if(raw[0]&0x80){
            if(!bus.write(0x0A,0))recover(bus,now);
            else ack=true;
          }
          return false;
        }
        if(raw[0]&0x80)return false;
        if(restoring){
          if(bus.write(8,1) && bus.write(2,0x48))phase=Idle;
          else recover(bus,now);
        }else if(!listen){
          restoring=true;
          stop(bus,now);
        }else if(bus.write(3,0x26) && bus.write(4,0x56) && bus.write(8,3)){
          // Both sensors, normal mode, 112.1 Hz.
          last=now;
          enter(Stream,now);
        }else recover(bus,now);
        return false;
      case Stream:{
        if(listen && elapsed<1000 && (elapsed<36 || now-last<10))return false;
        last=now;
        const bool ok=listen && elapsed<1000 && bus.read(0x35,raw,12);
        const bool raised=ok && gesture.sample(raw,elapsed);
        if(raised || !ok || gesture.impact){
          restoring=true;
          stop(bus,now);
        }
        return raised;
      }
    }
    return false;
  }
  bool ack=false;
};
} // namespace HaloRaise
