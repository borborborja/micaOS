#pragma once
#include <stdint.h>
#include <string.h>

namespace Mica {
// Digits are the dial numbers on the appearance wire. 4–7 are Studio
// slots. Letters identify passive widgets, never executable app indexes.
// The empty string retains the factory carousel and the old Casa shortcut.
struct HomeOrder {
  static constexpr char codes[]="0123456789DWALRBVHPT";
  static constexpr unsigned limit=sizeof(codes)-1;
  char pages[limit+1]{};

  static bool clock(char c){return c>='0' && c<='9';}
  static bool installed(unsigned dial){return dial>=4 && dial<=7;}
  bool custom() const {return pages[0]!=0;}
  int size() const {return int(strnlen(pages,limit));}
  int find(char c) const {
    for(int i=0;i<int(limit) && pages[i];++i)if(pages[i]==c)return i;
    return -1;
  }
  int clocks() const {
    int count=0;
    for(int i=0;i<int(limit) && pages[i];++i)if(clock(pages[i]))++count;
    return count;
  }
  bool valid() const {
    if(pages[limit])return false;
    uint32_t seen=0;
    for(const char *p=pages;*p;++p){
      const char *entry=strchr(codes,*p);
      if(!entry)return false;
      const uint32_t bit=1u<<(entry-codes);
      if(seen&bit)return false;
      seen|=bit;
    }
    return !seen || (seen&1023);
  }
  bool insert(char c,int at){
    const int n=size();
    if(!c || !strchr(codes,c) || find(c)>=0 || n>=int(limit) || at<0 || at>n)return false;
    memmove(pages+at+1,pages+at,n-at+1);
    pages[at]=c;
    return true;
  }
  bool append(char c){return insert(c,size());}
  bool remove(char c){
    const int i=find(c);
    if(i<0 || (clock(c) && clocks()==1))return false;
    memmove(pages+i,pages+i+1,size()-i);
    return true;
  }
  bool move(int from,int to){
    const int n=size();
    if(from<0 || from>=n || to<0 || to>=n || from==to)return false;
    const auto c=pages[from];
    if(from<to)memmove(pages+from,pages+from+1,to-from);
    else memmove(pages+to+1,pages+to,from-to);
    pages[to]=c;
    return true;
  }
  char adjacent(char current,int direction,bool clocksOnly=false) const {
    const int n=size();
    int i=find(current);
    if(i<0)i=direction<0?0:-1;
    for(int j=0;j<n;++j){
      i=(i+(direction<0?n-1:1))%n;
      if(!clocksOnly || clock(pages[i]))return pages[i];
    }
    return '0';
  }
  unsigned firstClock() const {return unsigned(adjacent(0,1,true)-'0');}

  // The Studio inventory is authoritative even after a power cut between
  // a file and an NVS write. Never land on a deleted dial or empty home.
  HomeOrder visible(uint16_t dialMask,bool pinned,bool focus=false,bool tasks=false) const {
    HomeOrder out;
    int n=0;
    const char *list=custom()?pages:"01234567";
    for(int i=0;i<int(limit) && list[i];++i){
      const char c=list[i];
      if((c=='P' && !focus) || (c=='T' && !tasks))continue;
      if(clock(c) ? !(dialMask&(1u<<(c-'0'))) : (c=='H' && !pinned))continue;
      out.pages[n++]=c;
    }
    if(!out.clocks())out.insert('0',0);
    if(pinned && out.find('H')<0)out.insert('H',1);
    return out;
  }
  void include(unsigned dial,uint16_t mask){
    if(dial>9)return;
    if(!custom() && dial>=8)*this=visible(mask,false);
    if(custom())append(char('0'+dial));
  }
  void uninstall(unsigned dial){
    if(!installed(dial) || find(char('0'+dial))<0)return;
    if(clocks()==1)insert('0',0);
    remove(char('0'+dial));
  }
};
static_assert(HomeOrder::limit<=32 && sizeof(HomeOrder)==21,"Stable home layout");
}
