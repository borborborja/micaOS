#pragma once
#include <stddef.h>
struct cJSON;
namespace Mica::Node::Speaker {
bool prepare(const cJSON *audio);
bool live(const char *pcm);
bool prepared();
bool play();
bool busy();
void stop();
}
