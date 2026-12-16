#pragma once

// Only update on a change of minute. Build the short moving field once
// per frame and bin the RGB565 spans by display line for both DMA workers.
class MinuteDust {
  struct Dot {uint16_t x,color,next;};
  struct Field {uint16_t rows[HALO_H];Dot dots[75*64*2];};
  Field *field=nullptr;
  uint16_t before[5]={},after[5]={};
  uint32_t started=0,stamp=0;
  bool known=false,active=false;
public:
  void update(const uint16_t *digits,uint32_t ms,bool enabled) {
    if (!known || memcmp(after,digits,sizeof(after))) {
      memcpy(before,after,sizeof(before));
      memcpy(after,digits,sizeof(after));
      started=ms;
      active=enabled && known;
      known=true;
      stamp=UINT32_MAX;
    }
    if (!active) return;
    if (!enabled || ms-started>=1600) {
      active=false;
      halo_damage_f(16,123,450,304);
      return;
    }
    if (stamp==(ms-started)/50) return;
    stamp=(ms-started)/50;
    if (!field) {
      auto *ptr=ps_malloc(sizeof(Field));
      if (!ptr) {active=false;return;}
      field=new (ptr) Field{};
    }
    memset(field->rows,0xff,sizeof(field->rows));
    int n=0;
    const bool incoming=stamp>=14;
    const auto *mask=incoming?after:before;
    const float sweep=incoming?(32-stamp)/18.f:stamp/14.f;
    const float amount=sweep*sweep*(3.f-2*sweep);
    const float sine=sinf(amount*2.35f),cosine=cosf(amount*2.35f);
    uint32_t seed=0x5c71fc41u;
    auto random=[&](){seed=seed*1664525u+1013904223u;return (int(seed>>16)-32768)/32768.f;};
    for (int i=0;i<5;i++) {
      const auto primary=i>2 ? tint() : i==2 ? 0xFFB36C : TEXT;
      const uint16_t palette[]={halo_565(primary),halo_565(halo_dim(primary,188)),halo_565(halo_dim(primary,106))};
      for(int j=0;j<5;j++)for(int k=0;k<3;k++){
        if (!(mask[i] & (1u<<(14-j*3-k)))) continue;
        const float cx=(i-2)*80+(k-1)*21,cy=(j-2)*24;
        for(int p=0;p<64;p++){
          float dx=(p%8-3.5f)*2,dy=(p/8-3.5f)*2;
          if (dx*dx+dy*dy>77) continue;
          const float r=random(),w=random();
          float x0=cx+dx,y0=cy+dy;
          float tx=179*(r*cosine-w*sine),ty=69*(w*cosine+r*sine);
          float weight=amount*(.6f+.4f*fabsf(w));
          int x=int(CX+x0+(tx-x0)*weight);
          int y=int(215+y0+(ty-y0)*weight);
          if(x<22||x>442||y<128||y>289) continue;
          auto color=palette[amount<.2f || p%7<3 ? 0 : p%7<6 ? 1:2];
          for (int line=y;line<=y+1;line++) {
            field->dots[n]={uint16_t(x),color,field->rows[line]};
            field->rows[line]=n++;
          }
        }
      }
    }
    halo_damage_f(16,123,450,304);
  }
  bool draw() const {
    if (!active || !field) return false;
    const int top=max(128,hb.y),bottom=min(291,hb.y+hb.rows);
    for (int y=top;y<bottom;y++) {
      auto *row=halo_row(y);
      for (uint16_t i=field->rows[y];i!=UINT16_MAX;) {
        const auto &p=field->dots[i];
        if (p.x>=hb.x0 && p.x<=hb.x1) row[p.x]=p.color;
        if (p.x+1>=hb.x0 && p.x+1<=hb.x1) row[p.x+1]=p.color;
        i=p.next;
      }
    }
    return true;
  }
};
static MinuteDust minuteDust;
