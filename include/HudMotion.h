#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace hm {
enum Stage { Send, Wave, Think, Answer, Idle, Stages };
inline float clamp(float x) { return std::max(0.f,std::min(1.f,x)); }
inline float ease(float x) { x=clamp(x); return x*x*(3-2*x); }
inline float mix(float a,float b,float t) { return a+(b-a)*t; }
inline float elapsed(uint32_t now,uint32_t start,uint32_t span) { return clamp(float(now-start)/span); }
inline uint16_t rgb(int r,int g,int b) { return uint16_t((r>>3)<<11 | (g>>2)<<5 | (b>>3)); }
inline uint16_t blend(uint16_t a,uint16_t b,float t) {
  t=clamp(t);
  return uint16_t(int(mix(a>>11,b>>11,t))<<11 |
      int(mix((a>>5)&63,(b>>5)&63,t))<<5 | int(mix(a&31,b&31,t)));
}
struct Tween {
  float start=0, target=0;
  uint32_t since=0, duration=480;
  float at(uint32_t now) const { return mix(start,target,ease(elapsed(now,since,duration))); }
  void set(float value,uint32_t now,uint32_t ms) {
    if(target==value) return;
    start=at(now); target=value; since=now; duration=ms?ms:1;
  }
  bool moving(uint32_t now) const { return start!=target && now-since<duration; }
};
struct Motion {
  float from[Stages]={0,0,0,0,1};
  Stage target=Idle;
  uint32_t since=0;
  static constexpr uint32_t duration=750;
  void sample(uint32_t now,float (&out)[Stages]) const {
    const float t=ease(elapsed(now,since,duration));
    for(int i=0;i<Stages;++i)out[i]=from[i]*(1-t)+(i==target?t:0.f);
  }
  void set(Stage s,uint32_t now) {
    if(s==target)return;
    float w[Stages];sample(now,w);
    for(int i=0;i<Stages;++i)from[i]=w[i];
    target=s;since=now;
  }
  void snap(Stage s,uint32_t now) {
    for(int i=0;i<Stages;++i)from[i]=i==s?1.f:0.f;
    target=s;since=now-duration;
  }
  bool moving(uint32_t now) const { return now-since<duration; }
};
struct Particle { float x,y,w,h,alpha; };
constexpr int Particles=32;
inline Particle particle(int i,Stage s,float t) {
  const float pi=3.14159265359f,u=float(i)/(Particles-1),phase=t*2.4f+i*.45f;
  switch(s) {
    case Send: {
      const float f=std::fmod(u+t*.75f,1.f);
      return {61+116*f,70+std::sin(phase)*5,1.3f,2.4f,std::sin(pi*f)*.95f};
    }
    case Wave: {
      const float h=5+39*std::pow(std::max(0.f,std::sin(pi*u)),1.2f)*(.25f+.75f*std::fabs(std::sin(phase)));
      return {22+196*u,70,1.4f,h/2,.95f};
    }
    case Think: {
      const float a=t*1.6f+i*2*pi/Particles,r=24+5*std::sin(i*1.7f+t*2);
      return {120+std::cos(a)*r,71+std::sin(a)*r,1.4f,1.4f,.75f+.25f*std::sin(a)};
    }
    case Answer: return {13+214*u,43,1,1,.10f};
    default: {
      const float h=6+20*std::max(0.f,std::sin(pi*u))*(.5f+.5f*std::fabs(std::sin(phase)));
      return {94+52*u,70,1,h*.35f,.2f};
    }
  }
}
inline Particle morph(int i,const float (&weights)[Stages],float time) {
  Particle p{0,0,0,0,0};
  for(int s=0;s<Stages;++s) {
    if(weights[s]<.0001f)continue;
    const auto q=particle(i,Stage(s),time);
    p.x+=q.x*weights[s];p.y+=q.y*weights[s];p.w+=q.w*weights[s];p.h+=q.h*weights[s];p.alpha+=q.alpha*weights[s];
  }
  return p;
}
enum class PowerMode { Active, Dim, Off };
inline PowerMode powerMode(uint32_t idle,bool active,bool autoBlank) {
  if(active)return PowerMode::Active;
  if(autoBlank && idle>=60000)return PowerMode::Off;
  return idle>=20000?PowerMode::Dim:PowerMode::Active;
}
inline uint32_t inboxInterval(uint32_t idle,bool screenOff) { return screenOff?15000u:idle>=20000?8000u:2000u; }
inline uint32_t healthInterval(uint32_t idle,bool screenOff) { return screenOff?60000u:idle>=20000?30000u:10000u; }
enum class Poll { None, Health, Inbox, Ack };
inline Poll backgroundPoll(uint32_t healthAge,uint32_t inboxAge,uint32_t idle,bool dark,bool menu,bool ack,bool pendingInbox) {
  // Health reaches the phone at least every 30 s in menus, 60 s otherwise.
  const uint32_t healthDue=menu?std::min(30000u,healthInterval(idle,dark)):healthInterval(idle,dark);
  if(healthAge>=healthDue)return Poll::Health;
  if(ack&&inboxAge>=2000)return Poll::Ack;
  if(!menu&&!ack&&!pendingInbox&&inboxAge>=inboxInterval(idle,dark))return Poll::Inbox;
  return Poll::None;
}
}
