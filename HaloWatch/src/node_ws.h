#pragma once
#include "node_protocol.h"
#include <Arduino.h>
#include <esp_crt_bundle.h>
#include <esp_transport_ssl.h>
#include <esp_transport_ws.h>

namespace Mica::Node {
// ESP-IDF validates the TLS chain and hostname, validates the WebSocket
// upgrade, masks outgoing frames and handles ping/pong. No cleartext path.
class SecureSocket {
  static constexpr size_t initial=24*1024;
  static constexpr size_t limit=512*1024; // Includes bounded speech replies.
  esp_transport_handle_t tls=nullptr,ws=nullptr;
  char *data=nullptr;
  size_t used=0,remaining=0,capacity=0;
  bool continuation=false;
  bool grow(){
    if(capacity>=limit)return false;
    const size_t next=capacity?(capacity>limit/2?limit:capacity*2):initial;
    auto *larger=static_cast<char *>(ps_malloc(next+1));
    if(!larger)return false;
    if(data){memcpy(larger,data,used);sodium_memzero(data,used);free(data);}
    data=larger;capacity=next;
    return true;
  }
 public:
  ~SecureSocket(){close();}
  void clear(){
    if(data)sodium_memzero(data,used);
    used=remaining=0;
    continuation=false;
  }
  void close(){
    clear();
    free(data);data=nullptr;capacity=0;
    if(ws){esp_transport_close(ws);esp_transport_destroy(ws);ws=nullptr;}
    if(tls){esp_transport_destroy(tls);tls=nullptr;}
  }
  bool open(const Endpoint &endpoint){
    close();
    if(!grow() || !(tls=esp_transport_ssl_init()))return false;
    esp_transport_ssl_crt_bundle_attach(tls,esp_crt_bundle_attach);
    if(!(ws=esp_transport_ws_init(tls)))return false;
    esp_transport_ws_config_t options{};
    options.ws_path=endpoint.path;
    options.user_agent="micaOS/0.9";
    options.propagate_control_frames=false;
    return esp_transport_ws_set_config(ws,&options)==ESP_OK &&
           esp_transport_connect(ws,endpoint.host,endpoint.port,9000)==0 &&
           esp_transport_ws_get_upgrade_request_status(ws)==101;
  }
  bool part(char *text,int n,bool first,bool last){
    // ESP-IDF masks and restores the caller's writable buffer in place.
    return ws && n>0 && esp_transport_ws_send_raw(ws,ws_transport_opcodes_t(
      (first?WS_TRANSPORT_OPCODES_TEXT:WS_TRANSPORT_OPCODES_CONT)|(last?WS_TRANSPORT_OPCODES_FIN:0)),text,n,3000)==n;
  }
  bool send(char *text){return part(text,strlen(text),true,true);}
  int read(const char *&result){
    if(!ws || (used==capacity && !grow()))return -1;
    const int n=esp_transport_read(ws,data+used,capacity-used,remaining?1500:40);
    if(n<0)return -1;
    if(!n){
      // Some senders terminate a fragmented text message with an empty
      // continuation. IDF also returns zero on idle reads and ping/pong.
      if(remaining)return -1;
      if(!continuation || esp_transport_ws_get_read_opcode(ws)!=WS_TRANSPORT_OPCODES_CONT ||
         esp_transport_ws_get_read_payload_len(ws)!=0 || !esp_transport_ws_get_fin_flag(ws))return 0;
      continuation=false;
      data[used]=0;
      result=data;
      return int(used);
    }
    if(!remaining){
      const int total=esp_transport_ws_get_read_payload_len(ws);
      const auto op=esp_transport_ws_get_read_opcode(ws);
      if(total<=0 || size_t(total)>limit-used || op!=(continuation?WS_TRANSPORT_OPCODES_CONT:WS_TRANSPORT_OPCODES_TEXT))return -1;
      remaining=total;
    }
    if(size_t(n)>remaining || memchr(data+used,0,n))return -1;
    remaining-=n;used+=n;
    if(remaining)return 0;
    continuation=!esp_transport_ws_get_fin_flag(ws);
    if(continuation)return 0;
    data[used]=0;
    result=data;
    return int(used);
  }
};
} // namespace Mica::Node
