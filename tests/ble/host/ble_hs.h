#pragma once
#include <Arduino.h>
#define BLE_HS_CONN_HANDLE_NONE 65535
#define BLE_HS_EDONE 14
struct id_t_ { uint8_t bytes[16]; };
struct ble_uuid128_t { id_t_ u; };
using ble_uuid16_t=ble_uuid128_t;
#define BLE_UUID128_INIT(...) {{{__VA_ARGS__}}}
#define BLE_UUID16_INIT(x) {{{uint8_t(x),uint8_t(x>>8)}}}
inline int ble_uuid_cmp(const id_t_ *a,const id_t_ *b) {return memcmp(a,b,16);}
struct ble_gatt_error {int status=0;};
struct ble_gatt_svc {uint16_t start_handle,end_handle;};
struct ble_gatt_chr {uint16_t def_handle,val_handle;ble_uuid128_t uuid;};
struct ble_gatt_dsc {uint16_t handle;ble_uuid16_t uuid;};
struct ble_gatt_attr {};
struct os_mbuf {std::vector<uint8_t> v;};
inline int ble_hs_mbuf_to_flat(os_mbuf *b,void *p,size_t max,uint16_t *n) {
  if (b->v.size()>max) return 1;
  *n=b->v.size();memcpy(p,b->v.data(),*n);return 0;
}
inline ble_gatt_error ok{},done{BLE_HS_EDONE};
inline bool refuse;
inline std::vector<std::vector<uint8_t>> writes;
inline int ble_gattc_disc_svc_by_uuid(uint16_t conn,const id_t_ *id,
    int (*cb)(uint16_t,const ble_gatt_error *,const ble_gatt_svc *,void *),void *arg) {
  assert(id->bytes[0]==0xd0 && conn==22);
  ble_gatt_svc svc{8,30};
  if (!refuse) cb(conn,&ok,&svc,arg);
  cb(conn,&done,nullptr,arg);return 0;
}
inline int ble_gattc_disc_all_chrs(uint16_t conn,uint16_t low,uint16_t high,
    int (*cb)(uint16_t,const ble_gatt_error *,const ble_gatt_chr *,void *),void *arg) {
  assert(low==8 && high==30);
  const ble_gatt_chr list[]={
    {10,11,BLE_UUID128_INIT(0xd9,0xd9,0xaa,0xfd,0xbd,0x9b,0x21,0x98,0xa8,0x49,0xe1,0x45,0xf3,0xd8,0xd1,0x69)},
    {13,14,BLE_UUID128_INIT(0xbd,0x1d,0xa2,0x99,0xe6,0x25,0x58,0x8c,0xd9,0x42,0x01,0x63,0x0d,0x12,0xbf,0x9f)},
    {19,20,BLE_UUID128_INIT(0xfb,0x7b,0x7c,0xce,0x6a,0xb3,0x44,0xbe,0xb5,0x4b,0xd6,0x24,0xe9,0xc6,0xea,0x22)}};
  for (const auto &c:list) cb(conn,&ok,&c,arg);
  return cb(conn,&done,nullptr,arg);
}
inline int ble_gattc_disc_all_dscs(uint16_t conn,uint16_t val,uint16_t end,
    int (*cb)(uint16_t,const ble_gatt_error *,uint16_t,const ble_gatt_dsc *,void *),void *arg) {
  assert((val==14 && end==18)||(val==20 && end==30));
  ble_gatt_dsc dsc{uint16_t(val+2),BLE_UUID16_INIT(0x2902)};
  cb(conn,&ok,val,&dsc,arg);return cb(conn,&done,val,nullptr,arg);
}
inline int ble_gattc_write_flat(uint16_t conn,uint16_t attr,const uint8_t *p,size_t n,
    int (*cb)(uint16_t,const ble_gatt_error *,ble_gatt_attr *,void *),void *arg) {
  std::vector<uint8_t> v{uint8_t(attr)};
  v.insert(v.end(),p,p+n);
  writes.push_back(v);
  if (cb) cb(conn,&ok,nullptr,arg);
  return 0;
}
