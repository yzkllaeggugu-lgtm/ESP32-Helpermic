#include "HudMotion.h"
#include <cassert>
#include <cmath>
int main() {
  hm::Motion m;float a[hm::Stages],b[hm::Stages];
  m.snap(hm::Send,1000);m.set(hm::Wave,1100);
  m.sample(1475,a);assert(std::fabs(a[hm::Send]-.5f)<.001f);
  m.set(hm::Think,1475);m.sample(1475,b);
  for(int i=0;i<hm::Stages;++i)assert(std::fabs(a[i]-b[i])<.001f);
  m.sample(2225,b);assert(b[hm::Think]==1);
  for(int i=0;i<hm::Particles;++i){auto p=hm::morph(i,b,1);assert(std::isfinite(p.x)&&std::isfinite(p.y));}
  hm::Tween t;t.set(1,100,480);float v=t.at(340);t.set(0,340,480);assert(t.at(340)==v);assert(t.at(820)==0);
  assert(hm::powerMode(60000,false,true)==hm::PowerMode::Off);
  assert(hm::powerMode(60000,true,true)==hm::PowerMode::Active);
  assert(hm::powerMode(60000,false,false)==hm::PowerMode::Dim);
  assert(hm::inboxInterval(60000,true)>hm::inboxInterval(0,false));
  m.snap(hm::Send,0xffffff00u);m.set(hm::Wave,0xffffff00u);m.sample(0x000001eeu,b);
  assert(b[hm::Wave]==1);
  assert(hm::backgroundPoll(30000,60000,60000,true,true,false,false)==hm::Poll::Health);
  assert(hm::backgroundPoll(1000,60000,60000,true,true,false,false)==hm::Poll::None);
  assert(hm::backgroundPoll(1000,60000,60000,true,false,false,false)==hm::Poll::Inbox);
  assert(hm::backgroundPoll(1000,2000,60000,true,true,true,false)==hm::Poll::Ack);
  assert(hm::backgroundPoll(1000,60000,60000,true,false,false,true)==hm::Poll::None);
}
