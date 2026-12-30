#pragma once
#include "src/catalogue.h"
#include "src/node.h"
#include "wifi_request.h"
#include "wifi_screen.h"

namespace CatalogueScreen {
namespace Net=Mica::Catalogue;
using Phase=Net::Phase;
using Type=Net::Type;
using Item=Net::Item;
using Source=Net::Source;
static constexpr LocalText back={"Back","Volver","Torna","Indietro"};
static constexpr LocalText stop={"Cancel","Cancelar","Cancel·la","Annulla"};
static constexpr LocalText installed={"Installed","Instalados","Instal·lats","Installati"};
static constexpr LocalText repos={"Repositories","Repositorios","Repositoris","Repository"};
static constexpr LocalText explore={"Browse via Wi-Fi","Explorar por Wi-Fi","Explora per Wi-Fi","Esplora via Wi-Fi"};
static constexpr LocalText forget={"Remove repository","Quitar repositorio","Treu el repositori","Rimuovi repository"};
static constexpr LocalText add={"Add repository","Añadir repositorio","Afegeix repositori","Aggiungi repository"};
static constexpr LocalText uninstall={"Uninstall","Desinstalar","Desinstal·la","Disinstalla"};
static constexpr LocalText groups[]={
  {"Faces","Esferas","Esferes","Quadranti"},
  {"Pets","Mascotas","Mascotes","Mascotte"},
  {"Apps","Apps","Apps","App"}
};
static constexpr uint32_t colors[]={0x8BEBCC,0xF6B5EA,0xA8C7FA},warn=0xFFABA0;
enum Page { Start, Sources, SourceInfo, Confirm, Keyboard, Groups, Browse, Installed, Detail, Working, Result };
enum Action { Fetch, Add, Forget, Install, Remove, Activate };
struct Shelf {
  Studio::Catalog device;
  Net::Index index;
  Source source,chosen;
  Item item;
  char url[Net::maxUrl+1];
  unsigned entries[Net::maxItems];
};
static Shelf *shelf;
static Layer display;
static WifiRequest radio;
static Page page,previous;
static Action operation;
static Phase result;
static Type group;
static unsigned sheet,total,pick,keyboard;
static bool local,invalid;
static int slot;
static unsigned petProfile;
static const char *profileName(unsigned index,char (&out)[80]){
  const auto p=Mica::Node::status().profiles;
  const auto *label=tr({"Profile","Perfil","Perfil","Profilo"});
  if(p.enabled(index))snprintf(out,sizeof(out),"%s %u · %s",label,index+1,p.label(index));
  else snprintf(out,sizeof(out),"%s %u",label,index+1);
  return out;
}
static uint32_t fingerprint;
static bool fresh,upgrade,active;
static void leave(){
  radio.cancel();Net::cancel();
  if(shelf){shelf->~Shelf();free(shelf);shelf=nullptr;}
}
static void enter(){
  leave();
  page=Start;local=false;sheet=0;
  auto *mem=ps_malloc(sizeof(Shelf));
  if(!mem)return;
  shelf=new(mem) Shelf{};
  shelf->source=Net::builtin;
  Studio::catalog(shelf->device);
}
static unsigned count(Type t){
  unsigned n=0;
  for(unsigned i=0;i<shelf->index.count;++i)if(shelf->index.items[i].kind==t)++n;
  return n;
}
static Type kind(unsigned id){return Studio::isFace(id)?Type::Face:Studio::isPet(id)?Type::Pet:Type::App;}
static const Mini::Info &app(unsigned id){
  return Studio::isFace(id)?shelf->device.faces[id-Studio::firstFace]:shelf->device.apps[id];
}
static bool damaged(unsigned id){return shelf->device.damaged&(1u<<id);}
static bool used(unsigned id){
  return damaged(id) || (Studio::isPet(id)?shelf->device.mascot(id).bytes!=0:app(id).bytes!=0);
}
static unsigned pages(){return (total+2)/3;}
static void collect(){
  total=0;
  if(page==Sources)total=Net::sourceCount()+1;
  else if(page==Installed || page==Start){
    for(unsigned i=Studio::firstFace;i<Studio::firstExtraPet;i++)if(used(i))shelf->entries[total++]=i;
    for(unsigned i=0;i<Studio::petCount;++i)
      if(used(Studio::petAt(i)))shelf->entries[total++]=Studio::petAt(i);
    for(unsigned i=0;i<Mini::slots;i++)if(used(i))shelf->entries[total++]=i;
  }else if(page==Browse){
    for(unsigned i=0;i<shelf->index.count;++i)
      if(shelf->index.items[i].kind==group)shelf->entries[total++]=i;
  }
  if(sheet>=pages())sheet=pages()?pages()-1:0;
}
static void list(Page p,bool reset=true){
  page=p;if(reset)sheet=0;
  Studio::catalog(shelf->device);collect();
}
static Item fromDevice(unsigned id){
  Item o{};o.kind=kind(id);
  if(damaged(id)){
    snprintf(o.title,sizeof(o.title),"#%u",id+1);
  }else if(Studio::isPet(id)){
    const auto &p=shelf->device.mascot(id);
    strcpy(o.title,p.name);o.bytes=p.bytes;o.crc=p.crc;o.tint=3;
  }else {
    const auto &a=app(id);
    strcpy(o.title,a.title);strcpy(o.subtitle,a.subtitle);strcpy(o.id,a.id);
    o.bytes=a.bytes;o.crc=a.crc;o.revision=a.revision;o.tint=a.tint;
  }
  return o;
}
static int match(const Item &item){
  if(item.kind==Type::Pet){
    const auto target=Studio::petAt(petProfile);
    const auto &pet=shelf->device.mascot(target);
    return pet.bytes && item.crc==pet.crc?int(target):-1;
  }
  const bool face=item.kind==Type::Face;
  for(unsigned i=face?Studio::firstFace:0;i<(face?Studio::firstExtraPet:Mini::slots);i++)
    if(app(i).bytes && !strcmp(app(i).id,item.id))return int(i);
  return -1;
}
static bool selected(int id){return Studio::isFace(id) && ui.face==4+id-int(Studio::firstFace);}
static void detail(unsigned i){
  local=page==Installed;
  auto &item=shelf->item;
  item=local?fromDevice(i):shelf->index.items[i];
  if(item.kind==Type::Pet)petProfile=local?Studio::petNumber(i):Mica::Node::status().profiles.current;
  slot=local?int(i):match(item);
  const Item saved=slot<0?Item{}:fromDevice(unsigned(slot));
  fingerprint=saved.crc;
  fresh=slot<0;
  upgrade=!fresh && item.revision>saved.revision;
  active=selected(slot);
  page=Detail;
}
static bool canActivate(){
  return !fresh && !upgrade && !active && shelf->item.kind==Type::Face && shelf->item.bytes;
}
static bool action(){return fresh || upgrade || canActivate();}
static void begin(Action a){
  previous=page;operation=a;
  if(a==Fetch || a==Add || a==Install){
    if(a==Install)radio.request();
    else radio.review();
    return;
  }
  if(Net::running()){result=Phase::Busy;page=Result;return;}
  if(a==Forget)Net::removeSource(shelf->chosen);
  else Net::manage(unsigned(slot),fingerprint,a==Activate);
  page=Working;
}
static void finish(){
  const auto phase=Net::view().phase;
  if(phase==Phase::Ready){
    if(Net::copyIndex(shelf->index)){
      shelf->source=shelf->chosen;
      strcpy(shelf->source.name,shelf->index.name);
      page=Groups;sheet=0;return;
    }
  }else if(phase==Phase::Cancelled || phase==Phase::Idle){
    Net::cancel();page=previous;return;
  }else if(Net::running())return;
  result=phase==Phase::Ready?Phase::Invalid:phase;
  if(result==Phase::Done && operation==Forget && !strcmp(shelf->chosen.url,shelf->source.url))
    shelf->source=Net::builtin;
  if(result==Phase::Done && operation==Add){
    Net::readSource(Net::sourceCount()-1,shelf->chosen);
    shelf->source=shelf->chosen;
  }
  Net::cancel();
  page=Result;
}
static void goBack(){
  switch(page){
    case Start:halo_nav_back();break;
    case SourceInfo:list(Sources,false);break;
    case Confirm:page=SourceInfo;break;
    case Keyboard:list(Sources);break;
    case Groups:case Sources:case Installed:list(Start);break;
    case Browse:page=Groups;break;
    case Detail:list(local?Installed:Browse,false);break;
    case Working:Net::cancel();page=previous;break;
    case Result:
      if(result!=Phase::Done){page=previous;break;}
      if(operation==Add || operation==Forget)list(Sources);
      else list(local?Installed:Browse,false);
      break;
  }
}

static constexpr const char *letters[]={
  "abcdefghijklmnopqrstuvwxyz.-_/",
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ.-_/",
  "1234567890.-_/:~abcdefghijklmn"
};
static void input(){
  if(tapped(155,57,98,51)){goBack();return;}
  auto &url=shelf->url;
  const size_t n=strlen(url);
  if(tapped(145,397,76,54)){
    keyboard=(keyboard+1)%3;invalid=false;
  }else if(tapped(CX,397,76,54)){
    if(n)url[n-1]=0;
    invalid=false;
  }else if(tapped(321,397,76,54)){
    shelf->chosen={};
    invalid=!Net::complete(url,shelf->chosen.url);
    if(!invalid)begin(Add);
  }else for(int i=0;i<30;++i)if(tapped(WifiScreen::col(i),WifiScreen::row(i),58,52)){
    if(n<Net::maxUrl){url[n]=letters[keyboard][i];url[n+1]=0;invalid=false;}
    else invalid=true;
    break;
  }
}
static void update(float){
  if(!shelf){if(tapped(CX,386,208,55))halo_nav_back();return;}
  if(dp_locked || Mica::locked || Mica::closing){
    radio.cancel();Net::cancel();
    if(page==Working)page=previous;
    return;
  }
  if(radio.active()){
    if(radio.update()){
      if(Net::running()){result=Phase::Busy;page=Result;}
      else {
        const auto &s=operation==Install?shelf->source:shelf->chosen;
        Net::request(s,operation==Add,operation==Install?&shelf->item:nullptr,Studio::petAt(petProfile));
        page=Working;
      }
      radio.cancel();
    }
    return;
  }
  if(page==Keyboard){input();return;}
  if(page==Working){
    finish();
    if(page==Working && tapped(CX,386,208,55) && Net::view().phase!=Phase::Saving)goBack();
    return;
  }
  if(tapped(CX,386,208,55)){goBack();return;}
  if(page==Start){
    if(tapped(CX,148,340,72)){shelf->chosen=shelf->source;begin(Fetch);}
    else if(tapped(CX,225,340,70))list(Installed);
    else if(tapped(CX,302,340,70))list(Sources);
  }else if(page==Groups){
    for(unsigned i=0;i<3;i++)if(tapped(CX,148+i*77,340,70) && count(Type(i))){
      group=Type(i);list(Browse);return;
    }
  }else if(page==Sources || page==Installed || page==Browse){
    if(!total && tapped(CX,286,287,56)){shelf->chosen=shelf->source;begin(Fetch);return;}
    if(pages()>1){
      if(tapped(110,79,66,61))sheet=(sheet+pages()-1)%pages();
      else if(tapped(356,79,66,61))sheet=(sheet+1)%pages();
      else sheet=unsigned(swipe_page(&display,int(sheet),int(pages())));
    }
    for(unsigned i=0;i<3 && sheet*3+i<total;i++)if(tapped(CX,148+77*i,340,70)){
      const unsigned row=sheet*3+i;
      if(page==Sources){
        if(!row){page=Keyboard;keyboard=0;shelf->url[0]=0;invalid=false;}
        else if(Net::readSource(row-1,shelf->chosen)){pick=row-1;page=SourceInfo;}
      }else detail(shelf->entries[row]);
      return;
    }
  }else if(page==SourceInfo || page==Confirm){
    if(page==SourceInfo && tapped(CX,239,302,60))begin(Fetch);
    else if(pick && tapped(CX,309,288,60)){
      if(page==Confirm)begin(Forget);else page=Confirm;
    }
  }else if(page==Detail){
    if(!local && shelf->item.kind==Type::Pet && tapped(CX,151,341,59)){
      petProfile=(petProfile+1)%Studio::petCount;
      slot=match(shelf->item);fresh=slot<0;
      fingerprint=fresh?0:fromDevice(unsigned(slot)).crc;
      upgrade=active=false;
    }else if(action() && tapped(CX,248,316,61))begin(canActivate()?Activate:Install);
    else if(!fresh && tapped(CX,317,284,58))begin(Remove);
  }else if(page==Result && tapped(CX,300,284,60)){
    if((result==Phase::Full || result==Phase::Space) && operation==Install)list(Installed);
    else if(result==Phase::Done && operation!=Forget && operation!=Add && operation!=Remove)halo_nav_to_face(true);
    else if(result==Phase::Done && operation==Add){shelf->chosen=shelf->source;begin(Fetch);}
  }
}
static void keyboardView(Layer &l){
  const char *text=shelf->url;
  const auto n=strlen(text);
  l.pill(155,57,91,40,CARD_HI);
  l.label(t20,tr(stop),155,57,TEXT,.93f,81);
  l.label(t20,"https://",279,57,DIM,.96f,137);
  l.label(t24,invalid?tr({"Check address","Revisa la dirección","Revisa l’adreça","Verifica indirizzo"}):
    n?text+(n>23?n-23:0):"example.org/mica",CX,94,invalid?warn:tint(),.95f,302);
  for(unsigned i=0;i<30;i++){
    const int x=WifiScreen::col(i),y=WifiScreen::row(i);
    const bool held=halo_finger.down && !halo_finger.owner && fabsf(halo_finger.x-x)<29 && fabsf(halo_finger.y-y)<26;
    char glyph[]={letters[keyboard][i],0};
    l.pill(x,y,53,47,held?tint():WifiScreen::base,1,14);
    l.label(t24,glyph,x,y,held?0:TEXT,1,46);
  }
  static const char *modes[]={"ABC","123","abc"};
  l.button(145,397,76,51,modes[keyboard],CARD_HI,TEXT);
  l.pill(CX,397,76,51,CARD_HI);
  l.label(t20,tr({"Del","Borra","Esborra","Canc"}),CX,397,TEXT,.92f,65);
  l.button(321,397,76,51,"OK",n?tint():0x556465);
}
static void row(Layer &l,unsigned i,const char *label,const char *note,uint32_t color){
  const int y=148+i*77;
  l.pill(CX,y,340,69,CARD_HI);
  l.pill(CX-142,y,9,29,color);
  l.label(t24,label,CX+6,y-(!note||!*note?0:12),TEXT,.98f,266);
  if(note && *note)l.label(t20,note,CX+6,y+15,color,.90f,267);
}
static void stepper(Layer &l,const char *name){
  l.label(t24,name,CX,pages()>1?50:71,TEXT,1,pages()>1?244:301);
  if(pages()>1){
    for(int i:{-1,1}){
      l.pill(CX+i*123,79,55,49,CARD_HI);
      l.label(ic24,i<0?"\uf053":"\uf054",CX+i*123,79,tint(),.73f);
    }
    char info[19];snprintf(info,sizeof(info),"%u / %u",sheet+1,pages());
    l.label(t20,info,CX,87,DIM);
  }
}
static void listing(Layer &l){
  stepper(l,page==Sources?tr(repos):page==Installed?tr(installed):tr(groups[unsigned(group)]));
  if(!total){
    l.lines(tr({"Nothing installed yet.","Aún no has instalado nada.","Encara no hi ha res instal·lat.","Ancora nessuna installazione."}),197,2,350,TEXT);
    l.button(CX,286,287,56,tr(explore),tint());
  }
  for(unsigned i=0;i<3 && sheet*3+i<total;++i){
    const unsigned at=sheet*3+i;
    if(page==Sources){
      if(!at)row(l,i,tr(add),"+ HTTPS",tint());
      else {
        Source src{};
        if(Net::readSource(at-1,src)){
          char host[81]{};
          memcpy(host,src.url+8,strcspn(src.url+8,"/:"));
          row(l,i,src.name,at==1?tr({"Built in","Incluido","Inclòs","Incluso"}):host,at==1?tint():colors[2]);
        }
      }
      continue;
    }
    const auto id=shelf->entries[at];
    const auto item=page==Installed?fromDevice(id):shelf->index.items[id];
    const int matchId=page==Installed?int(id):match(item);
    const char *note=page==Installed?tr(groups[unsigned(item.kind)]):item.subtitle;
    if(!item.bytes)note=tr({"Damaged","Dañado","Malmès","Danneggiato"});
    else if(matchId>=0){
      if(page==Browse && item.revision>fromDevice(unsigned(matchId)).revision)note=tr({"Update","Actualizar","Actualitza","Aggiorna"});
      else if(selected(matchId))note=tr({"Active face","Esfera activa","Esfera activa","Quadrante attivo"});
      else if(page==Browse)note=tr({"Installed","Instalado","Instal·lat","Installato"});
    }
    char who[80];
    if(page==Installed && item.kind==Type::Pet && item.bytes)note=profileName(Studio::petNumber(id),who);
    row(l,i,item.title,note,item.bytes?Mica::accents[item.tint]:warn);
  }
}

static void describe(Layer &l){
  const auto &item=shelf->item;
  const auto color=Mica::accents[item.tint];
  l.label(t20,tr(groups[unsigned(item.kind)]),CX,51,color,1,237);
  l.label(t_title,item.title,CX,103,TEXT,.95f,328);
  const char *note=item.subtitle;
  if(!item.bytes)note=tr({"Damaged file","Archivo dañado","Fitxer malmès","File danneggiato"});
  else if(active && !upgrade)note=tr({"Active face","Esfera activa","Esfera activa","Quadrante attivo"});
  else if(!fresh && !upgrade && !canActivate())
    note=tr({"Installed","Instalado","Instal·lat","Installato"});
  if(item.kind==Type::Pet){
    char who[80];profileName(petProfile,who);
    if(!local){
      l.pill(CX,151,335,48,CARD_HI);
      l.label(ic24,"\uf054",370,151,color,.7f);
    }
    l.label(t24,who,CX-(local?0:10),151,color,.95f,270);
  }else l.label(t24,note,CX,151,TEXT,.95f,359);
  char size[49];
  if(item.bytes){
    if(item.kind==Type::Pet)snprintf(size,sizeof(size),"%u B%s",unsigned(item.bytes),
        fresh && used(Studio::petAt(petProfile))?tr({" · Replace pet"," · Sustituir mascota"," · Substitueix mascota"," · Sostituisci mascotte"}):"");
    else snprintf(size,sizeof(size),"v%u · %u B",unsigned(item.revision),unsigned(item.bytes));
    l.label(t20,size,CX,188,DIM);
  }
  if(action()){
    const char *what=canActivate()?tr({"Activate","Activar","Activa","Attiva"}):
       upgrade?tr({"Update","Actualizar","Actualitza","Aggiorna"}):
       tr({"Install","Instalar","Instal·la","Installa"});
    l.button(CX,248,316,61,what,tint());
  }else if(item.kind==Type::Pet)l.label(t20,tr({"Restore Mica","Recuperar a Mica","Recupera la Mica","Ripristina Mica"}),CX,248,DIM);
  if(!fresh)l.button(CX,317,284,58,tr(uninstall),0x40252A,warn);
  else l.label(t20,shelf->source.name,CX,315,DIM,1,296);
}
static const char *message(Phase p){
  switch(p){
    case Phase::Fetching:return tr({"Loading catalogue…","Cargando catálogo…","Carregant el catàleg…","Caricamento catalogo…"});
    case Phase::Downloading:return tr({"Downloading…","Descargando…","Descarregant…","Download…"});
    case Phase::Review:return tr({"Confirm on the watch","Confirma en el reloj","Confirma al rellotge","Conferma sull’orologio"});
    case Phase::Done:
      if(operation==Remove)return tr({"Uninstalled","Desinstalado","Desinstal·lat","Disinstallato"});
      if(operation==Activate)return tr({"Face active","Esfera activa","Esfera activa","Quadrante attivo"});
      if(operation==Add)return tr({"Repository added","Repositorio añadido","Repositori afegit","Repository aggiunto"});
      if(operation==Forget)return tr({"Repository removed","Repositorio quitado","Repositori eliminat","Repository rimosso"});
      return tr({"Installed","Instalado","Instal·lat","Installato"});
    case Phase::Busy:case Phase::Clock:case Phase::Wifi:
      return UpdateScreen::description(p==Phase::Busy?UpdateScreen::Phase::Busy:
            p==Phase::Wifi?UpdateScreen::Phase::Wifi:UpdateScreen::Phase::Clock);
    case Phase::Unreachable:return tr({"Cannot reach this repository.","No se puede acceder al repositorio.","No es pot accedir al repositori.","Repository non raggiungibile."});
    case Phase::Changed:return tr({"File changed. Reload the list.","El archivo ha cambiado. Recarga la lista.","El fitxer ha canviat. Torna a obrir la llista.","Il file è cambiato. Ricarica l’elenco."});
    case Phase::Storage:return tr({"Cannot save changes.","No se pueden guardar los cambios.","No es poden desar els canvis.","Impossibile salvare le modifiche."});
    case Phase::Space:return tr({"Not enough space.","Falta espacio.","No hi ha prou espai.","Spazio insufficiente."});
    case Phase::Full:return operation==Add?
      tr({"Four extra repositories saved. Remove one first.","Ya hay cuatro repositorios extra. Quita uno.","Ja hi ha quatre repositoris més. Treu-ne un.","Hai quattro repository extra. Rimuovine uno."}):
      tr({"All slots in use. Uninstall one first.","Sin huecos. Desinstala uno antes.","No hi ha lloc. Desinstal·la’n un.","Posti esauriti. Disinstallane uno."});
    case Phase::Duplicate:return tr({"Already saved.","Ya está guardado.","Ja està desat.","Già salvato."});
    case Phase::Old:return tr({"Same or newer version installed.","Ya tienes esta versión o una más reciente.","Ja tens aquesta versió o una de més nova.","Hai questa versione o una più recente."});
    case Phase::Active:return tr({"Close the app first.","Cierra la app primero.","Tanca l’app abans.","Chiudi prima l’app."});
    case Phase::Demo:return tr({"Browse over Wi-Fi on your watch.","Explora por Wi-Fi desde el reloj.","Explora per Wi-Fi des del rellotge.","Esplora via Wi-Fi sull’orologio."});
    case Phase::Invalid:return tr({"Invalid repository or file.","Repositorio o archivo no válido.","Repositori o fitxer no vàlid.","Repository o file non valido."});
    default:return tr({"One moment…","Un momento…","Un moment…","Un attimo…"});
  }
}
static void layout(const HaloView &v){
  auto &l=display;
  if(!l.begin(v))return;
  if(!shelf){l.label(t24,message(Phase::Storage),CX,220,warn,1,350);}
  else if(radio.active()){radio.layout(l);l.finish();return;}
  else if(page==Keyboard){keyboardView(l);l.finish();return;}
  else if(page==Start){
    l.label(t_title,tr(STORE_ENTRY.title),CX,68,TEXT,.93f,284);
    row(l,0,tr(explore),shelf->source.name,tint());
    char n[55];snprintf(n,sizeof(n),"%s · %u",tr(installed),total);
    row(l,1,n,tr({"Activate or uninstall","Activar o desinstalar","Activa o desinstal·la","Attiva o disinstalla"}),colors[1]);
    row(l,2,tr(repos),tr({"Manage or add","Gestionar o añadir","Gestiona o afegeix","Gestisci o aggiungi"}),colors[2]);
  }else if(page==Groups){
    l.label(t_title,shelf->index.name,CX,68,TEXT,.93f,287);
    for(unsigned i=0;i<3;i++){
      const unsigned n=count(Type(i));
      char label[55];snprintf(label,sizeof(label),"%s · %u",tr(groups[i]),n);
      row(l,i,label,nullptr,n?colors[i]:DIM);
    }
  }else if(page==Sources || page==Installed || page==Browse)listing(l);
  else if(page==Detail)describe(l);
  else if(page==SourceInfo || page==Confirm){
    l.label(t24,shelf->chosen.name,CX,62,tint(),1,261);
    if(page==Confirm){
      l.lines(tr({"Keep everything installed on the watch and remove only this address?",
          "¿Quitar solo la dirección? Lo instalado se conserva.",
          "Vols treure només l’adreça? Es conserva el que tens instal·lat.",
          "Rimuovere solo l’indirizzo? I contenuti installati restano."}),126,4,322,TEXT);
    }else{
      l.lines(shelf->chosen.url+8,107,4,336,TEXT,t20);
      l.button(CX,239,302,60,tr(explore),tint());
    }
    if(pick)l.button(CX,309,288,60,tr(forget),0x40252A,warn);
  }else if(page==Result || page==Working){
    const auto status=Net::view();
    const auto p=page==Working?status.phase:result;
    const auto color=page==Working || p==Phase::Done?tint():warn;
    l.label(t24,tr(STORE_ENTRY.title),CX,63,color,1,270);
    const char *name=operation==Fetch || operation==Add || operation==Forget?shelf->chosen.name:shelf->item.title;
    l.label(t_title,name,CX,124,TEXT,.91f,333);
    l.lines(message(p),177,3,378,color);
    if(p==Phase::Downloading){
      char n[7];snprintf(n,sizeof(n),"%u%%",unsigned(status.percent));
      l.label(t_title,n,CX,256,TEXT);
      l.pill(CX,306,284,12,CARD_HI);
      int w=284*status.percent/100;
      if(w>12)l.pill(CX-142+w*.5f,306,w,12,tint());
    }else if((p==Phase::Full || p==Phase::Space) && operation==Install)
      l.button(CX,300,284,60,tr(installed),tint());
    else if(p==Phase::Done && operation!=Remove && operation!=Forget)
      l.button(CX,300,284,60,operation==Add?tr(explore):tr({"Home","Inicio","Inici","Home"}),tint());
  }
  if(page!=Working || Net::view().phase!=Phase::Saving)
    l.button(CX,386,208,55,tr(page==Working || page==Confirm?stop:back),CARD_HI,TEXT);
  l.finish();
}
static void draw(){display.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH,leave};
} // namespace CatalogueScreen
