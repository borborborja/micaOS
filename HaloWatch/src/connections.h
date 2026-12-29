#pragma once
#include <atomic>
#include <stdint.h>

namespace Mica::Connections {
// Stored separately from the Wi-Fi table and the permissions of a bonded
// phone. Changing the order must never open a pairing window.
enum class Order : uint8_t { Manual, Bluetooth, Wifi };
constexpr Order decode(uint8_t n) {
  return n<=uint8_t(Order::Wifi) ? Order(n) : Order::Manual;
}
inline std::atomic<Order> order{Order::Manual};
inline std::atomic<bool> saveFailed, associated, working;
inline bool automatic(){return order!=Order::Manual;}

// Keep the saved radio order independent from the temporary power override.
// The PMU stops reporting "charging" at full charge. VBUS, not the charge
// current or a remembered percentage, is the source of truth here.
struct Dock {
  static constexpr uint8_t on=128, initial=50;
  std::atomic<uint8_t> setting{initial};
  std::atomic<bool> powered, authorized, ready, failed, trusted, live;
  static constexpr bool valid(uint8_t value){return (value&127)<=100;}
  bool enabled() const {return setting.load()&on;}
  uint8_t threshold() const {return setting.load()&127;}
  bool sample(bool ok,bool usb,bool present,int percent){
    const uint8_t value=setting.load();
    return powered=ok && usb && present && (value&on) &&
      percent>=int(value&127) && percent<=100;
  }
  Order station(Order saved) const {return powered?Order::Wifi:saved;}
};
inline Dock dock;
// When Pocket itself is on the preferred Wi-Fi, keep using that phone for
// voice and the single OpenClaw node. With no phone, route directly again.
inline bool preferWifi(){return order==Order::Wifi && associated && !dock.live;}

// Only an authenticated, subscribed link is a route. Advertising for an
// existing bond and accepting a new pairing are deliberately different.
enum class Mobile : uint8_t { Off, Pairing, Waiting, Linked };
enum class Action : uint8_t { Wait, Join, Drop, Keep };

struct Policy {
  static constexpr uint32_t grace=12000;
  Order previous=Order::Manual;
  Mobile last=Mobile::Off;
  uint32_t version=0, since=0, failedAt=0, delayMs=0;

  void joined(){delayMs=0;}
  void failed(uint32_t now){
    failedAt=now;
    delayMs=!delayMs?15000u:delayMs>=150000u?300000u:delayMs*2;
  }
  // This clock also runs behind the lock screen. All elapsed times use
  // unsigned subtraction so rollover cannot indefinitely pin either route.
  Action update(uint32_t now,Order choice,Mobile phone,uint32_t revision,
                bool enabled,bool wifi,bool busy){
    const bool changed=version!=revision || choice!=previous;
    if(changed || phone!=last){
      since=now;
      if(changed || phone==Mobile::Linked || last==Mobile::Linked)delayMs=0;
      previous=choice;version=revision;last=phone;
    }
    if(choice==Order::Manual || !enabled ||
       (choice==Order::Bluetooth && phone==Mobile::Linked))
      return wifi?Action::Drop:Action::Wait;
    if(wifi)return Action::Keep;
    if(phone==Mobile::Pairing || busy)return Action::Wait;
    if(choice==Order::Bluetooth && phone==Mobile::Waiting && now-since<grace)return Action::Wait;
    if(delayMs && now-failedAt<delayMs)return Action::Wait;
    return Action::Join;
  }
};
}
