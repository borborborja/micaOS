// Included from panels.h. Snapshot serials when the owner opens the prompt.
// A new notification or a replacement during review is never part of it.
static constexpr LocalText backLabel={"Back","Volver","Torna","Indietro"};
static constexpr LocalText answerLabel={"Reply","Responder","Respon","Rispondi"};
static constexpr LocalText photoLabel={"Picture","Imagen","Imatge","Immagine"};
static constexpr LocalText abortLabel={"Cancel","Cancelar","Cancel·la","Annulla"};
static constexpr LocalText quickReplies[]={
  {"Yes","Sí","Sí","Sì"},{"No","No","No","No"},
  {"Thanks!","¡Gracias!","Gràcies!","Grazie!"},{"On my way","Voy de camino","Estic de camí","Sto arrivando"}
};
static void subpage(Page next){
  page=next;since=halo_ms();pressed=0;halo_damage_all();
}
static void confirmClear(bool all){
  bulk=all;
  art->localCount=art->remoteCount=0;
  const auto n=all?min(Mica::cardCount(false),Mica::cardCapacity):1;
  for(unsigned i=0;i<n;++i){
    const auto c=all?Mica::card(i,false):bySerial(selected);
    if(!c.serial || c.call)continue;
    art->remove[art->localCount++]=c.serial;
    if((c.android&WA::dismiss) && c.uid)art->remote[art->remoteCount++]=c.uid;
  }
  if(art->localCount)subpage(Clear);
  else key_message(tr({"Nothing to dismiss","No hay nada que quitar","No hi ha res per treure","Nulla da rimuovere"}));
}
static void removeHere(){
  for(unsigned i=0;i<art->localCount;++i)Mica::dismissAlert(art->remove[i]);
  art->localCount=0;
}
static void returnToAlert(){
  if(!selected || !bySerial(selected).serial)show(Inbox);
  else {const auto id=selected;show(Detail);selected=id;}
}
static void previous(){
  if(page==Result || (page==Clear && bulk)){show(Inbox);return;}
  if(page==Review || page==Compose){subpage(Respond);return;}
  returnToAlert();
}
static void startResponse(const Mica::Card &c){
  if(!(c.android&WA::reply))return;
  art->draft[0]=0;art->keyboard=0;
  subpage(Respond);
}
static void startPhoto(const Mica::Card &c){
  if(!(c.android&WA::image))return;
  if(!art->photo){
    auto *p=ps_malloc(sizeof(WA::Picture));
    if(p)art->photo=new(p)WA::Picture{};
  }
  if(!art->photo || !WA::channel.view(c)){
    key_message(tr({"Picture unavailable","Imagen no disponible","Imatge no disponible","Immagine non disponibile"}));return;
  }
  art->photo->w=0;subpage(Photograph);
}
static void keyboardInput(){
  unsigned n=strlen(art->draft);
  if(tapped(155,57,98,51)){previous();return;}
  if(tapped(145,397,76,54))art->keyboard=(art->keyboard+1)%4;
  else if(tapped(CX,397,76,54)){
    while(n && (uint8_t(art->draft[--n])&0xc0)==0x80){}
    art->draft[n]=0;
  }else if(tapped(321,397,76,54)){
    while(n && art->draft[n-1]==' ')art->draft[--n]=0;
    if(n){part=0;subpage(Review);}
  }else for(int i=0;i<30;i++)if(tapped(TaskApp::col(i),TaskApp::row(i),58,52)){
    char glyph[5];TaskApp::key(art->keyboard,i,glyph);
    if(*glyph==' ' && (!n || art->draft[n-1]==' '))return;
    if(n+strlen(glyph)<=WA::limit)strcpy(art->draft+n,glyph);
    if(art->keyboard==1)art->keyboard=0;
    break;
  }
}
static void actionUpdate(){
  const auto c=bySerial(selected);
  if(page!=Result && !(page==Clear && bulk) && !c.serial){show(Inbox);return;}
  unsigned progress=0;
  if(page==Result){
    const auto state=WA::channel.read(progress);
    if(state==WA::Ok && !replying && art->localCount)removeHere();
    if(state!=WA::Waiting && tapped(CX,337,236,65))show(Inbox);
    return;
  }
  if(!Mica::due(halo_finger.t0,since+180))return;
  if(page==Compose){keyboardInput();return;}
  if(page==Photograph){
    if(tapped(CX,390,180,60))previous();
    return;
  }
  if(page==Clear){
    if(tapped(CX,383,183,59)){previous();return;}
    if(tapped(CX,art->remoteCount?234:284,280,62)){removeHere();show(Inbox);return;}
    if(art->remoteCount && tapped(CX,310,280,62)){
      if(WA::channel.clear(art->remote,art->remoteCount)){
        replying=false;subpage(Result);
      }else key_message(tr({"Check connection","Revisa la conexión","Revisa la connexió","Verifica la connessione"}));
    }
    return;
  }
  if(page==Respond){
    if(tapped(CX,377,197,58)){previous();return;}
    if(tapped(CX,141,283,66)){subpage(Compose);return;}
    for(int i=0;i<4;i++)if(tapped(147+172*(i%2),222+72*(i/2),162,64)){
      strlcpy(art->draft,tr(quickReplies[i]),sizeof(art->draft));
      part=0;subpage(Review);return;
    }
  }else if(page==Review){
    if(tapped(CX,224,320,171) && parts>1){part=(part+1)%parts;return;}
    if(tapped(149,358,146,64)){previous();return;}
    if(tapped(310,358,147,64)){
      if(WA::channel.answer(c,art->draft)){
        WA::wipe(art->draft,sizeof(art->draft));replying=true;subpage(Result);
      }else key_message(tr({"Check connection","Revisa la conexión","Revisa la connexió","Verifica la connessione"}));
    }
  }
}
static const char *actionStatus(WA::Result result){
  switch(result){
    case WA::Waiting:return tr({"Waiting for phone","Esperando al móvil","Esperant el mòbil","Attendo il telefono"});
    case WA::Ok:return replying?tr({"Sent to app","Enviada a la app","Enviada a l’app","Inviata all’app"}):
      tr({"Removed","Eliminado","S’ha retirat","Rimosso"});
    case WA::Gone:return tr({"Notification changed","La notificación ha cambiado","La notificació ha canviat","Notifica cambiata"});
    case WA::Unlock:return tr({"Unlock the phone","Desbloquea el móvil","Desbloqueja el mòbil","Sblocca il telefono"});
    case WA::Unsupported:return tr({"Action unavailable","Acción no disponible","Acció no disponible","Azione non disponibile"});
    case WA::Partial:return tr({"Some remain","Quedan notificaciones","Queden notificacions","Restano notifiche"});
    default:return tr({"No confirmation","Sin confirmación","Sense confirmació","Nessuna conferma"});
  }
}
static void actionLayout(){
  const auto c=bySerial(selected);
  if(page==Compose){TaskApp::drawKeyboard(layer,art->draft,art->keyboard,WA::limit,tr(answerLabel));return;}
  unsigned progress=0;
  if(page==Photograph){
    auto *photo=art->photo;
    const auto state=WA::channel.read(progress,photo->w?nullptr:photo);
    layer.label(t24,c.action,CX,49,tint(),1,228);
    if(state==WA::Ready && photo->w && photo->h){
      const float w=photo->w,h=photo->h;
      const float fit=fminf(411.f/sqrtf(w*w+h*h),284.f/h);
      art->image=HaloImage{int16_t(w),int16_t(h),photo->data,nullptr,nullptr,nullptr,c.serial};
      layer.image(CX,218,art->image,fit);
    }else if(state==WA::Waiting){
      char pct[18];snprintf(pct,sizeof(pct),"%u %%",progress);
      layer.label(t24,tr(photoLabel),CX,176,tint());
      layer.label(t_title,pct,CX,235,TEXT);
      layer.pill(CX,295,250,12,CARD_HI);
      if(progress)layer.pill(CX-125+1.25f*progress,295,2.5f*progress,12,tint());
    }else layer.label(t24,actionStatus(state),CX,225,TEXT,1,351);
    layer.button(CX,390,176,56,tr(backLabel),CARD_HI,TEXT);return;
  }
  if(page==Clear){
    layer.label(t_title,tr({"Remove notifications?","¿Quitar notificaciones?","Vols treure notificacions?","Rimuovi notifiche?"}),CX,98,TEXT,1,319);
    char summary[72];
    snprintf(summary,sizeof(summary),tr({"Mica · %u     Phone · %u","Mica · %u     Móvil · %u","Mica · %u     Mòbil · %u","Mica · %u     Telefono · %u"}),art->localCount,art->remoteCount);
    layer.label(t24,bulk?summary:c.title,CX,157,DIM,1,350);
    layer.button(CX,art->remoteCount?234:284,280,62,tr({"Only on Mica","Solo en Mica","Només a la Mica","Solo su Mica"}),CARD_HI,TEXT);
    if(art->remoteCount)layer.button(CX,310,280,62,tr({"Mica and phone","Mica y móvil","Mica i mòbil","Mica e telefono"}),0x51262B,0xFFB7B0);
    layer.button(CX,383,183,55,tr(abortLabel),0x1C3031,tint());return;
  }
  if(page==Result){
    const auto state=WA::channel.read(progress);
    layer.label(t24,replying?tr(answerLabel):tr(alerts),CX,121,tint());
    layer.label(t_title,actionStatus(state),CX,217,TEXT,1,355);
    if(state!=WA::Waiting)layer.button(CX,337,236,63,tr(alerts),CARD_HI,TEXT);
    return;
  }
  layer.label(t20,c.action,CX,49,tint(),1,215);
  layer.label(t24,c.title,CX,89,TEXT,1,292);
  if(page==Respond){
    layer.button(CX,141,283,64,tr({"Write a reply","Escribe una respuesta","Escriu una resposta","Scrivi una risposta"}),tint());
    for(int i=0;i<4;i++)
      layer.button(147+172*(i%2),222+72*(i/2),162,62,tr(quickReplies[i]),CARD_HI,TEXT);
    layer.button(CX,377,197,56,tr(backLabel),0x1C3031,tint());
  }else{
    char line[162];
    const char *body=art->draft,*start=body;
    unsigned row=0;
    while(*body){
      if(row==part*4)start=body;
      const auto *next=Layer::wrap(body,328,t24,line);
      if(next==body)break;
      ++row;body=next;
    }
    parts=max(1u,(row+3)/4);
    const unsigned lines=min(4u,row-4*part);
    layer.pill(CX,203,364,42+32*lines,0x1C3031,1,29);
    for(unsigned i=0;i<lines;i++){
      start=Layer::wrap(start,328,t24,line);
      layer.label(t24,line,CX,203+32*i-16*(lines-1),TEXT,1,328);
    }
    if(parts>1){
      snprintf(line,sizeof(line),"%u / %u   >",part+1,parts);
      layer.label(t20,line,CX,304,tint());
    }
    layer.button(149,358,146,62,tr(abortLabel),CARD_HI,TEXT);
    layer.button(310,358,147,62,tr({"Send","Enviar","Envia","Invia"}),tint());
  }
}
