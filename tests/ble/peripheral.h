#pragma once
#include <host/ble_hs.h>
enum { BLE_GAP_EVENT_CONNECT=1,BLE_GAP_EVENT_DISCONNECT,BLE_GAP_EVENT_NOTIFY_RX,BLE_GAP_EVENT_SUBSCRIBE,
  BLE_GAP_EVENT_ENC_CHANGE,BLE_GAP_EVENT_PASSKEY_ACTION,BLE_GAP_EVENT_REPEAT_PAIRING,BLE_SM_IOACT_DISP,
  BLE_ERR_REM_USER_CONN_TERM,BLE_GAP_REPEAT_PAIRING_IGNORE,BLE_GAP_CONN_MODE_UND,BLE_GAP_DISC_MODE_GEN,
  BLE_HS_FOREVER,BLE_HS_IO_DISPLAY_ONLY,BLE_GATT_SVC_TYPE_PRIMARY,BLE_GATT_ACCESS_OP_WRITE_CHR,
  BLE_ATT_ERR_INSUFFICIENT_AUTHEN,BLE_ATT_ERR_INSUFFICIENT_AUTHOR,BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN,
  BLE_ATT_ERR_UNLIKELY,BLE_ATT_ERR_INSUFFICIENT_RES,BLE_HS_EALREADY};
enum {BLE_HS_ADV_F_DISC_GEN=1,BLE_HS_ADV_F_BREDR_UNSUP=2,BLE_SM_PAIR_KEY_DIST_ENC=1,BLE_SM_PAIR_KEY_DIST_ID=2,
  BLE_GATT_CHR_F_WRITE=1,BLE_GATT_CHR_F_WRITE_NO_RSP=2,BLE_GATT_CHR_F_WRITE_ENC=4,BLE_GATT_CHR_F_WRITE_AUTHEN=8,
  BLE_GATT_CHR_F_NOTIFY=16,ESP_OK=0};
struct ble_gatt_access_ctxt {int op;os_mbuf *om;};
struct ble_gatt_chr_def {
  id_t_ *uuid;
  int (*access_cb)(uint16_t,uint16_t,ble_gatt_access_ctxt *,void *);
  int flags;
  uint16_t *val_handle;
};
struct ble_gatt_svc_def {int type;id_t_ *uuid;ble_gatt_chr_def *characteristics;};
struct PeerAddress { uint8_t type=0,val[6]={1,2,3,4,5,6}; };
inline PeerAddress peerIdentity;
inline bool bonded=true;
struct ble_gap_conn_desc {
  uint16_t conn_handle;
  struct {int encrypted,authenticated;bool bonded=true;} sec_state;
  PeerAddress peer_id_addr={};
};
struct ble_gap_event {
  int type{};
  struct {int status=0;uint16_t conn_handle=22;} connect,enc_change;
  struct {ble_gap_conn_desc conn{22,{1,1}};int reason=0;} disconnect;
  struct {uint16_t conn_handle=22,attr_handle=2;os_mbuf *om=nullptr;} notify_rx;
  struct {uint16_t conn_handle=22,attr_handle=2;int cur_notify=1;} subscribe;
  struct {uint16_t conn_handle=22;struct {int action=BLE_SM_IOACT_DISP;} params;} passkey;
};
struct ble_sm_io {int action;unsigned passkey;};
struct ble_hs_adv_fields {int flags;ble_uuid128_t *uuids128;int num_uuids128,uuids128_is_complete;const uint8_t *name;int name_len,name_is_complete;};
struct ble_gap_adv_params {int conn_mode,disc_mode,itvl_min,itvl_max;};
struct Config {
  void (*sync_cb)()=nullptr;
  int sm_io_cap,sm_bonding,sm_mitm,sm_sc,sm_our_key_dist,sm_their_key_dist,store_status_cb;
};
inline Config ble_hs_cfg;
inline int ble_store_util_status_rr=0;
inline uint16_t negotiated=247,terminated=0;
inline unsigned shown;
inline int failures=0,erased=0;
inline bool authenticated=true,encrypted=true;
inline uint16_t ble_att_mtu(uint16_t c) {return c==22?negotiated:0;}
inline os_mbuf *ble_hs_mbuf_from_flat(const void *p,size_t n) {
  auto *data=static_cast<const uint8_t *>(p);
  return new os_mbuf{{data,data+n}};
}
inline int ble_gatts_notify_custom(uint16_t c,uint16_t addr,os_mbuf *buf) {
  assert(c==22&&addr==2);
  bool ok=!failures;
  if (ok) writes.push_back(buf->v);else --failures;
  delete buf;return ok?0:1;
}
inline int ble_gap_security_initiate(uint16_t){return 0;}
inline void ble_gap_terminate(uint16_t c,int){terminated=c;}
inline int ble_gap_conn_find(uint16_t handle,ble_gap_conn_desc *d) {
  *d={handle,{encrypted,authenticated,bonded},peerIdentity};return 0;
}
inline int ble_sm_inject_io(int,ble_sm_io *io){shown=io->passkey;return 0;}
inline int ble_gap_adv_set_fields(ble_hs_adv_fields *f){assert(f->name_len==6);return 0;}
inline int ble_gap_adv_start(...) {return 0;}
inline void ble_gap_adv_stop() {}
inline int ble_hs_util_ensure_addr(int) {return 0;}
inline int ble_hs_id_infer_auto(int,uint8_t *){return 0;}
inline void nimble_port_run() {}
inline void nimble_port_freertos_deinit(){}
inline void nimble_port_freertos_init(void (*)(void *)){ble_hs_cfg.sync_cb();}
inline int ble_store_clear(){erased++;return 0;}
inline void nimble_port_stop(){}
inline int nimble_port_init(){return ESP_OK;}
inline void nimble_port_deinit(){}
inline void ble_svc_gap_init(){}
inline void ble_svc_gatt_init(){}
inline void ble_svc_gap_device_name_set(const char*){}
inline void ble_att_set_preferred_mtu(int){}
inline int ble_gatts_count_cfg(ble_gatt_svc_def*){return 0;}
inline int ble_gatts_add_svcs(ble_gatt_svc_def *s){*s[0].characteristics[1].val_handle=2;return 0;}
