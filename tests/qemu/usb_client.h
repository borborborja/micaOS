#pragma once
#include <lab_serial.h>
namespace LabSerial {
static bool idlePhone;
static bool selected(){
  static int chosen=-1;
  if(chosen<0){
    uint8_t header[8]={};
    chosen=0;
    if(mu_part && esp_partition_read(mu_part,0,header,8)==ESP_OK){
      portable=!memcmp(header,"MBKUSB01",8) || !memcmp(header,"MBKBLE01",8);
      gatt=!memcmp(header,"MICABLE1",8) || !memcmp(header,"MBKBLE01",8);
      idlePhone=!memcmp(header,"MICAUSBP",8);
      chosen=portable || gatt || idlePhone || !memcmp(header,"MICAUSB1",8);
    }
  }
  return chosen>0;
}
static bool scenario(){
  if(!selected())return false;
  // Seed the GATT integration with a real Opus file and one marker
  // from QEMU's microphone. A cold reboot must reuse the existing note.
  if(portable && Mica::Portable::busy()){
    Mica::Portable::Request request;
    bool approved;
    if(Mica::Portable::prompt(request,approved) && !approved && millis()-request.stamp>=780)
      Mica::Portable::decide(request,request.id!=999);
    if(gatt)pollGATT();
    return true;
  }
  if(gatt && !portable && Mica::frames>=5 && !recordings_count()){
    static bool started,marked;
    if(!started&&recordings_state()==RecordingState::Idle)started=recordings_start(1);
    if(started&&recordings_state()==RecordingState::Recording){
      if(!marked&&recordings_position()>=4800){recordings_mark();marked=true;}
      if(marked&&recordings_position()>=24000&&recordings_marks()==1)recordings_stop();
    }
    return true;
  }
  if(recordings_state()!=RecordingState::Idle || Mica::frames<5)return true;
  Studio::Catalog idx;
  Studio::catalog(idx);
  if(!idx.available)return true;
  static bool ready;
  if(!ready){
    ready=true;active=!gatt;
    if(idlePhone){
      Mica::radio=Mica::Radio::Phone;
      esp_rom_printf("MICA USB PHONE IDLE\n");
    }
    esp_rom_printf("MICA USB READY\n");
    if(!portable && idx.pet.bytes){
      Casa::Profile p;Casa::View view;
      const auto o=Mica::options();
      const auto w=Mica::network();
      const auto networks=Mica::Wireless::read();
      static Productivity::List list;
      uint32_t version=0;
      const bool tasks=Studio::readTasks(list,version) && version && list.count==2 &&
        !strcmp(list.rows[0].title,"Pa i cafè") && list.rows[0].priority==1 && !list.rows[0].done &&
        !strcmp(list.rows[1].title,"Regar") && list.rows[1].done==!gatt;
      const auto copies=VoiceBackup::view();
      const bool backup=copies.revision==2 && copies.targets==VoiceBackup::dav &&
        copies.flags==VoiceBackup::charging && !copies.pending[1] && !copies.paused;
      const bool valid=backup && tasks && idx.hidden==2 && !idx.damaged && !strcmp(idx.apps[0].id,"casa") &&
        !strcmp(idx.apps[1].id,"aigua") && !strcmp(idx.pet.name,"Lluna") &&
        Studio::homeSlot(true)==0 && Studio::openHome(0,view) && Studio::readHome(p) && p.view.count==1 &&
        !strcmp(p.view.host,"example.invalid") && !strcmp(p.view.tiles[0].entity,"camera.entrada") &&
        !strcmp(p.token,"micaOStest.localOnly.AAAAAAAAAAAAAAAAAAAAA") &&
        !strcmp(w.ssid,"LabWifi") && !strcmp(w.password,"ExampleOnly") &&
        networks.enabled && networks.count==3 && !strcmp(networks.names[1].ssid,"Mòbil") &&
        !strcmp(networks.names[2].ssid,"Taller") && networks.names[1].secured && networks.names[2].secured &&
        !strcmp(idx.apps[2].id,"pot") && idx.apps[2].graphic &&
        !strcmp(idx.apps[3].id,"pomodoro") && !strcmp(idx.apps[4].id,"tasques") &&
        !strcmp(idx.faces[0].id,"meridia") && idx.faces[0].seconds && !idx.faces[1].bytes &&
        o.shortcut==Mica::Buttons::App && !strcmp(o.targets[0],gatt?"llanterna":"pot") && o.hold==Mica::Buttons::Voice &&
        !strcmp(o.home.pages,gatt?"4W0123H":"0H124D3") && o.swipes==(gatt?Mica::QuickAlerts:Mica::AlertsApps) &&
        o.triple==(gatt?Mica::Buttons::Face:Mica::Buttons::Menu) &&
        !strcmp(o.name,"Mica lluna") && o.face==4 && o.speech==1 && o.daily && o.alarm==427 &&
        WatchClaw::paired() && heap_caps_check_integrity_all(true);
      Studio::close();
      if(!valid)esp_rom_printf("USB check flags · mask=%d damaged=%d face=%d speech=%d alarm=%d count=%d paired=%d\n",
         int(idx.hidden),int(idx.damaged),int(o.face),int(o.speech),int(o.alarm),int(p.view.count),int(WatchClaw::paired()));
      esp_rom_printf(valid?"MICA USB REBOOT OK\n":"MICA FAIL USB readback\n");
    }
  }
  if(gatt)pollGATT();
  if(idlePhone && Mica::radio!=Mica::Radio::Phone)
    esp_rom_printf("MICA FAIL USB released the mobile radio\n");
  // Decisions are generated only on this throwaway board with the test
  // marker. No command on a release build can approve a Studio operation.
  Studio::Ticket ticket;
  if(Studio::pending(ticket) && millis()-ticket.stamp>=780 && Studio::decide(ticket.token,true))
    esp_rom_printf("MICA USB confirmed kind=%d bytes=%u\n",int(ticket.kind),unsigned(ticket.bytes));
  return true;
}
}
