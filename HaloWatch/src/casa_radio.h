#pragma once
#include "casa_link.h"
namespace Casa::Radio {
Issue join(const Profile &profile,bool (*stopping)());
void leave();
}
