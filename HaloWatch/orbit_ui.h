#pragma once
#include "src/nearby.h"
#include "layer.h"

static Layer orbitLayer;
static bool practice;
static Orbit::Court training;
static uint32_t lastSalute;
static void orbit_enter() { practice=false; lastSalute=0; }
static void orbit_leave() { practice=false; Nearby::act(Nearby::Close); }
static void orbit_update(float dt) {
  using namespace Nearby;
  auto s=snapshot();
  const auto &f=halo_finger;
  const int y=int(Orbit::Court::clamp(f.y-CX,81));
  if (practice) {
    if (training.finished()) {
      if (tapped(CX,334,294,66)) training=Orbit::Court{};
      if (tapped(CX,397,205,45)) practice=false;
    } else {
      if (f.down && !f.owner) training.bat[0]=y;
      training.step(dt,true);
    }
    return;
  }
  if (s.stage==Play) {
    if (f.down && !f.owner) move(y);
    return;
  }
  if (s.stage==Compare && tapped(CX,340,270,58)) act(Confirm);
  if (s.stage==Meet || s.stage==Score) {
    if (tapped(CX,334,294,66)) act(StartGame);
    if (s.stage==Meet && tapped(CX,169,288,165)) {
      act(Greet);
      lastSalute=halo_ms();
      if (sprite.traits.pats<1000) ++sprite.traits.pats;
    }
  }
  if (s.stage==Off || s.stage==Lost || s.stage==Error || s.stage==Busy) {
    if (tapped(CX,256,275,63)) act(Scan);
    else if (tapped(CX,329,275,62)) { practice=true; training=Orbit::Court{}; }
    else if (s.known[0] && tapped(CX,390,238,49)) act(Forget);
  } else if (tapped(CX,399,216,49)) act(Close);
}
static void orbit_score(Layer &l,const Orbit::Court &g,float y) {
  const uint32_t colors[2]={tint(),0xFFB36C};
  for (int i=0;i<2;++i) {
    const float s=i?1:-1;
    for (int k=0;k<2;k++) l.disc(CX+s*(25+26*k),y,8,k<g.score[i]?colors[i]:0x323838);
  }
  l.pill(CX,y,3,14,0x53595C);
}
static void orbit_court(Layer &l,const Orbit::Court &g,bool left) {
  const auto pale=0xFFB36Cu;
  const char *top=practice ? tr({"Practice","Práctica","Pràctica","Allenamento"}) :
                  left ? tr({"Left","Izquierda","Esquerra","Sinistra"}) :
                         tr({"Right","Derecha","Dreta","Destra"});
  l.label(t24,top,CX,49,TEXT);
  orbit_score(l,g,87);
  for (int i=0;i<2;i++) l.pill(CX,CX+(i?119:-119),301,3,0x303C3D);
  for (int i=-4;i<=4;i++) l.pill(practice?CX:(left?389:77),CX+i*24,3,10,0x374245);
  if (practice || left) l.pill(65,CX+g.bat[0],14,76,tint());
  if (practice || !left) l.pill(401,CX+g.bat[1],14,76,pale);
  const float x=practice ? CX+g.x*.49f : left ? 394+g.x : 72+g.x;
  if (x>=64 && x<=402) {
    l.disc(x,CX+g.y,19,0x283D42);
    l.disc(x,CX+g.y,11,TEXT);
    l.disc(x-3,CX+g.y-3,3,0xFFFFFF);
  } else {
    const float end=left?393:73;
    l.disc(end,CX+g.y,5,0xA7BEBC);
    l.disc(end,CX+g.y,2,TEXT);
  }
  l.label(t20,tr({"Drag up and down","Arrastra arriba y abajo","Mou el dit amunt i avall","Scorri su e giù"}),CX,396,DIM,1,232);
}
static void orbit_layout(const HaloView &v) {
  using namespace Nearby;
  auto &l=orbitLayer;
  if (!l.begin(v)) return;
  auto s=snapshot();
  if (practice) {
    s.stage=training.finished()?Score:Play;
    s.left=true; s.court=training;
  }
  const auto ms=halo_ms();
  const bool entry=s.stage==Off || s.stage==Lost || s.stage==Error || s.stage==Busy;
  if (s.stage==Play) orbit_court(l,s.court,s.left);
  else if (entry) {
    l.label(t_title,tr({"Orbit","Órbita","Òrbita","Orbita"}),CX,60,TEXT,1,235);
    draw_spirit(l,CX,135,.54f,Mica::Orbit,tint(),ms);
    const auto text=s.stage==Lost ? tr({"No other watch","Sin otro reloj","Cap altre rellotge","Nessun orologio"}) :
                    s.stage==Busy ? tr({"Stop Bluetooth or Wi-Fi","Desactiva Bluetooth o Wi-Fi","Atura Bluetooth o Wi-Fi","Spegni Bluetooth o Wi-Fi"}) :
                    s.stage==Error ? tr({"Link unavailable","Conexión no disponible","Enllaç no disponible","Connessione non disponibile"}) :
                    tr({"Two watches. No router.","Dos relojes sin router","Dos rellotges sense router","Due orologi senza router"});
    l.label(t20,text,CX,200,DIM,1,353);
    l.button(CX,256,275,61,tr({"Find a watch","Buscar reloj","Cerca un rellotge","Cerca orologio"}),tint());
    l.button(CX,329,275,61,tr({"Practice","Practicar","Entrena","Allenati"}),CARD_HI,TEXT);
    if (s.known[0]) {
      char forget[60];
      snprintf(forget,sizeof(forget),tr({"Forget %s","Olvidar a %s","Oblida %s","Dimentica %s"}),s.known);
      l.label(t20,forget,CX,390,0xFFACA3,1,214);
    }
  } else {
    if (s.stage==Search) {
      l.label(t_title,tr({"Looking around","Buscando","Cercant","Ricerca"}),CX,83,TEXT,1,282);
      draw_spirit(l,CX,201,.88f,Mica::Curious,tint(),ms);
      l.lines(tr({"Open Orbit on the other watch","Abre Órbita en el otro reloj","Obre Òrbita a l’altre rellotge","Apri Orbita sull’altro orologio"}),308,2,297,DIM);
    } else if (s.stage==Compare || s.stage==Waiting) {
      l.label(t_title,tr({"Same code?","¿Mismo código?","Mateix codi?","Stesso codice?"}),CX,86,TEXT,1,294);
      char buf[12];
      snprintf(buf,sizeof(buf),"%06lu",(unsigned long)s.code);
      l.label(n48,buf,CX,175,tint(),1.42f,367);
      l.lines(tr({"Compare both watches before sharing your name","Compara ambos relojes antes de compartir tu nombre","Compara els dos rellotges abans de compartir el nom","Confronta i due orologi prima di condividere il nome"}),246,2,348,DIM,t20);
      if (s.stage==Compare)
        l.button(CX,340,270,58,tr({"Match and share","Coincide y acepto","Coincideix, accepto","Corrisponde, accetto"}),tint());
      else l.label(t24,tr({"Waiting","Esperando","Esperant","In attesa"}),CX,340,tint());
    } else {
      if (s.stage==Meet) {
        l.label(t_title,s.name,CX,58,TEXT,1,249);
        const auto wave=s.waving || s.greet || (lastSalute && ms-lastSalute<2000);
        draw_spirit(l,CX,160,.94f,wave?Mica::Joy:Mica::Curious,tint(),ms);
        l.lines(s.friends ? tr({"Friends","Amigos","Amics","Amici"}) :
             tr({"Tap both faces together to become friends","Tocad las dos caras a la vez para ser amigos","Toqueu les dues cares alhora per fer-vos amics","Toccate i due visi insieme per diventare amici"}),252,2,330,s.friends?tint():DIM,t20);
      } else {
        const bool won=s.court.score[s.left?0:1]>=2;
        l.label(t_title,won?tr({"You won","Has ganado","Has guanyat","Hai vinto"}):tr({"Good game","Buen juego","Bona partida","Bella partita"}),CX,86,TEXT,1,302);
        draw_spirit(l,CX,179,.81f,won?Mica::Joy:Mica::Idle,tint(),ms);
        orbit_score(l,s.court,272);
      }
      l.button(CX,334,294,64,s.ready ? tr({"Waiting","Esperando","Esperant","In attesa"}) :
                 s.invite ? tr({"Accept game","Aceptar partida","Accepta la partida","Accetta partita"}) :
                 s.stage==Score ? tr({"Play again","Volver a jugar","Torna a jugar","Rigioca"}) :
                 tr({"Play","Jugar","Juga","Gioca"}),tint());
    }
    l.label(t20,tr({"Exit","Salir","Surt","Esci"}),CX,399,DIM);
  }
  l.finish();
}
static void orbit_draw() { orbitLayer.draw(); }
static const HaloScreen ORBIT_SCREEN={orbit_enter,orbit_update,orbit_layout,orbit_draw,false,HALO_HOME_UP,orbit_leave};
