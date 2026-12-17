#include "backup_dav.h"
#include <fstream>
#include <iostream>

using namespace VoiceBackup;
int main(int argc,char **argv){
  assert(argc==6);
  Policy p;
  p.targets=dav;p.revision=1;char host[81]{};
  assert(strlen(argv[1])<sizeof(p.folder)&&strlen(argv[2])<sizeof(p.password));
  strcpy(p.folder,argv[1]);strcpy(p.login,"lab");strcpy(p.password,argv[2]);
  assert(valid(p,host));
  VoiceClip clip{214,72000,1780000000,uint8_t(atoi(argv[3]))};
  Dav client(p,[]{return false;});
  auto source=[&](uint32_t id,ClipFormat format,auto &write){
    assert(id==clip.id);
    if(format==ClipFormat::Marks){
      assert(clip.compact());
      return write(reinterpret_cast<const uint8_t *>("250\n"),4) &&
             write(reinterpret_cast<const uint8_t *>("2200\n"),5);
    }
    assert(format==(clip.compact()?ClipFormat::Ogg:ClipFormat::Wav));
    std::ifstream in(argv[4],std::ios::binary);
    uint8_t block[1871];
    while(in){
      in.read(reinterpret_cast<char *>(block),sizeof(block));
      if(in.gcount()>0 && !write(block,in.gcount()))return false;
    }
    return in.eof();
  };
  Digest result;
  const auto issue=toDav(p,clip,source,client,result);
  if(issue!=Issue(atoi(argv[5]))){
    std::cerr<<"Unexpected result "<<unsigned(issue)<<" vs "<<argv[5]<<"\n";return 1;
  }
  char out[65];result.print(out);std::cout<<out<<"\n";
}
