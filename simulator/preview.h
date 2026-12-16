#pragma once
// Separate program, session, clock and framebuffer. These APIs never mount
// an app, dispatch routes, start the microphone, or modify the watch profile.
namespace Preview {
static uint8_t bytes[Scene::maxBytes];
static Scene::Program program;
static Scene::Session session;
static Scene::Data data;
static Design::Surface surface;
static bool ready;
static unsigned route;
static char clockText[8],app[13];
static uint32_t pixels[466*466];
static uint16_t band[466*16];
}
API(previewBuffer) uint8_t *previewBuffer(){Preview::ready=false;return Preview::bytes;}
API(previewStart) bool previewStart(unsigned size,uint32_t now){
  using namespace Preview;
  ready=false;
  if(!size || size>sizeof(bytes) || !program.load(bytes,size,Studio::checksum(bytes,size)))return false;
  session={};session.state=program.initial;session.entered=now;session.seed=6301;
  route=0;surface.ready=false;ready=true;
  return true;
}
API(previewPage) int previewPage(){return Preview::ready ? int(Preview::session.state.page) : -1;}
// Return the evaluated anchor without exposing pointers to the scene.
API(previewLayer) int previewLayer(int index,int field){
  using namespace Preview;
  if(!ready || !surface.ready || index<0 || unsigned(index)>=surface.count)return -1;
  const auto &n=surface.art[index].node;
  if(field==0)return int(roundf(n.x));
  if(field==1)return int(roundf(n.y));
  return n.visible;
}
API(previewApp) const char *previewApp(){return Preview::app;}
API(previewTap) int previewTap(int x,int y,uint32_t now){
  using namespace Preview;
  if(!ready || !surface.ready || (program.face && surface.page))return -1;
  Scene::Route result;
  if(!session.tap(program,data,x,y,now,result))return -1;
  memcpy(app,result.id,sizeof(app));
  return result.effect;
}
API(previewFrame) uint32_t *previewFrame(uint32_t now,int page,int seconds,int battery,unsigned flags){
  using namespace Preview;
  if(!ready || battery< -1 || battery>100 || seconds<0 || seconds>=86400)return nullptr;
  if(page>=0 && page<program.pageCount){
    if(session.state.page!=page)surface.ready=false;
    session.state.page=uint8_t(page);
    session.entered=now;
  }else if(page!=-1)return nullptr;
  session.tick(program,now);
  const auto index=session.state.page;
  const bool dim=program.face && index;
  data=Design::inputs(program,dim);
  auto *d=data.value;
  d[Scene::Valid]=1;
  d[Scene::Economy]=(flags&1)!=0;
  d[Scene::Live]=!dim && !d[Scene::Economy] && program.info.seconds;
  d[Scene::Hour24]=seconds/3600;
  d[Scene::Hour]=watch_hour(seconds/3600);
  d[Scene::Minute]=(seconds/60)%60;
  d[Scene::Second]=d[Scene::Live]?seconds%60:0;
  d[Scene::Battery]=battery;
  d[Scene::Weather]=(flags&2)!=0;
  d[Scene::Temperature]=d[Scene::Weather]?21:0;
  d[Scene::Condition]=d[Scene::Weather]?1:0;
  snprintf(clockText,sizeof(clockText),"%02d:%02d",d[Scene::Hour],d[Scene::Minute]);
  data.names[0]=clockText;
  data.names[4]=d[Scene::Hour24]<12?"AM":"PM";
  session.clock(program,data,now);
  if(!d[Scene::Live]){
    d[Scene::Elapsed]=d[Scene::Elapsed]/60*60;
    d[Scene::Left]=(d[Scene::Left]+59)/60*60;
  }
  if(!surface.layout(program,index,session.state,data,{},tint(),Studio::revision()))return nullptr;
  const auto old=hb;
  for(int y=0;y<466;y+=16){
    memset(band,0,sizeof(band));
    hb={band,y,min(16,466-y),0,465,0,466};
    surface.draw();
    for(int i=0;i<466*hb.rows;i++){
      const uint32_t c=__builtin_bswap16(band[i]);
      pixels[466*y+i]=0xFF000000u|((c>>11)*255/31)|(((c>>5&63)*255/63)<<8)|(((c&31)*255/31)<<16);
    }
  }
  hb=old;
  return pixels;
}
