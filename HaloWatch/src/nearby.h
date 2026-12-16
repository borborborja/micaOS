#pragma once
#include "orbit.h"

namespace Nearby {
enum Stage { Off, Search, Compare, Waiting, Meet, Play, Score, Lost, Busy, Error };
struct Snapshot {
  Stage stage=Off;
  Orbit::Court court{};
  char name[25]{},known[25]{};
  bool left=false,waving=false,invite=false,ready=false,friends=false,greet=false;
  uint32_t code=0;
};
enum Action { None, Scan, Confirm, Greet, StartGame, Forget, Close };
Snapshot snapshot();
void act(Action a);
void move(int y);
void poll();
}
