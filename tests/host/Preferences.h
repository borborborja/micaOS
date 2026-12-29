#pragma once
#include <cstring>
struct Preferences {
  inline static uint8_t peer[8]={};
  inline static bool hasPeer=false;
  inline static uint8_t networkOrder=0;
  inline static bool failOrder=false;
  inline static uint8_t lockMinutes=0;
  inline static bool failLockMinutes=false;
  inline static uint8_t raise=1;
  inline static uint8_t cover=0;
  inline static bool failRaise=false;
  bool phone=false;
  bool begin(const char *space,bool) { phone=!strcmp(space,"mica-pocket");return true; }
  void end(){}
  bool clear(){return true;}
  inline static uint8_t lan[1200]={},dock=50;
  inline static size_t stored=0;
  inline static bool failDock=false;
  size_t getBytesLength(const char *key){
    if(phone && !strcmp(key,"lan"))return stored;
    return phone && hasPeer && !strcmp(key,"peer")?sizeof(peer):0;
  }
  bool isKey(const char *key){return getBytesLength(key)>0;}
  bool remove(const char *key){
    if(!phone || strcmp(key,"lan") || failDock)return false;
    stored=0;return true;
  }
  int getUChar(const char *key,unsigned char d) {
    if(phone && !strcmp(key,"dock"))return dock;
    if(!strcmp(key,"lockMinutes"))return lockMinutes;
    if(!strcmp(key,"raise"))return raise;
    if(!strcmp(key,"cover"))return cover;
    return !strcmp(key,"networkOrder")?networkOrder:d;
  }
  bool getBool(const char *,bool d) { return d; }
  size_t putBytes(const char *key,const void *src,size_t n) {
    if(phone && !strcmp(key,"lan")){
      if(failDock || n>sizeof(lan))return 0;
      memcpy(lan,src,n);stored=n;
    }
    if(phone && !strcmp(key,"peer") && n==sizeof(peer)){memcpy(peer,src,n);hasPeer=true;}
    return n;
  }
  size_t getBytes(const char *key,void *dest,size_t n) {
    if(phone && !strcmp(key,"lan") && n==stored){memcpy(dest,lan,n);return n;}
    if(!getBytesLength(key)||n!=sizeof(peer))return 0;
    memcpy(dest,peer,n);return n;
  }
  int putUChar(const char *key,int v) {
    if(phone && !strcmp(key,"dock")){
      if(failDock)return 0;
      dock=uint8_t(v);
    }
    if(!strcmp(key,"cover"))cover=uint8_t(v);
    if(!strcmp(key,"raise")){
      if(failRaise)return 0;
      raise=uint8_t(v);
    }
    if(!strcmp(key,"lockMinutes")){
      if(failLockMinutes)return 0;
      lockMinutes=uint8_t(v);
    }
    if(!strcmp(key,"networkOrder")){
      if(failOrder)return 0;
      networkOrder=uint8_t(v);
    }
    return 1;
  }
  int putBool(const char *,bool) { return 1; }
};
