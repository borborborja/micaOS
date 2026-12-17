// Compile the actual ESP32 voice worker with a loopback mbedTLS socket,
// and a deterministic stereo source + 24 kHz mono playback sink.
#include "../../HaloWatch/src/openclaw_link.cpp"
#include <fstream>
#include <csignal>
using Bytes=std::vector<uint8_t>;

namespace Mica {
std::atomic<bool> locked;
int batteryPercent(){return 61;}
Forecast weather(){return {};}
Options options(){return {};}
Wifi network(){return {"loopback",""};}
Wireless::View Wireless::read(){return {};}
bool Wireless::join(bool (*stop)(),unsigned,const char *){return !stop();}
void Wireless::leave(){}
bool setNetwork(const Wifi &){return false;}
bool acquire(Radio){return true;}
void release(){}
bool ensureClock(unsigned){return false;}
}
static Bytes input;
static std::vector<int16_t> output;
static bool mic=false,pressed=false,seenSpeaker=false,released=false;
static unsigned cursor=0;
static uint32_t lastAudio=0;
static std::string mode;
static HaloAudioFill sink=nullptr;
static std::string load(const std::string &file) {
  std::ifstream src(file,std::ios::binary);
  assert(src);
  return std::string(std::istreambuf_iterator<char>(src),{});
}
bool watch_audio_claim(HaloAudioFill f){assert(f&&!sink);sink=f;return true;}
void watch_audio_release(HaloAudioFill f){assert(f==sink);sink=nullptr;}
bool watch_mic_start(){assert(!mic&&pressed);mic=true;return true;}
void watch_mic_stop(){assert(mic);mic=false;}
int watch_mic_read(int16_t *samples,size_t count,uint32_t timeout){
  assert(mic && pressed && !released && count<=960 && timeout==8);
  if(cursor>=input.size()){
    WatchClaw::push(false);
    released=true;
    return 0;
  }
  size_t n=min(min(count,(input.size()-cursor)/2),size_t(192));
  assert(n);
  for(unsigned i=0;i<n;++i){
    const int16_t v=uint16_t(input[cursor])|(uint16_t(input[cursor+1])<<8);
    samples[i*2]=samples[i*2+1]=v; cursor+=2;
  }
  std::this_thread::sleep_for(std::chrono::microseconds(n*1000000/24000));
  return int(n);
}
void delay(int ms){
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
  if(!sink && mode!="text")return;
  auto s=WatchClaw::snapshot();
  if (std::getenv("MICA_TRACE")) {
    static uint32_t last;
    if(millis()-last>250){
      fprintf(stderr,"%u s%u on%d p%d ask%d mic%d used%u done%d\n",millis(),s.state,pressed,s.push,WatchClaw::pushing.load(),mic,cursor,released);
      last=millis();
    }
  }
  if(!pressed && s.state==WatchClaw::Listening){
    pressed=true;
    WatchClaw::push(true);
    lastAudio=millis();
  }
  if(sink && millis()-lastAudio>=20){
    int16_t samples[480];
    int n=sink(samples,480);
    assert(n>=0 && n<=480);
    if(n){seenSpeaker=true;output.insert(output.end(),samples,samples+n);}
    lastAudio+=20;
  }
  if((seenSpeaker || mode=="text") && s.state==WatchClaw::Listening && Mica::answer.ready() && WatchClaw::queuedFrames==0)WatchClaw::stop();
  if(mode=="cancel" && s.state==WatchClaw::Thinking && s.task=='A') {
    WatchClaw::interrupt();
    mode="cancelling";
  }
  if(mode=="cancelling" && s.state==WatchClaw::Listening && !seenSpeaker)WatchClaw::stop();
  assert(millis()<112000);
}
int main(int argc,char **argv){
  assert(argc==4);
  std::signal(SIGPIPE,SIG_IGN);
  const std::string directory=argv[1];
  mode=argv[3];
  const auto pcm=load(directory+"/mic.pcm");
  input.assign(pcm.begin(),pcm.end());
  assert(!input.empty() && input.size()%2==0);
  using namespace WatchClaw;
  Call call{};
  call.textOnly=mode=="text";
  WiFiClientSecure peer;
  auto &cfg=call.config;
  cfg.port=uint16_t(std::stoul(argv[2]));
  strlcpy(cfg.host,mode=="host"?"different.local":"127.0.0.1",sizeof(cfg.host));
  strlcpy(cfg.ca,load(directory+(mode=="issuer"?"/wrong.pem":"/ca.pem")).c_str(),sizeof(cfg.ca));
  strlcpy(cfg.token,load(directory+"/watch-token").c_str(),sizeof(cfg.token));
  if(mode=="auth")cfg.token[0]=cfg.token[0]=='A'?'B':'A';
  assert(valid(cfg));
  strcpy(call.language,"ca");watch_set_language(WatchLanguage::Catalan);
  setPushMode(true);
  bool claimed=false,started=false;
  running=true;
  State result=runSession(call,peer,claimed,started);
  running=false;
  if(started)watch_mic_stop();
  if(claimed)watch_audio_release(fillPlayback);
  resetPlayback(nullptr);
  free(call.speaker);
  if(stopped.load() && peer.connected())sendPacket(peer,call,'C');
  peer.stop();
  if(mode=="host"||mode=="issuer")assert(result==TLSError && !pressed && !claimed);
  else if(mode=="auth")assert(result==BridgeAuth && !pressed && !claimed);
  else if(mode=="invalid")assert(result==GatewayError && !pressed);
  else if(mode=="text"){
    Mica::Answer::Text reply;
    assert(result==Idle && released && output.empty() && Mica::answer.copy(reply) && !seenSpeaker && !claimed && !call.speaker);
  }
  else if(mode=="cancelling")assert(result==Idle && released && output.empty() && !Mica::answer.ready());
  else {
    Mica::Answer::Text reply;
    if(result!=Idle || !seenSpeaker || !Mica::answer.copy(reply)){
      fprintf(stderr,"unexpected session end %u, %zu samples, ready=%d\n",result,output.size(),Mica::answer.ready());
      return 2;
    }
    assert(released && !started && claimed && !mic && cursor==input.size());
    std::ofstream outputFile(directory+"/speaker.pcm",std::ios::binary);
    outputFile.write(reinterpret_cast<const char *>(output.data()),output.size()*2);
    assert(outputFile);
    std::ofstream(directory+"/reply.txt")<<reply.value;
    printf("C++ PTT · %u to %zu frames, %zu answer bytes, %.2f s\n",cursor/2,output.size(),strlen(reply.value),millis()/1000.0);
  }
  printf("C++ %s OK\n",mode.c_str());
}
