#pragma once
#include "device.h"
#include "text_wire.h"

namespace Mica::PanelRadio {
struct List {
  static constexpr unsigned limit=16;
  struct Row { char ssid[33]={}; int signal=0; bool password=false; };
  Row rows[limit];
  unsigned count=0;
  bool add(const uint8_t *name,int signal,bool password) {
    if (!name || count==limit) return false;
    const auto *s=reinterpret_cast<const char *>(name);
    const auto n=strnlen(s,33);
    if (!n || n>32 || !cleanText(name,n))return false;
    for (unsigned i=0;i<count;++i)if (!strcmp(rows[i].ssid,s))return false;
    auto &row=rows[count++];
    memcpy(row.ssid,s,n+1);
    row.signal=signal;
    row.password=password;
    return true;
  }
};
// On-watch discovery always runs with the phone and access point off.
bool startScan();
int scanCount(); // -1 running, -2 failed
List::Row row(unsigned index);
void clearScan();
bool probe();
bool begin(PortalInfo &session);
bool search(List &result);
bool listen(List &result);
void end();
}
