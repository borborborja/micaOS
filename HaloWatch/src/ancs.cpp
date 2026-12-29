#include "ancs.h"
#include "ancs_wire.h"
#include "device.h"
#include "../localization.h"
#include <Arduino.h>
#include <nimble/nimble_port.h>
#include <host/ble_hs.h>

// All GATT, subscription and queue mutations run on NimBLE's host event
// loop. Only the single-use UI action crosses from the frame task.
namespace Ancs {
namespace {
ble_uuid128_t service=BLE_UUID128_INIT(0xd0,0x00,0x2d,0x12,0x1e,0x4b,0x0f,0xa4,0x99,0x4e,0xce,0xb5,0x31,0xf4,0x05,0x79);
ble_uuid128_t source=BLE_UUID128_INIT(0xbd,0x1d,0xa2,0x99,0xe6,0x25,0x58,0x8c,0xd9,0x42,0x01,0x63,0x0d,0x12,0xbf,0x9f);
ble_uuid128_t control=BLE_UUID128_INIT(0xd9,0xd9,0xaa,0xfd,0xbd,0x9b,0x21,0x98,0xa8,0x49,0xe1,0x45,0xf3,0xd8,0xd1,0x69);
ble_uuid128_t data=BLE_UUID128_INIT(0xfb,0x7b,0x7c,0xce,0x6a,0xb3,0x44,0xbe,0xb5,0x4b,0xd6,0x24,0xe9,0xc6,0xea,0x22);
ble_uuid16_t ccc=BLE_UUID16_INIT(0x2902);
enum Phase { Idle, Service, Chars, DataDescriptor, SourceDescriptor, DataOn, SourceOn, Ready, Failed };
struct Channel {
  uint16_t value=0,end=0,config=0;
};
Channel notification,content;
uint16_t peer=BLE_HS_CONN_HANDLE_NONE,first,last,point;
Phase phase=Idle;
uint32_t operation=0,deadline=0;
std::atomic<bool> active;
std::atomic<uint32_t> request;
ble_npl_event timer;
Notify tell;
Access access;
Reply reply;
Event waiting[10],current;
unsigned count=0;
Call call;
enum Stage { Free, Identify, Preview, Action } stage=Free;
bool discard=false,ack=false,complete=false;
uint32_t lastTick;
void cancelRequest() {
  stage=Free;
  discard=ack=complete=false;
  operation++;
}
void clean() {
  cancelRequest();
  count=0;call={};request=0;
  memset(reply.buf,0,sizeof(reply.buf));
  reply.title[0]=reply.body[0]=reply.action[0]=reply.app[0]=0;
}
void *mark() {
  deadline=millis()+((phase==Ready)?4500:45000);
  return reinterpret_cast<void *>(uintptr_t(++operation));
}
bool currentOp(uint16_t conn,void *arg) {
  return conn==peer && uintptr_t(arg)==operation;
}
void fail() {
  clean();
  phase=Failed;
  if (access.enabled) tell("Y!");
}
int found(uint16_t conn,const ble_gatt_error *err,const ble_gatt_svc *s,void *arg);
int characteristic(uint16_t conn,const ble_gatt_error *err,const ble_gatt_chr *c,void *arg);
int descriptor(uint16_t conn,const ble_gatt_error *err,uint16_t handle,const ble_gatt_dsc *d,void *arg);
int wrote(uint16_t conn,const ble_gatt_error *err,ble_gatt_attr *,void *arg);
int subscribe(Channel &channel) {
  const uint8_t on[]={1,0};
  return ble_gattc_write_flat(peer,channel.config,on,sizeof(on),wrote,mark());
}
void discover() {
  notification=content={};
  point=first=last=0;
  phase=Service;
  if (ble_gattc_disc_svc_by_uuid(peer,&service.u,found,mark())) fail();
}
int found(uint16_t conn,const ble_gatt_error *err,const ble_gatt_svc *s,void *arg) {
  if (!currentOp(conn,arg)) return 0;
  if (!err->status && s) { first=s->start_handle; last=s->end_handle; }
  else if (err->status==BLE_HS_EDONE && first) {
    phase=Chars;
    if (ble_gattc_disc_all_chrs(peer,first,last,characteristic,mark())) fail();
  } else fail();
  return 0;
}
int characteristic(uint16_t conn,const ble_gatt_error *err,const ble_gatt_chr *c,void *arg) {
  if (!currentOp(conn,arg)) return 0;
  if (!err->status && c) {
    if (notification.value && !notification.end) notification.end=c->def_handle-1;
    if (content.value && !content.end) content.end=c->def_handle-1;
    if (!ble_uuid_cmp(&c->uuid.u,&source.u)) notification.value=c->val_handle;
    if (!ble_uuid_cmp(&c->uuid.u,&data.u)) content.value=c->val_handle;
    if (!ble_uuid_cmp(&c->uuid.u,&control.u)) point=c->val_handle;
  } else if (err->status==BLE_HS_EDONE && notification.value && content.value && point) {
    if (!notification.end) notification.end=last;
    if (!content.end) content.end=last;
    phase=DataDescriptor;
    if (ble_gattc_disc_all_dscs(peer,content.value,content.end,descriptor,mark())) fail();
  } else fail();
  return 0;
}
int descriptor(uint16_t conn,const ble_gatt_error *err,uint16_t handle,const ble_gatt_dsc *d,void *arg) {
  if (!currentOp(conn,arg)) return 0;
  auto &channel=phase==DataDescriptor?content:notification;
  if (!err->status && d) {
    if (handle==channel.value && !ble_uuid_cmp(&d->uuid.u,&ccc.u)) channel.config=d->handle;
  } else if (err->status==BLE_HS_EDONE && channel.config) {
    if (phase==DataDescriptor) {
      phase=SourceDescriptor;
      if (ble_gattc_disc_all_dscs(peer,notification.value,notification.end,descriptor,mark())) fail();
    } else {
      phase=DataOn;
      if (subscribe(content)) fail();
    }
  } else fail();
  return 0;
}
int wrote(uint16_t conn,const ble_gatt_error *err,ble_gatt_attr *,void *arg) {
  if (!currentOp(conn,arg)) return 0;
  if (phase==Ready) {
    if (err->status || stage==Action) {
      if (stage==Action && err->status && access.enabled) tell("Y?");
      cancelRequest();
    } else ack=true;
  } else if (err->status) fail();
  else if (phase==DataOn) {
    phase=SourceOn;
    if (subscribe(notification)) fail();
  } else if (phase==SourceOn) {
    phase=Ready;
    if (access.enabled) tell("Y=");
  }
  return 0;
}
void writeControl(const uint8_t *p,size_t n,Stage next) {
  ack=complete=discard=false;
  stage=next;
  if (ble_gattc_write_flat(peer,point,p,n,wrote,mark())) cancelRequest();
}
void publish() {
  Mica::Card message;
  message.utc=time(nullptr);
  message.apple=true;
  message.uid=current.uid;
  strlcpy(message.title,reply.title[0]?reply.title:reply.app,sizeof(message.title));
  if (reply.body[0]) strlcpy(message.body,reply.body,sizeof(message.body));
  else if (!reply.title[0]) strlcpy(message.body,tr({"New notification","Nueva notificación","Notificació nova","Nuova notifica"}),sizeof(message.body));
  if (current.call && access.calls && reply.action[0]) {
    call.issue(current.uid,esp_random(),millis());
    message.call=call.code;
    strlcpy(message.action,reply.action,sizeof(message.action));
  }
  Mica::pushCard(message,false);
}
void step(ble_npl_event *) {
  if (!active || !access.enabled) return;
  if (phase!=Ready) {
    if (phase!=Failed && phase!=Idle && Mica::due(millis(),deadline)) fail();
    return;
  }
  if (Mica::locked || Mica::options().dnd) {
    request=0;count=0;discard=true;call={};
    return;
  }
  if (stage!=Free && Mica::due(millis(),deadline)) cancelRequest();
  if (stage==Action) return;
  if (stage!=Free) {
    if (!ack || !complete) return;
    if (!discard) {
      if (stage==Identify && !access.contains(reply.app)) {
        char packet[103]="Y+";
        strlcpy(packet+2,reply.app,sizeof(packet)-2);
        tell(packet);
        cancelRequest();
        return;
      }
      if (stage==Identify) {
        uint8_t packet[12];
        const size_t n=reply.query(packet,current.uid,true,access.preview,current.call && access.calls);
        if (n) { writeControl(packet,n,Preview);return; }
      }
      publish();
    }
    cancelRequest();
  }
  if (uint32_t code=request.exchange(0)) {
    uint8_t packet[6];
    if (access.calls && call.take(code,millis(),packet)) {
      Mica::removeAppleCard(call.uid);
      writeControl(packet,sizeof(packet),Action);
      return;
    }
  }
  if (count) {
    current=waiting[0];
    memmove(waiting,waiting+1,--count*sizeof(Event));
    uint8_t packet[12];
    const size_t n=reply.query(packet,current.uid,false);
    writeControl(packet,n,Identify);
  }
}
}

void begin(Notify notify) {
  tell=notify;
  ble_npl_event_init(&timer,step,nullptr);
}
void end() {
  disconnect();
  ble_npl_event_deinit(&timer);
}
void disconnect() {
  active=false;
  access.set(0);
  clean();
  phase=Idle;
  peer=BLE_HS_CONN_HANDLE_NONE;
}
bool command(uint16_t conn,const char *input) {
  if (*input=='+') return access.add(input+1);
  if (!strcmp(input,"-")) {
    if (peer==conn) {
      // Revoke first, then release the subscriptions (even if discovery was
      // interrupted). The negative command never starts discovery on its own.
      disconnect();
      const uint8_t off[]={0,0};
      if (notification.config) ble_gattc_write_flat(conn,notification.config,off,sizeof(off),nullptr,nullptr);
      if (content.config) ble_gattc_write_flat(conn,content.config,off,sizeof(off),nullptr,nullptr);
    }
    Mica::clearCards(false);
    return true;
  }
  if (!*input || input[1] || !strchr("01357",*input)) return false;
  const uint8_t flags=*input-'0';
  if (!flags) {
    // Stop reading at once, including any attributes already in flight.
    // CCC writes can still finish while the next settings batch arrives.
    active=false;
    access.set(0);
    Mica::clearCards(false);
    if (phase==Ready || phase==Failed) clean();
    return true;
  }
  peer=conn;
  access.set(flags);
  active=true;
  if (phase==Idle || phase==Failed) discover();
  else if (phase==Ready) tell("Y=");
  return true;
}
void receive(uint16_t conn,uint16_t attribute,const os_mbuf *packet) {
  if (conn!=peer || !access.enabled || (phase!=Ready && phase!=SourceOn)) return;
  uint8_t bytes[253];
  uint16_t n=0;
  if (ble_hs_mbuf_to_flat(const_cast<os_mbuf *>(packet),bytes,sizeof(bytes),&n)) return;
  if (attribute==notification.value) {
    Event e;
    if (!e.parse(bytes,n)) return;
    if (e.uid==call.uid) call={};
    if (stage!=Free && current.uid==e.uid) discard=true;
    Mica::removeAppleCard(e.uid);
    for (unsigned i=0;i<count;i++) if (waiting[i].uid==e.uid) {
      count--;
      memmove(waiting+i,waiting+i+1,(count-i)*sizeof(Event));
      break;
    }
    if (!e.remove && count<10 && !Mica::locked && !Mica::options().dnd) waiting[count++]=e;
  } else if (attribute==content.value && (stage==Identify || stage==Preview)) {
    auto result=reply.append(bytes,n);
    if (result==Reply::Invalid) cancelRequest();
    else complete=result==Reply::Done;
  }
}
void poll(uint32_t code) {
  if (!active) return;
  if (code) request=code;
  if (millis()-lastTick<75 || ble_npl_event_is_queued(&timer)) return;
  lastTick=millis();
  ble_npl_eventq_put(nimble_port_get_dflt_eventq(),&timer);
}
}
