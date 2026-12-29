// Compare the watch's retained, split-band redraw with a complete raster.
// Full-canvas WebAssembly rendering alone would hide stale pixels.
#define MICA_DAMAGE_TEST 1
#include "board.h"
#include <fstream>

static int leftEdge[HALO_BANDS],rightEdge[HALO_BANDS];
static void resetDamage(){
  for(int b=0;b<HALO_BANDS;++b){leftEdge[b]=HALO_W;rightEdge[b]=-1;}
}
void halo_damage(int x0,int y0,int x1,int y1){
  x0=max(x0,0);y0=max(y0,0);x1=min(x1,HALO_W-1);y1=min(y1,HALO_H-1);
  if(x0>x1 || y0>y1)return;
  for(int b=y0/HALO_ROWS;b<=y1/HALO_ROWS;++b){
    leftEdge[b]=min(leftEdge[b],x0);rightEdge[b]=max(rightEdge[b],x1);
  }
}
void halo_damage_f(float x0,float y0,float x1,float y1){
  halo_damage(halo_floor(x0)-1,halo_floor(y0)-1,halo_floor(x1)+2,halo_floor(y1)+2);
}
void halo_damage_all(){halo_damage(0,0,HALO_W-1,HALO_H-1);}

static Design::Surface surface{};
static HaloBackdrop background{};
static uint16_t partial[HALO_W*HALO_H];
static unsigned comparisons;
static void check(const char *id,int page,int frame){
  memset(screen,0,sizeof(screen));
  for(int b=0;b<HALO_BANDS;++b){
    const int first=b*HALO_ROWS,rows=min(HALO_ROWS,HALO_H-first);
    hb={screen+first*HALO_W,first,rows,0,HALO_W-1,0,HALO_W};
    // Independent reference: draw each original layer even when the
    // production renderer can combine the entire image stack.
    for(unsigned j=0;j<surface.count;++j)surface.art[j].draw(surface.lines);
    Charge::layer.draw();
    const int x=leftEdge[b],end=rightEdge[b],width=end-x+1;
    if(width<=0)continue;
    // The device draws into a trimmed buffer and splits across two cores.
    static uint16_t staging[HALO_W*HALO_ROWS+2];
    staging[0]=staging[width*rows+1]=0x637b;
    memset(staging+1,0,width*rows*sizeof(*staging));
    const int middle=x+(width-1)/2;
    hb={staging+1,first,rows,x,middle,x,width};
    surface.draw();Charge::layer.draw();
    if(middle<end){hb.x0=middle+1;hb.x1=end;surface.draw();Charge::layer.draw();}
    assert(staging[0]==0x637b && staging[width*rows+1]==0x637b);
    for(int row=0;row<rows;row++)
      memcpy(partial+(first+row)*HALO_W+x,staging+1+row*width,width*sizeof(*staging));
  }
  for(int i=0;i<HALO_W*HALO_H;++i)if(screen[i]!=partial[i]){
    fprintf(stderr,"%s page %d step %d, pixel %d,%d band %d..%d expected %04x got %04x\n",
            id,page,frame,i%HALO_W,i/HALO_W,leftEdge[i/HALO_W/HALO_ROWS],
            rightEdge[i/HALO_W/HALO_ROWS],screen[i],partial[i]);
    abort();
  }
  comparisons++;
}
int main(){
  using namespace Scene;
  setup();
  surface.background=&background;
  unsigned version=0;
  for(const char *id:{"face-meridia","face-marea","face-refugi","face-radar","app-pot","app-ritme","app-llanterna","stress",
                      "face-aire_bosc","face-aire_brasa","face-aire_iris","face-aire_litoral","face-aire_orbita"}){
    const bool layered=!strncmp(id,"face-aire_",10);
    std::ifstream in(std::string("build/designs/")+id+".mic2",std::ios::binary);
    assert(in.good());
    std::vector<uint8_t> bytes(std::istreambuf_iterator<char>(in),{});
    Program p;
    assert(p.load(bytes.data(),bytes.size(),++version));
    Mini::State state=p.initial;
    for(unsigned page=0;page<p.pageCount;++page){
      const bool dim=p.face && page>0;
      for(int frame=0;frame<76;++frame){
        Scene::Data d;
        d.value[Live]=!dim;
        d.value[Ambient]=dim;
        d.value[Valid]=1;
        d.value[Hour]=d.value[Hour24]=10;
        d.value[Minute]=frame/12;
        d.value[Second]=dim?0:frame%60;
        d.value[Day]=16;d.value[Month]=12;d.value[Year]=2026;d.value[Weekday]=3;
        d.value[Weather]=frame%10!=0;d.value[Temperature]=frame-14;d.value[Condition]=frame%4;
        d.value[Battery]=frame-1;d.value[Charging]=frame%3==0;d.value[Linked]=frame%2;
        d.value[Elapsed]=frame;d.value[Left]=80-frame;
        char time[12];
        snprintf(time,sizeof(time),"10:%02d",frame/12);
        d.names[0]=time;d.names[1]="DC, 16 DES";d.names[2]="DC";d.names[3]="DES";d.names[4]="AM";
        if(!strcmp(id,"app-llanterna")){state.reg[0]=frame%3;state.reg[1]=(frame/3)%3+1;}
        else if(!p.face){state.reg[0]=frame*175;state.reg[1]=frame%8+1;}
        HaloView view;
        if(frame>=60)view={float(71-frame),float(frame-60),.77f+.014f*(frame-60),.63f,true};
        if(layered && !dim && frame>=24 && frame<60){
          const float t=(frame-24)/36.f;
          view={-194.4f+367.f*t,70.3f-101.f*t,.56f+t*.47f,.25f+t*.75f,false};
        }
        resetDamage();
        const auto color=frame<51?0x33DDCCu:0xEE88FFu;
        assert(surface.layout(p,page,state,d,view,color,version));
        // The system badge must erase its previous bounds when a cable
        // is removed, even on a retained, full-colour catalogue face.
        HaloBattery supply{true,true,p.face && frame%5!=0,false,79,3930};
        supply.charging=supply.usb && frame%5<3;
        supply.full=supply.usb && frame%5==3;
        if(supply.full)supply.percent=100;
        Charge::layout(view,supply,dim);
        if(layered)assert(background.count==(!dim&&!view.over?6:0));
        check(id,page,frame);
        resetDamage();
        const auto count=surface.evaluations;
        assert(surface.layout(p,page,state,d,view,color,version));
        Charge::layout(view,supply,dim);
        assert(surface.evaluations==count);
        for(int b=0;b<HALO_BANDS;++b)assert(rightEdge[b]<leftEdge[b]);
      }
    }
  }
  printf("MICA2 · %u frames match complete redraws, identical frames idle · surface %zu, backdrop %zu bytes\n",
         comparisons,sizeof(surface),sizeof(background));
}
