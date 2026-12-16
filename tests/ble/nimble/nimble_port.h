#pragma once
struct ble_npl_event { void (*fn)(ble_npl_event *); };
inline void ble_npl_event_init(ble_npl_event *e,void (*fn)(ble_npl_event *),void *) {e->fn=fn;}
inline void ble_npl_event_deinit(ble_npl_event *) {}
inline bool ble_npl_event_is_queued(ble_npl_event *) {return false;}
inline int nimble_port_get_dflt_eventq() {return 1;}
inline void ble_npl_eventq_put(int,ble_npl_event *e) {e->fn(e);}
inline unsigned esp_random() {static unsigned n=9;return n++;}
