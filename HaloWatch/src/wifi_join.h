#pragma once
#include "wifi_list.h"

namespace Mica::Wireless {
enum class Phase { Connecting, Rejected, Ready, WrongNetwork };

// The clock and radio are injected so the ESP32 and host tests run the same
// retry policy, including wraparound, changing credentials and cancellation.
// Return a 1-based position, or zero. Never roam during an active session.
template<class Driver,class Stop>
unsigned associate(const Table &list,Driver &driver,Stop stop,unsigned timeout,const char *only=nullptr){
  if(!list.enabled || !list.count || !timeout || stop())return 0;
  if(only && strcmp(list.rows[0].ssid,only))return 0;
  const uint32_t start=driver.now();
  if(!driver.enable())return 0;
  Candidates found;
  if(!only && list.count>1 && !stop())driver.discover(list,found);
  unsigned tried=0;
  while(!stop() && uint32_t(driver.now()-start)<timeout){
    const int i=found.take(list,tried);
    if(i<0 || (only && i))break;
    const auto &row=list.rows[i];
    const uint32_t when=driver.now();
    const uint32_t elapsed=when-start;
    if(elapsed>=timeout)break;
    // Reserve a share for other visible networks after a bad password.
    // If scanning was unavailable, reserve time for each remaining SSID.
    unsigned remaining=1;
    if(!only){
      const unsigned possible=found.visible&~tried;
      for(unsigned j=0;j<list.count;j++){
        const unsigned bit=1u<<j;
        if(possible?(possible&bit):!(bit&(tried|found.incompatible)))++remaining;
      }
    }
    const unsigned budget=timeout-elapsed;
    unsigned span=budget;
    if(remaining>1){
      const unsigned reserve=2600*(remaining-1);
      span=budget>=2600*remaining?budget-reserve:budget/remaining;
      if(span>5400)span=5400;
    }
    driver.connect(row);
    while(!stop() && uint32_t(driver.now()-start)<timeout && uint32_t(driver.now()-when)<span){
      const auto phase=driver.phase(row);
      if(phase==Phase::Ready)return stop()?0:unsigned(i+1);
      // The ESP32 Arduino driver can briefly report the preceding STA
      // failure while the next association is running.
      if(phase==Phase::WrongNetwork ||
         (phase==Phase::Rejected && uint32_t(driver.now()-when)>=1650))break;
      driver.wait(50);
    }
    driver.disconnect();
    if(only || list.count==1 || stop() || uint32_t(driver.now()-start)>=timeout)break;
    driver.wait(120);
  }
  return 0;
}
}
