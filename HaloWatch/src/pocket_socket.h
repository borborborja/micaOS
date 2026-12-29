#pragma once
#include "pocket_tls.h"
#include "pocket_wire.h"
#include <errno.h>
#include <fcntl.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <lwip/sockets.h>
#else
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace Phone::Lan {
struct Socket {
  int fd=-1;
  Socket()=default;
  Socket(const Socket &)=delete;
  Socket &operator=(const Socket &)=delete;
  ~Socket(){if(fd>=0)::close(fd);}
  bool nonblocking() const {
    return fd>=0 && fd<FD_SETSIZE && !fcntl(fd,F_SETFL,O_NONBLOCK);
  }
  bool open(uint32_t ip,int type,uint16_t number){
    fd=::socket(AF_INET,type,0);
    if(!nonblocking())return false;
    const int yes=1;
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes));
    sockaddr_in local{};
    local.sin_family=AF_INET;
    local.sin_port=htons(number);
    local.sin_addr.s_addr=htonl(ip);
    return !::bind(fd,reinterpret_cast<sockaddr *>(&local),sizeof(local)) &&
           (type==SOCK_DGRAM || !::listen(fd,1));
  }
  static int transmit(void *arg,const uint8_t *p,size_t n){
    const int sent=::send(static_cast<Socket *>(arg)->fd,p,n,0);
    if(sent>=0)return sent;
    return errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR ?
           MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR;
  }
  static int receive(void *arg,uint8_t *p,size_t n){
    const int got=::recv(static_cast<Socket *>(arg)->fd,p,n,0);
    if(got>=0)return got;
    return errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR ?
           MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR;
  }
};

template<class Clock>
struct Listener {
  Channel &ch;
  Server &tls;
  uint32_t here,mask;
  static bool retry(int code){
    return code==MBEDTLS_ERR_SSL_WANT_READ || code==MBEDTLS_ERR_SSL_WANT_WRITE;
  }
  bool within(uint32_t start,uint32_t ms) const {
    return ch.run && Clock::now()-start<ms;
  }
  bool write(const Frame &f){
    const size_t size=f.size+2;
    const auto start=Clock::now();
    for(size_t n=0;n<size;){
      if(!within(start,3000))return false;
      const int ret=mbedtls_ssl_write(&tls.ssl,reinterpret_cast<const uint8_t *>(&f)+n,size-n);
      if(ret>0)n+=ret;
      else if(retry(ret))Clock::wait(2);
      else return false;
    }
    return true;
  }
  bool status(char kind,uint8_t value){
    Frame f;
    f.kind=kind;f.size=1;f.data[0]=value;
    return write(f);
  }
  bool read(Frame &f,bool offered){
    const auto start=Clock::now();
    size_t n=0,need=2;
    while(within(start,offered?6000:22000)){
      const int ret=mbedtls_ssl_read(&tls.ssl,reinterpret_cast<uint8_t *>(&f)+n,need-n);
      if(ret>0){
        n+=ret;
        if(n==2){
          if(!f.valid() || (f.kind=='G')!=offered)return false;
          need=2+f.size;
        }
        if(n==need){f.data[f.size]=0;return true;}
      }else if(!retry(ret))return false;
      else{
        Frame notice;
        if(!offered && ch.pop(notice,Clock::locked())){
          if(!write(notice))return false;
        }else Clock::wait(offered?10:4);
      }
    }
    return false;
  }
  void session(Socket &peer){
    if(mbedtls_ssl_session_reset(&tls.ssl))return;
    mbedtls_ssl_set_bio(&tls.ssl,&peer,Socket::transmit,Socket::receive,nullptr);
    auto start=Clock::now();
    while(true){
      if(!within(start,7500))return;
      const int ret=mbedtls_ssl_handshake(&tls.ssl);
      if(!ret)break;
      if(!retry(ret))return;
      Clock::wait(5);
    }
    // Never disturb a running Bluetooth session for an unverified endpoint.
    if(mbedtls_ssl_get_verify_result(&tls.ssl) || !status('R',ch.preferBle))return;
    Frame f;
    if(!read(f,true))return;
    ch.state=Channel::Offered;
    start=Clock::now();
    while(ch.state==Channel::Offered && within(start,6000))Clock::wait(5);
    if(!ch.active() || !status('G',ch.preferBle))return;
    while(ch.active() && read(f,false)){
      if(f.kind=='P'){
        if(!status('P',ch.preferBle))break;
        continue;
      }
      if(!ch.active())break;
      ch.request=f;ch.pending=true;
      start=Clock::now();
      while(ch.pending && ch.active() && within(start,6000))Clock::wait(1);
      if(!ch.active() || ch.pending || !status('A',ch.result))break;
      // Do not starve notifications during a stream of commands.
      Frame notice;
      if(ch.pop(notice,Clock::locked()) && !write(notice))break;
    }
  }
  bool listen(const uint8_t *discovery,Random random){
    Socket udp,tcp;
    // Both sockets are bound to the approved station. Only the watch sends
    // discovery traffic, so Pocket never has to probe other LANs or remember
    // an address when the phone moves to a different Wi-Fi.
    const int yes=1;
    if(!udp.open(here,SOCK_DGRAM,0) || !tcp.open(here,SOCK_STREAM,port) ||
       setsockopt(udp.fd,SOL_SOCKET,SO_BROADCAST,&yes,sizeof(yes)))return false;
    sockaddr_in broadcast{};
    broadcast.sin_family=AF_INET;
    broadcast.sin_port=htons(port);
    broadcast.sin_addr.s_addr=htonl(here|~mask);
    ch.listening=true;
    uint32_t last=Clock::now()-3000;
    while(ch.run){
      if(ch.announce && Clock::now()-last>=3000){
        uint8_t packet[49];
        last=Clock::now();
        if(beacon(packet,discovery,here,random) && ch.run && ch.announce)
          sendto(udp.fd,packet,sizeof(packet),0,reinterpret_cast<sockaddr *>(&broadcast),sizeof(broadcast));
      }
      fd_set set;
      FD_ZERO(&set);FD_SET(tcp.fd,&set);
      timeval timeout{0,180000};
      int ret=::select(1+tcp.fd,&set,nullptr,nullptr,&timeout);
      if(ret<0 && errno!=EINTR)break;
      if(ret<=0 || !ch.run)continue;
      if(!FD_ISSET(tcp.fd,&set))continue;
      sockaddr_in remote{};
      socklen_t size=sizeof(remote);
      Socket peer;
      peer.fd=accept(tcp.fd,reinterpret_cast<sockaddr *>(&remote),&size);
      if(!peer.nonblocking() || !nearby(here,mask,ntohl(remote.sin_addr.s_addr)))continue;
      setsockopt(peer.fd,IPPROTO_TCP,TCP_NODELAY,&yes,sizeof(yes));
      session(peer);
      if(ch.state!=Channel::Idle){
        ch.state=Channel::Closing;
        while(ch.run && ch.state!=Channel::Idle)Clock::wait(5);
      }
      Clock::wait(60);
    }
    ch.listening=false;
    return !ch.run;
  }
};
}
