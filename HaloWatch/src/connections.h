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
inline bool preferWifi(){return order==Order::Wifi && associated;}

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
