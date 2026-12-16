#pragma once
#include <stdint.h>
struct os_mbuf;
namespace Ancs {
using Notify=bool (*)(const char *);
void begin(Notify send);
void end();
void disconnect();
bool command(uint16_t conn,const char *input);
void receive(uint16_t conn,uint16_t attribute,const os_mbuf *packet);
void poll(uint32_t code);
}
