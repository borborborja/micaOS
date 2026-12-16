#pragma once
struct Preferences {
  bool begin(const char *,bool) { return true; }
  void end(){}
  bool clear(){return true;}
  size_t getBytesLength(const char *){return 0;}
  int getUChar(const char *,unsigned char d) { return d; }
  bool getBool(const char *,bool d) { return d; }
  size_t putBytes(const char *,void *,size_t n) { return n; }
  size_t getBytes(const char *,void *,size_t) { return 0; }
  int putUChar(const char *,int) { return 1; }
  int putBool(const char *,bool) { return 1; }
};
