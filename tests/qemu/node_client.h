#pragma once
// The special marker exists exclusively in the disposable QEMU flash.
namespace NodeLab {
bool begin();
static bool selected(){
  static const bool result=[](){
    char header[8]={};
    return mu_part && esp_partition_read(mu_part,0,header,sizeof(header))==ESP_OK &&
           !memcmp(header,"MICANOD1",8);
  }();
  return result;
}
static bool scenario(){
  if(!selected())return false;
  RouteLab::selected=true;
  LabSerial::gatt=LabSerial::node=true;
  if(Mica::frames<5)return true;
  static bool started;
  if(!started){
    started=true;
    uint32_t epoch=0;
    Casa::Radio::fastRelay();
    if(esp_partition_read(mu_part,8,&epoch,4)!=ESP_OK || !Mica::setClock(epoch) ||
       !DavClient::trustServer() || !begin() ||
       (!Mica::network().ssid[0] && !Mica::setNetwork({"Taller","only-a-fixture"}))){
      esp_rom_printf("MICA FAIL node lab startup\n");return true;
    }
    auto options=Mica::options();options.useWeather=false;Mica::change(options);
    Mica::locked=false;RouteLab::away=true;
    esp_rom_printf("MICA NODE READY\n");
    LabSerial::println("READY");
  }
  LabSerial::pollGATT();
  return true;
}
}
