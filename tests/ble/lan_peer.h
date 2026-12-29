#pragma once
#include "../../HaloWatch/src/pocket_lan.cpp"
#include <chrono>
#include <csignal>
#include <thread>

// The native client and the disposable Android emulator share a loopback
// listener. The only radio being simulated here is association and NAT. All
// pairing, TLS, frames, ownership changes and permissions use watch code.
namespace LocalFixture {
using namespace Phone::Lan;
struct Timer {
  static uint32_t now(){
    using namespace std::chrono;
    return uint32_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
  }
  static void wait(int ms){std::this_thread::sleep_for(std::chrono::milliseconds(ms));}
  static bool locked(){return Mica::locked.load();}
};

struct PeerServer {
  std::thread worker;
  ~PeerServer(){stop();}
  void stop(){
    if(worker.joinable()){
      runtime.load()->ch.run=false;
      worker.join();
    }
  }
  void start(Socket &socket,bool emulate=false){
    worker=std::thread([&socket,emulate]{
      auto &r=*runtime.load();
      auto &ch=r.ch;
      Server tls;
      assert(tls.init(r.saved.id,entropy,nullptr));
      Listener<Timer> listener{ch,tls,0x7f000001,0xff000000};
      Socket udp;
      if(emulate)assert(udp.open(listener.here,SOCK_DGRAM,0));
      ch.listening=true;
      uint32_t last=Timer::now()-3000;
      while(ch.run){
        if(emulate && ch.announce && Timer::now()-last>=1500){
          // NAT maps the host to 10.0.2.2. Only target this AVD's redirect.
          uint8_t packet[49];
          assert(beacon(packet,r.saved.discovery,0x0a000202,entropy));
          sockaddr_in dest{};
          dest.sin_family=AF_INET;
          dest.sin_addr.s_addr=htonl(listener.here);
          dest.sin_port=htons(41484);
          assert(sendto(udp.fd,packet,sizeof(packet),0,reinterpret_cast<sockaddr *>(&dest),sizeof(dest))==49);
          last=Timer::now();
        }
        Socket peer;
        peer.fd=accept(socket.fd,nullptr,nullptr);
        if(!peer.nonblocking()){Timer::wait(8);continue;}
        const int yes=1;
        setsockopt(peer.fd,IPPROTO_TCP,TCP_NODELAY,&yes,sizeof(yes));
        listener.session(peer);
        if(ch.state!=Channel::Idle){
          ch.state=Channel::Closing;
          while(ch.run && ch.state!=Channel::Idle)Timer::wait(5);
        }
      }
      ch.listening=false;
      r.job=Exited;
    });
  }
};
}
