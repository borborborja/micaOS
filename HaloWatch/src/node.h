#pragma once
#include <stddef.h>
#include <stdint.h>
#include "agent_profiles.h"

enum class WatchMicIssue : uint8_t;
namespace Mica::Node {
enum class Phase : uint8_t {
  Empty, Review, Paused, Waiting, Connecting, Approval, Online, NodeOnly,
  NoNetwork, Clock, Certificate, Refused, Storage, Interrupted, Expired, Fault
};
enum class Action : uint8_t { None, Allow, Cancel, Pause, Resume, Forget, Abort, Retry, SetVoice, SelectAgent };
// Numeric values are shared with Pocket. Legacy preserves the previous
// on-device/remote choice on upgrade until an explicit selection is made.
enum class VoiceMode : uint8_t { Legacy, Note, Dictation, Android, Realtime };
inline bool validMode(uint64_t n){return n>=1 && n<=unsigned(VoiceMode::Realtime);}
enum class Voice : uint8_t { Idle, Recording, Dictating, Thinking, Synthesizing, Playing,
                             MicError, NoSpeech, NoTranscript, TextReply, Interrupted,
                             NeedPhone, NoteError, TalkError, Sending, Opening };
// Wire order matches Pocket’s AgentActivity.Task. Only these values can be displayed.
enum class Task : uint8_t { Wait, Tool, Search, Browse, Read, Write, Exec, Memory, Calendar, Message, Agent, Image, Timer, Error, Workspace, Context, Model, None=255 };
struct Status {
  Phase phase=Phase::Empty;
  bool paired=false, active=false, pocket=false, chat=false, thinking=false, reply=false;
  char host[104]={}, fingerprint[9]={};
  uint32_t review=0;
  Voice voice=Voice::Idle;
  Task task=Task::None;
  WatchMicIssue micIssue{};
  VoiceMode voiceMode=VoiceMode::Legacy;
  Agents::Profiles profiles;
  uint16_t level=0;
  bool noMicSignal=false;
  // A paused or unpaired node is not the first OpenClaw agent. Pocket
  // can still be using a different provider while the node is paused.
  unsigned conversation() const {return paired && active?profiles.current:Agents::slots;}
};
#if defined(ARDUINO_ARCH_ESP32) || defined(MICA_NODE_TEST)
void begin();
void poll();
bool receive(const void *p,size_t n,uint32_t epoch);
bool reviewing();
Status status();
void action(Action what,uint32_t review=0);
bool ask(const char *text);
bool answer(char *buffer,size_t cap);
void dismissReply();
bool talk(bool down,bool spoken);
void cancelVoice();
#else
// The desktop simulator has no credentials, radio or gateway.
inline void begin(){}
inline void poll(){}
inline bool receive(const void *,size_t,uint32_t){return false;}
inline bool reviewing(){return false;}
inline Status status(){return {};}
inline void action(Action,uint32_t=0){}
inline bool ask(const char *){return false;}
inline bool answer(char *,size_t){return false;}
inline void dismissReply(){}
inline bool talk(bool,bool){return false;}
inline void cancelVoice(){}
#endif
} // namespace Mica::Node
