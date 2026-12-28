#include "connections.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
using namespace Mica::Connections;

int main(){
  assert(decode(0)==Order::Manual && decode(1)==Order::Bluetooth && decode(2)==Order::Wifi);
  for(int n=3;n<256;n++)assert(decode(n)==Order::Manual);
  Policy p;
  uint32_t now=0xfffff000u, revision=1;
  auto order=Order::Bluetooth;
  auto mobile=Mobile::Waiting;
  bool enabled=true,active=false,busy=false;
  auto step=[&](){return p.update(now,order,mobile,revision,enabled,active,busy);};
  assert(step()==Action::Wait);
  now+=11999;assert(step()==Action::Wait);
  now++;assert(step()==Action::Join);
  active=true;p.joined();assert(step()==Action::Keep);
  // An incoming GATT handle without subscription or authentication is
  // not a reason to tear down a working Wi-Fi connection.
  mobile=Mobile::Pairing;assert(step()==Action::Keep);
  mobile=Mobile::Linked;assert(step()==Action::Drop);
  active=false;assert(step()==Action::Wait);
  mobile=Mobile::Waiting;assert(step()==Action::Wait);
  now+=9000;mobile=Mobile::Linked;assert(step()==Action::Wait);
  now+=1000;mobile=Mobile::Waiting;assert(step()==Action::Wait);
  now+=12000;busy=true;assert(step()==Action::Wait);
  busy=false;assert(step()==Action::Join);
  for(uint32_t interval:{15000u,30000u,60000u,120000u,240000u,300000u,300000u}){
    p.failed(now);
    now+=interval-1;assert(step()==Action::Wait);
    now++;assert(step()==Action::Join);
  }
  p.failed(now);mobile=Mobile::Off;++revision;
  assert(step()==Action::Join); // An edit bypasses the old backoff.
  mobile=Mobile::Pairing;assert(step()==Action::Wait);
  order=Order::Wifi;assert(step()==Action::Wait);
  mobile=Mobile::Linked;assert(step()==Action::Join);
  active=true;assert(step()==Action::Keep);
  enabled=false;assert(step()==Action::Drop);
  active=false;assert(step()==Action::Wait);
  enabled=true;assert(step()==Action::Join);
  active=true;order=Order::Manual;assert(step()==Action::Drop);
  active=false;mobile=Mobile::Off;assert(step()==Action::Wait);
  order=Order::Bluetooth;assert(step()==Action::Join);
  puts("Connection order, authenticated return, grace across wraparound, retry cap, edits, transfers and pause OK");
}
