#pragma once
// Reuse the bell layer. A real ringing alarm always has priority.
static bool wakeOverlay;
static bool wake_review() {
  static uint64_t shown;
  static uint32_t first;
  const auto client=Mica::Wake::shared.pending();
  if(!client) {
    if(shown){shown=0;halo_damage_all();}
    return false;
  }
  if(pw_mode!=PW_ACTIVE)pw_wake(HALO_WAKE_TIMER);
  pw_active_us=esp_timer_get_time();
  if(shown!=client) {
    shown=client;first=halo_ms();
    m_armed=-1;eb_armed=false;open_req=cmd_open=shortcutTarget=-1;
    halo_damage_all();
  }
  const bool ready=halo_ms()-first>=450;
  if(ready && Mica::due(halo_finger.t0,first+450)) {
    const bool yes=tapped(315,338,155,64);
    if(yes || tapped(149,338,155,64)) {
      Mica::Wake::shared.decide(client,yes,millis());
      halo_finger.tap=false;
    }
  }
  auto &l=bellLayer;
  if(!l.begin({}))return false;
  wakeOverlay=true;
  const auto color=tint();
  l.disc(CX,CX,234,0x081816);
  l.label(t20,"Mica Pocket",CX,59,color,1,196);
  l.label(t_title,tr({"Share alarms?","¿Compartir alarmas?","Comparteixes alarmes?","Condividi sveglie?"}),CX,108,TEXT,1,328);
  char code[12];snprintf(code,sizeof(code),"%06lu",(unsigned long)(client%1000000));
  l.label(n48,code,CX,169,color);
  l.lines(tr({"Only accept a matching code. Pocket can edit and stop alarms.",
    "Comprueba el código. Pocket podrá editar y parar alarmas.",
    "Comprova el codi. Pocket podrà editar i aturar les alarmes.",
    "Controlla il codice. Pocket può modificare e fermare le sveglie."}),249,3,342,TEXT,t20);
  l.button(149,338,155,64,tr({"No","No","No","No"}),CARD_HI,TEXT);
  l.button(315,338,155,64,tr({"Link","Vincular","Vincula","Collega"}),ready?color:CARD_HI,ready?0x10201C:DIM);
  l.finish();
  return true;
}
