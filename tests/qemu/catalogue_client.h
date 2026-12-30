#pragma once
// Only compiled by prepare.py into a disposable Xtensa test image. The test
// server is on the host's loopback interface behind an opaque UART relay.
namespace CatalogueClient {
namespace N=Mica::Catalogue;
using Phase=N::Phase;
static uint32_t epoch;
static bool selected(){
  static int chosen=-1;
  if(chosen<0){
    uint8_t header[12]{};
    chosen=mu_part && esp_partition_read(mu_part,0,header,sizeof(header))==ESP_OK &&
           !memcmp(header,"MICAREP1",8);
    memcpy(&epoch,header+8,4);
  }
  return chosen>0;
}
#define REPO_CHECK(x) do{if(!(x)){esp_rom_printf("MICA FAIL repository at %d step=%d phase=%d radio=%d\n",\
    __LINE__,step,int(N::view().phase),int(Mica::radio.load()));step=-1;return true;}}while(0)
static bool scenario(){
  if(!selected())return false;
  static N::Source target={"","https://127.0.0.1:8123/team/index.micarepo"};
  static N::Item face;
  static int step;
  if(step<0 || Mica::frames<5)return true;
  const auto view=N::view();
  const auto phase=view.phase;
  static bool cancelledInFlight;
  if(step==10 && !cancelledInFlight && phase==Phase::Downloading && view.percent){
    REPO_CHECK(view.percent<100);
    N::cancel();
    cancelledInFlight=true;
    esp_rom_printf("MICA REPO cancelled in flight at %u%%\n",unsigned(view.percent));
    return true;
  }
  Studio::Ticket offer;
  if(phase==Phase::Review){
    if(!Studio::pending(offer) || millis()-offer.stamp<550)return true;
    REPO_CHECK(offer.local && offer.face && offer.crc==0x791c1826 &&
               offer.kind==(step>=20?Studio::Kind::Remove:Studio::Kind::Install));
    REPO_CHECK(Studio::decide(offer.token,step==11 || step==23));
    return true;
  }
  if(N::running())return true;
  Studio::Catalog idx;
  Studio::catalog(idx);
  if(!idx.available || recordings_state()!=RecordingState::Idle)return true;
  if(step==0 && Mica::network().ssid[0]){
    if(N::sourceCount()<2 && millis()<12000)return true;
    step=20;
  }
  REPO_CHECK(Mica::radio==Mica::Radio::Off);
  esp_rom_printf("MICA REPO step=%d phase=%d\n",step,int(phase));
  switch(step){
    case 0:
      REPO_CHECK(Mica::setClock(epoch) && DavClient::trustServer());
      Casa::Radio::fastRelay();
      N::request(target,false);REPO_CHECK(N::view().phase==Phase::Wifi);
      REPO_CHECK(Mica::setNetwork({"Isolated","not-a-live-network"}) && Mica::flush());
      N::request(target,false);break;
    case 1:REPO_CHECK(phase==Phase::Unreachable);N::request(target,false);break;
    case 2:REPO_CHECK(phase==Phase::Invalid);N::request(target,false);break;
    case 3:REPO_CHECK(phase==Phase::Invalid);N::request(target,true);break;
    case 4:
      REPO_CHECK(phase==Phase::Done && N::sourceCount()==2 && N::readSource(1,target));
      REPO_CHECK(!strcmp(target.name,"micaOS"));
      N::request(target,true);REPO_CHECK(N::view().phase==Phase::Duplicate);
      N::request(target,false);break;
    case 5:{
      REPO_CHECK(phase==Phase::Ready);
      auto *data=static_cast<N::Index *>(ps_malloc(sizeof(N::Index)));
      REPO_CHECK(data && N::copyIndex(*data) && data->count==26);
      face=data->items[0];free(data);
      REPO_CHECK(face.kind==N::Type::Face && !strcmp(face.id,"aire_litoral"));
      N::request(target,false,&face);break;
    }
    case 6:REPO_CHECK(phase==Phase::Unreachable);N::request(target,false,&face);break;
    case 7:REPO_CHECK(phase==Phase::Changed);{
      // The server returns the original bytes with a different digest in the index.
      N::Item mismatch=face;mismatch.digest[0]='0';N::request(target,false,&mismatch);break;
    }
    case 8:REPO_CHECK(phase==Phase::Changed);N::request(target,false,&face);break;
    case 9:
      REPO_CHECK(phase==Phase::Cancelled && !idx.faces[0].bytes);
      N::request(target,false,&face);break;
    case 10:
      REPO_CHECK(cancelledInFlight && phase==Phase::Cancelled && !idx.faces[0].bytes);
      N::request(target,false,&face);break;
    case 11:
      REPO_CHECK(phase==Phase::Done && idx.faces[0].crc==face.crc && Mica::options().face==4);
      // Socket destructors can run on either idle task. Leave room for
      // a context switch even at the deepest point in cleanup.
      for(int core=0;core<configNUMBER_OF_CORES;++core){
        const auto free=uxTaskGetStackHighWaterMark(xTaskGetIdleTaskHandleForCore(core));
        esp_rom_printf("MICA REPO idle%d free=%u\n",core,unsigned(free));
        REPO_CHECK(free>=512);
      }
      esp_rom_printf("MICA REPO installed and selected\n");
      step=-1;return true;
    case 20:
      REPO_CHECK(N::sourceCount()==2 && N::readSource(1,target) && !strcmp(target.name,"micaOS"));
      REPO_CHECK(idx.faces[0].crc==0x791c1826 && Mica::options().face==4);
      N::removeSource(target);break;
    case 21:
      REPO_CHECK(phase==Phase::Done && N::sourceCount()==1 && idx.faces[0].crc==0x791c1826);
      N::manage(Studio::firstFace,idx.faces[0].crc,false);break;
    case 22:
      REPO_CHECK(phase==Phase::Cancelled && idx.faces[0].crc==0x791c1826);
      N::manage(Studio::firstFace,idx.faces[0].crc,false);break;
    case 23:
      REPO_CHECK(phase==Phase::Done && !idx.faces[0].bytes && Mica::options().face<4);
      esp_rom_printf("MICA REPO cold boot, detached and uninstalled offline\n");
      step=-1;return true;
  }
  ++step;
  return true;
}
#undef REPO_CHECK
} // namespace CatalogueClient
