#pragma once
// The special marker exists exclusively in the disposable QEMU flash.
namespace NodeLab {
bool begin();
// Exercise the real top-level overlay and the touch guard from the home
// screen. An already-held finger must not confirm the incoming offer.
static std::atomic<uint32_t> shown{0};
static std::atomic<int> press{0};
static uint32_t first,offer;
static bool stale;
bool visible(bool overlay){
  if(!overlay){offer=shown=0;return false;}
  auto s=Mica::Node::status();
  if(s.review!=offer){
    first=halo_ms();offer=s.review;shown=0;stale=false;
  }
  if(stale && halo_ms()-first>=900 && *s.host && NodeScreen::overlay)shown=offer;
  return true;
}
void finger(){
  if(!offer)return;
  int x=press.exchange(0);
  if(x==0 && !stale && halo_ms()-first>=550){
    x=318;stale=true;halo_finger.t0=first-1000;
  }else if(x)halo_finger.t0=halo_ms();
  if(x){
    halo_finger.owner=nullptr;halo_finger.tap=true;
    halo_finger.x=x;halo_finger.y=334;
  }
}
bool ready(uint32_t token){return token && shown.load()==token;}
int choose(bool yes){
  if(!ready(Mica::Node::status().review))return 1;
  press=yes?318:148;return 0;
}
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
