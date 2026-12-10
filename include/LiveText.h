#pragma once
#include "HudMotion.h"
#include <string>
#include <vector>
namespace hm {
struct LiveWord { std::string text; uint32_t born; int x=0,row=0; LiveWord(const std::string& v,uint32_t t):text(v),born(t){} };
struct LiveText {
  std::vector<LiveWord> tokens;
  std::string source;
  float scroll=0;
  uint32_t firstAt=0,lastAt=0;
  void reset(){tokens.clear();source.clear();scroll=0;firstAt=lastAt=0;}
  void update(const std::string& next,uint32_t now){
    if(next==source)return;
    if(source.empty())firstAt=now;
    source=next;
    std::vector<LiveWord> words;
    size_t i=0;
    while(i<next.size()){
      if(next[i]=='\n'){words.push_back({"\n",now});++i;continue;}
      if(next[i]==' '||next[i]=='\t'||next[i]=='\r'){++i;continue;}
      size_t e=i;
      while(e<next.size()&&next[e]!=' '&&next[e]!='\n'&&next[e]!='\t'&&next[e]!='\r')++e;
      // Split very long words at UTF-8 boundaries, never inside a codepoint.
      while(i<e){size_t end=std::min(e,i+24);while(end<e&&(uint8_t(next[end])&0xc0)==0x80)--end;
        if(end<=i)end=e;
        words.push_back({next.substr(i,end-i),now});i=end;}
    }
    size_t j=0;
    for(;j<words.size()&&j<tokens.size();++j){
      if(words[j].text==tokens[j].text)words[j].born=tokens[j].born;
      else if(words[j].text.compare(0,tokens[j].text.size(),tokens[j].text)==0)words[j].born=tokens[j].born;
      else break;
    }
    tokens.swap(words);
  }
  template<class Measure>void layout(int width,Measure measure){
    int x=0,row=0;const int space=measure(" ");
    for(auto& t:tokens){
      if(t.text=="\n"){t.x=width;t.row=row++;x=0;continue;}
      int w=measure(t.text);
      if(x&&x+w>width){x=0;++row;}
      t.x=x;t.row=row;x+=w+space;
    }
  }
  void advance(uint32_t now,int rows){
    const float target=tokens.empty()?0.f:14.f*std::max(0,tokens.back().row-rows+1);
    const float f=lastAt?std::min(1.f,float(now-lastAt)/110.f):1.f;
    scroll=mix(scroll,target,f);lastAt=now;
  }
};
}
