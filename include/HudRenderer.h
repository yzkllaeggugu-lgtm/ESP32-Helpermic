#pragma once
#include <M5Unified.h>
#include "HudMotion.h"

namespace hm {
constexpr uint16_t Background=0x0021, Panel=0x10E5, Blue=0x75DF, Muted=0x84F5, Green=0x87B7;
inline uint16_t fade(uint16_t color,float a,uint16_t bg=Background) { return blend(bg,color,a); }
inline void text(M5Canvas& c,const char* s,int x,int y,uint16_t color,bool center=false) {
  c.setFont(&fonts::Font0);c.setTextSize(1);c.setTextColor(color);
  if(center)x-=c.textWidth(s)/2;
  c.setCursor(x,y);c.print(s);
}
inline void arc(M5Canvas& c,int x,int y,int r,float a,float length,uint16_t color,int width=1) {
  const int n=std::max(6,int(r*length/3));
  int px=x+int(std::cos(a)*r),py=y+int(std::sin(a)*r);
  for(int i=1;i<=n;++i) {
    const float b=a+length*i/n;
    const int nx=x+int(std::cos(b)*r),ny=y+int(std::sin(b)*r);
    c.drawLine(px,py,nx,ny,color);
    if(width>1)c.fillCircle(nx,ny,width/2,color);
    px=nx;py=ny;
  }
}
inline void glow(M5Canvas& c,int x,int y,int radius,float opacity) {
  for(int r=radius;r>0;r-=5)c.fillCircle(x,y,r,fade(rgb(12,48,76),opacity*(1.f-float(r)/radius)*.85f+.025f));
}
inline void logo(M5Canvas& c,int x,int y,float scale,float alpha,float time) {
  if(alpha<.01f)return;
  const int r=std::max(1,int(28*scale));
  glow(c,x,y,int(39*scale),alpha);
  c.drawCircle(x,y,r,fade(rgb(35,75,102),alpha));
  arc(c,x,y,r,time*.7f,1.6f,fade(Blue,alpha),2);
  const int heights[]={9,19,32,43,29,17,8};
  for(int i=0;i<7;++i) {
    int h=std::max(2,int(heights[i]*scale*(.94f+.06f*std::sin(time*4+i))));
    int w=std::max(2,int(4*scale));
    c.fillRoundRect(x+int((-21+i*6.4f)*scale),y-h/2,w,h,1,fade(i==3?rgb(217,249,255):rgb(88,202,255),alpha));
  }
}
inline void frame(M5Canvas& c,const char* version,bool connected,int battery) {
  c.fillSprite(Background);
  text(c,"HELPERMIC",9,6,rgb(185,209,228));text(c,version,74,6,rgb(86,112,131));
  text(c,connected?"BT OK":"BT --",143,6,connected?Green:Muted);
  c.drawRoundRect(191,6,17,8,1,Muted);c.fillRect(208,8,2,4,Muted);
  const int w=std::max(0,std::min(13,battery*13/100));if(w)c.fillRect(193,8,w,4,Green);
  char pct[8];snprintf(pct,sizeof(pct),"%d%%",battery);text(c,pct,215,6,Muted);
  c.drawFastHLine(8,20,224,fade(Muted,.32f));c.drawFastHLine(8,116,224,fade(Muted,.32f));
}
inline void boot(M5Canvas& c,const char* version,uint32_t ms,bool audio,bool network,bool connected,int battery) {
  const float t=ms/1000.f;
  const float assembly=ease((t-.15f)/1.05f),brand=ease((t-.8f)/.55f);
  const float diagnostics=ease((t-1.6f)/.5f),home=ease((t-3.1f)/.7f);
  c.fillSprite(Background);
  if(home>.99f) {frame(c,version,connected,battery);return;}
  const float intro=1-home;
  glow(c,120,58,50,.5f*intro);
  for(int i=0;i<54;++i) {
    const float a=i*2.399963f,r=35+(i*17)%90;
    const int x=int(mix(120+std::cos(a)*r*1.35f,120+std::cos(a)*28,assembly)+std::sin(a+t*.7f)*3*(1-assembly));
    const int y=int(mix(57+std::sin(a)*r*.7f,57+std::sin(a)*28,assembly));
    const float v=ease(t/.4f)*(1-ease((t-.85f)/.55f))*(.4f+.6f*std::fabs(std::sin(t*5+i)))*intro;
    if(v>.03f)c.fillCircle(x,y,1+i%2,fade(Blue,v));
  }
  logo(c,int(120-83*diagnostics),int(57+9*diagnostics),1-.28f*diagnostics,assembly*intro,t);
  c.setFont(&fonts::Font0);c.setTextSize(diagnostics<.5f?2:1);c.setTextColor(fade(rgb(227,245,255),brand*intro));
  c.setCursor(int(120+27*diagnostics)-c.textWidth("HELPERMIC")/2,int(87-60*diagnostics));c.print("HELPERMIC");
  char label[32];snprintf(label,sizeof(label),"SYSTEM / %s",version);
  text(c,label,int(120+27*diagnostics),int(108-65*diagnostics),fade(Muted,brand*intro),true);
  const char* labels[]={"Display initialized",audio?"Audio buffer ready":"Audio memory error",network?"Bluetooth initialized":"Bluetooth starting"};
  const bool ready[]={true,audio,network};
  for(int i=0;i<3;++i) {
    const float q=ease((t-1.9f-i*.28f)/.3f)*diagnostics*intro;
    if(q>.01f){c.fillCircle(81,64+i*13,2,fade(ready[i]?Green:rgb(255,172,90),q));text(c,labels[i],89,60+i*13,fade(Muted,q));}
  }
  c.fillRoundRect(12,120,216,3,1,fade(Muted,.2f*intro));
  // This is a timed intro, not a fictional network progress indicator.
  c.fillRoundRect(12,120,std::max(1,int(216*ease((t-1.65f)/1.45f))),3,1,fade(Blue,intro));
  if(home>.01f) {
    // The persistent logo travels to the home position as the diagnostics fade.
    logo(c,int(mix(37,120,home)),int(mix(66,64,home)),mix(.72f,.85f,home),home,t);
    text(c,"HELPERMIC",9,6,fade(Muted,home));
    text(c,connected?"BT OK":"BT --",143,6,fade(connected?Green:Muted,home));
    text(c,connected?"READY TO RECORD":"WAITING FOR PHONE",120,98,fade(Blue,home),true);
  }
}
inline void busy(M5Canvas& c,const Motion& motion,uint32_t now,const char* title,const char* detail) {
  const float t=(now%600000u)/1000.f;
  float w[Stages];motion.sample(now,w);
  glow(c,120,71,40,.75f);
  const float send=w[Send],wave=w[Wave],think=w[Think];
  if(send>.01f) {
    const uint16_t edge=fade(rgb(77,184,239),send),body=fade(rgb(20,45,62),send),ink=fade(Blue,send);
    c.fillRoundRect(24,52,29,38,5,body);c.drawRoundRect(24,52,29,38,5,edge);
    c.drawRoundRect(29,57,19,13,2,edge);c.drawLine(33,63,36,61,ink);c.drawLine(36,61,39,65,ink);c.drawLine(39,65,42,60,ink);c.drawLine(42,60,45,63,ink);c.drawCircle(38,80,4,edge);
    c.fillRoundRect(184,46,29,50,5,body);c.drawRoundRect(184,46,29,50,5,edge);
    c.fillRoundRect(188,52,21,34,2,Background);
    c.drawLine(194,67,198,71,fade(Green,send));c.drawLine(198,71,205,63,fade(Green,send));
    c.drawFastHLine(193,91,11,edge);
    for(int x=62;x<178;x+=6)c.drawFastHLine(x,71,2,fade(Muted,send*.4f));
  }
  if(wave>.01f) {
    c.drawFastHLine(17,70,206,fade(Muted,.36f*wave));
    const int x=21+int(std::fmod(t*65,190.f));c.drawFastVLine(x,43,54,fade(Blue,.6f*wave));
  }
  if(think>.01f) {
    c.drawCircle(120,71,26,fade(Muted,.45f*think));c.drawCircle(120,71,18,fade(Muted,.33f*think));
    arc(c,120,71,28,t*2.7f,1.6f,fade(Blue,think),2);
    arc(c,120,71,19,-t*3.f,1.8f,fade(rgb(57,139,239),think),2);
    const int r=7+int(2*std::sin(t*5));
    c.fillCircle(120,71,r,fade(rgb(35,87,126),think));c.drawCircle(120,71,r,fade(Blue,think));c.fillCircle(120,71,3,fade(rgb(155,239,255),think));
    for(int i=0;i<3;++i)c.fillCircle(113+i*7,107,1,fade(Blue,think*(.25f+.7f*std::fabs(std::sin(t*3+i)))));
  }
  for(int i=0;i<Particles;++i) {
    auto p=morph(i,w,t);if(p.alpha<.03f)continue;
    const int x=int(p.x),y=int(p.y),a=std::max(1,int(p.w)),b=std::max(1,int(p.h));
    c.fillRoundRect(x-a-1,y-b-1,2*a+2,2*b+2,1,fade(Blue,p.alpha*.18f));
    c.fillRoundRect(x-a,y-b,2*a,2*b,1,fade(rgb(115,219,255),p.alpha));
  }
  // Fade the actual state label in, not a timed or simulated status.
  const float a=motion.moving(now)?.45f+.55f*ease(elapsed(now,motion.since,Motion::duration)):1;
  text(c,title,120,29,fade(Blue,a),true);text(c,detail,120,103,fade(Muted,a),true);
  text(c,"Hold B: cancel + setup",10,121,Muted);
}
}
