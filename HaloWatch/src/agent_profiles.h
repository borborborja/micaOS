#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace Mica::Agents {
// The identity of the node and the agent's chat session are independent.
// The third slot may instead use the other assistant on this phone.
constexpr unsigned slots=3,other=2,limit=49;
inline bool validId(const char *id){
  if(!id || !*id || strnlen(id,limit)>=limit)return false;
  for(unsigned i=0;id[i];++i){
    const char c=id[i];
    if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||(i&&(c=='_'||c=='-'))))return false;
  }
  return true;
}
struct Profiles {
  char first[limit]="main",second[limit]={};
  uint8_t provider=0,current=0;
  // A random public identifier changes when the phone reconfigures its
  // alternative. It contains neither an endpoint nor an API key.
  uint32_t alternate=0,revision=1;
  // Appended so the beta 16/17 NVS record remains a valid prefix.
  char third[limit]={};
  bool enabled(unsigned i) const {
    return i==0 || (i==1 && *second) || (i==other && (*third || (provider && alternate)));
  }
  bool valid() const {
    return validId(first) && (!*second || (validId(second) && strcmp(first,second))) &&
           (!*third || (!provider && validId(third) && strcmp(first,third) && strcmp(second,third))) &&
           provider<=6 && (!!alternate==!!provider) && enabled(current) && revision;
  }
  bool multiple() const {return *second || *third || provider;}
  bool custom() const {return multiple() || strcmp(first,"main");}
  bool viaPhone() const {return current==other && provider;}
  const char *label(unsigned i) const {
    static const char *const names[]={"Pocket","HTTP","OpenAI","OpenRouter","Anthropic","Servidor","Mica Pont"};
    return i==0?first:i==1?second:*third?third:names[provider<=6?provider:0];
  }
  bool session(char (&out)[64]) const {
    out[0]=0;
    if(viaPhone() || !valid())return false;
    const int n=snprintf(out,sizeof(out),"agent:%s:mica",label(current));
    return n>0 && n<int(sizeof(out));
  }
  void advance(){if(!++revision)++revision;}
  unsigned next() const {
    for(unsigned n=1;n<slots;++n)if(enabled((current+n)%slots))return (current+n)%slots;
    return current;
  }
};
}
