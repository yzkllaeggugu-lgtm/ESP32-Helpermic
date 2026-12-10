#include "LiveText.h"
#include <cassert>
int main(){
 hm::LiveText t;t.update("hello",100);t.update("hello world",200);
 assert(t.tokens.size()==2&&t.tokens[0].born==100&&t.tokens[1].born==200);
 t.update("hello word",300);assert(t.tokens[0].born==100&&t.tokens[1].born==300);
 t.layout(30,[](const std::string& s){return int(s.size()*6);});
 assert(t.tokens[1].row==1);
 t.advance(400,1);assert(t.scroll==14);
 t.reset();assert(t.tokens.empty());
}
