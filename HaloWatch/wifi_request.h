#pragma once
#include "layer.h"
#include "src/phone.h"

// The app owns the request until its worker acquires the radio. Keep the
// user's Bluetooth preference intact while NimBLE tears down, including on
// timeout, screen lock and cancellation. The main loop handles teardown.
struct WifiRequest {
  enum Step : uint8_t { Closed, Review, Waiting, Busy } step=Closed;
  uint32_t until=0;
  bool active() const { return step!=Closed; }
  void cancel() {
    if(step==Waiting)Mica::wifiPending=false;
    step=Closed;
  }
  void review() {
    cancel();
    step=Review;
  }
  void request(bool leavingHome=false) {
    const auto phone=Phone::snapshot();
    const auto radio=Mica::radio.load();
    if (phone.streaming || phone.transferring || Studio::busy() ||
        (radio!=Mica::Radio::Off && radio!=Mica::Radio::Phone && radio!=Mica::Radio::Sync &&
         !(leavingHome && radio==Mica::Radio::Home)) ||
        Mica::wifiPending.exchange(true)) {step=Busy;return;}
    until=millis()+11500;
    step=Waiting;
  }
  // Returns true only for the frame that should start the network worker.
  // The caller must release the pending flag immediately after attempting it.
  bool update(bool paired=true,bool leavingHome=false) {
    if(Mica::locked || Mica::closing || tapped(CX,386,208,55)){cancel();return false;}
    if(step==Waiting){
      if(Mica::due(millis(),until)){cancel();step=Busy;return false;}
      return Mica::radio==Mica::Radio::Off;
    }
    if(tapped(CX,312,258,64) && paired && Mica::network().ssid[0]){
      request(leavingHome);
      return step==Waiting && Mica::radio==Mica::Radio::Off;
    }
    return false;
  }
  void layout(Layer &l,bool paired=true) const {
    const auto networks=Mica::Wireless::read();
    const bool ready=networks.enabled && networks.count && paired;
    const bool online=networks.state==Mica::Wireless::Link::Connected && networks.last && networks.last<=networks.count;
    const auto ssid=networks.names[online?networks.last-1:0].ssid;
    const bool waiting=step==Waiting;
    const bool mobile=Mica::radio==Mica::Radio::Phone;
    l.label(t24,"Wi-Fi",CX,51,DIM);
    l.label(t_title,!ready ? tr({"Set up","Configura","Configura","Configura"}):
        step==Busy ? tr({"Busy","Ocupado","Ocupat","Occupato"}):
        waiting ? tr({"One moment","Un momento","Un moment","Un attimo"}):ssid,CX,112,tint(),1,330);
    if(!ready) {
      l.lines(!paired ? tr({"Link Mica Pont via USB or the web panel.","Enlaza Mica Pont por USB o desde el panel web.","Enllaça Mica Pont per USB o al panell web.","Collega Mica Pont via USB o dal pannello web."}):
         tr({"Add a 2.4 GHz network or resume Wi-Fi in Settings.","Añade una red o reactiva la Wi-Fi en Ajustes.","Afegeix una xarxa o reactiva la Wi-Fi a Ajustos.","Aggiungi una rete o riattiva il Wi-Fi in Impostazioni."}),209,4,363,TEXT,t24);
    } else {
      l.lines(step==Busy ? tr({"Finish the current transfer and try again.","Finaliza la transferencia y vuelve a intentarlo.","Acaba la transferència i torna-ho a provar.","Termina il trasferimento e riprova."}):
          waiting ? tr({"Freeing the radio","Liberando la conexión","Alliberant la connexió","Libero la connessione"}):
          mobile ? tr({"Wi-Fi uses more battery. Bluetooth will pause until you finish.","Wi-Fi consume más batería. Bluetooth se pausará hasta que termines.","El Wi-Fi gasta més bateria. El Bluetooth es reprendrà quan acabis.","Il Wi-Fi consuma più batteria. Il Bluetooth riprenderà alla fine."}):
          Mica::Connections::automatic() ? tr({"Your preferred connection will resume afterwards.","Al terminar se retomará tu conexión preferida.","En acabar es reprendrà la connexió preferida.","Al termine riprenderà la connessione preferita."}):
          tr({"Wi-Fi uses more battery. It will turn off when you finish.","Wi-Fi consume más batería. Se apagará al terminar.","El Wi-Fi gasta més bateria. S’apagarà quan acabis.","Il Wi-Fi consuma più batteria. Si spegnerà alla fine."}),175,4,362,0xFFDE9B,t24);
      if(!waiting)l.button(CX,312,252,59,tr({"Use Wi-Fi","Usar Wi-Fi","Usa el Wi-Fi","Usa Wi-Fi"}),tint());
    }
    l.button(CX,386,194,50,tr({"Back","Volver","Torna","Indietro"}),CARD_HI,TEXT);
  }
};
