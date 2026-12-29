#pragma once
#include "../../HaloWatch/src/panel_radio.h"

// All state is volatile and uses synthetic networks. The verifier and the
// W1 codec are shared with the firmware, never the host's network stack.
namespace Mica::Wireless {
Table laboratory;
View fixtureStatus;
View read(){
  auto view=laboratory.view();
  if(view.revision==fixtureStatus.revision){
    view.last=fixtureStatus.last;view.state=fixtureStatus.state;
  }
  return view;
}
const char *update(const uint8_t *raw,size_t size,View &result,bool apply){
  if(locked || closing || otaPending)return "!busy";
  Table next;
  if(auto error=decode(raw,size,laboratory,next))return error;
  if(apply && !next.same(laboratory)){
    next.advance();
    auto current=next.view();
    next.retain(current,laboratory,fixtureStatus);
    laboratory=next;
    fixtureStatus=current;
  }
  result=next.view();
  wipe(&next,sizeof(next));
  return nullptr;
}
}
