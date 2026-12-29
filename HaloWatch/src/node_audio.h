#pragma once
#include <stddef.h>
struct cJSON;
namespace Mica::Node::Speaker {
bool prepare(const cJSON *audio);
bool play();
bool busy();
void stop();
}
