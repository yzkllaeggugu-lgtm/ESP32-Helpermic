#pragma once
// Bounded 2-D mathematical typesetting, independent of Arduino and display.
#include <algorithm>
#include <string>
#include <vector>
#include <utility>
#include <cstddef>
namespace stickmath {
using Measure=int(*)(const std::string&,int);
struct Op {bool line;int x,y,x2,y2,size;std::string text;};
struct Box {int w=0,above=0,below=0;bool ok=true;std::vector<Op> ops;};
inline bool starts(const std::string&s,size_t p,const char*t){return p<=s.size()&&s.compare(p,std::char_traits<char>::length(t),t)==0;}
inline bool letter(char c){return(c>='a'&&c<='z')||(c>='A'&&c<='Z');}
inline bool digit(char c){return c>='0'&&c<='9';}
// Only use real bitmap font sizes, never fractional downscaling.
constexpr int DISPLAY_SIZE=16, MIN_GLYPH_SIZE=12;
inline int small(int){return MIN_GLYPH_SIZE;}
inline int fractionSize(int){return MIN_GLYPH_SIZE;}
inline void stroke(Box& b,int x,int y,int x2,int y2){if(b.ops.size()>=256){b.ok=false;return;}b.ops.push_back({true,x,y,x2,y2,0,{}});}
inline void put(Box& b,const Box&a,int x,int y){
    b.w=std::max(b.w,x+a.w);b.above=std::max(b.above,a.above-y);b.below=std::max(b.below,a.below+y);
    if(!a.ok||b.ops.size()+a.ops.size()>256){b.ok=false;return;}
    for(auto op:a.ops){op.x+=x;op.y+=y;if(op.line){op.x2+=x;op.y2+=y;}b.ops.push_back(std::move(op));}
}
inline Box glyph(const std::string&t,int n,Measure m){Box b;if(t.empty())return b;b.w=std::max(1,m(t,n))+1;b.above=n-2;b.below=2;b.ops.push_back({false,0,-b.above,0,0,n,t});return b;}
inline Box fraction(const Box&a,const Box&b){Box r;r.w=std::max(a.w,b.w)+6;put(r,a,(r.w-a.w)/2,-5-a.below);put(r,b,(r.w-b.w)/2,2+b.above);stroke(r,0,-2,r.w-1,-2);return r;}
inline Box scripts(const Box&b,const Box&sup,const Box&sub){Box r=b;if(sup.w)put(r,sup,b.w+1,-std::max(4,b.above/2));if(sub.w)put(r,sub,b.w+1,b.below+std::max(2,sub.above/3));if(!sup.ok||!sub.ok)r.ok=false;return r;}
inline Box radical(const Box&body,const Box&index,int n){Box r;int lead=std::max(n/2+3,index.w+3),top=-body.above-2,bottom=std::max(1,body.below-1);put(r,body,lead+1,0);if(index.w)put(r,index,0,top+index.above-2);r.above=std::max(r.above,-top);r.w=std::max(r.w,lead+body.w+2);stroke(r,0,-1,2,-1);stroke(r,2,-1,4,bottom);stroke(r,4,bottom,lead,top);stroke(r,lead,top,r.w-1,top);if(!index.ok)r.ok=false;return r;}
inline Box arrow(int kind,int n,const Box&over=Box(),const Box&under=Box(),bool wide=false){
    Box r;r.w=std::max(wide?26:n+6,std::max(over.w,under.w)+6);r.above=n-2;r.below=3;
    auto horizontal=[&](int y,bool l,bool rr,bool half){stroke(r,1,y,r.w-2,y);if(rr){stroke(r,r.w-2,y,r.w-6,y-3);if(!half)stroke(r,r.w-2,y,r.w-6,y+3);}if(l){stroke(r,1,y,5,y+3);if(!half)stroke(r,1,y,5,y-3);}};
    if(kind==3){horizontal(-6,false,true,true);horizontal(0,true,false,true);}
    else if(kind==4){horizontal(-5,false,false,false);horizontal(-1,false,false,false);stroke(r,r.w-2,-3,r.w-7,-7);stroke(r,r.w-2,-3,r.w-7,1);}
    else if(kind==5||kind==6){r.w=n;int x=n/2,a=-n+2,b=1;stroke(r,x,a,x,b);int tip=kind==5?a:b,tail=kind==5?tip+4:tip-4;stroke(r,x,tip,x-3,tail);stroke(r,x,tip,x+3,tail);}
    else horizontal(-std::max(3,n/2-2),kind==1||kind==2,kind==0||kind==2,false);
    if(over.w)put(r,over,(r.w-over.w)/2,-8-over.below);
    if(under.w)put(r,under,(r.w-under.w)/2,3+under.above);
    if(!over.ok||!under.ok)r.ok=false;return r;
}
inline bool groupEnd(const std::string&s,size_t p,size_t&end){
    if(p>=s.size()||s[p]!='{')return false;int depth=1;
    for(size_t i=p+1;i<s.size();++i){if(s[i]=='\\'&&i+1<s.size()&&(s[i+1]=='{'||s[i+1]=='}')){++i;continue;}if(s[i]=='{')++depth;else if(s[i]=='}'&&--depth==0){end=i;return true;}}
    return false;
}
inline std::string chemistry(const std::string&s){
    std::string out;
    for(size_t i=0;i<s.size();){
        char c=s[i];
        if(starts(s,i,"<=>")||starts(s,i,"<->")||starts(s,i,"->")||starts(s,i,"<-")){
            bool eq=starts(s,i,"<=>"),both=starts(s,i,"<->"),left=starts(s,i,"<-")&&!both;
            std::string cmd=eq?"\\rightleftharpoons":both?"\\leftrightarrow":left?"\\leftarrow":"\\rightarrow";
            i+=eq||both?3:2;
            if(i<s.size()&&s[i]=='['){size_t e=s.find(']',i+1);if(e!=std::string::npos){out+="\\overset{"+s.substr(i+1,e-i-1)+"}{"+cmd+"}";i=e+1;continue;}}
            out+=cmd+" ";
        }else if(c=='\\'){size_t j=i+1;while(j<s.size()&&letter(s[j]))++j;if(j==i+1&&j<s.size())++j;out+=s.substr(i,j-i);i=j;}
        else if((c=='v'||c=='^')&&i>0&&s[i-1]==' '&&(i+1==s.size()||s[i+1]==' ')){out+=c=='v'?"\\downarrow ":"\\uparrow ";++i;}
        else if(c=='^'&&i+1<s.size()){
            size_t e;if(s[i+1]=='{'&&groupEnd(s,i+1,e)){out+=s.substr(i,e-i+1);i=e+1;continue;}
            size_t j=i+1;while(j<s.size()&&digit(s[j]))++j;if(j<s.size()&&(s[j]=='+'||s[j]=='-'))++j;
            if(j>i+1){out+="^{"+s.substr(i+1,j-i-1)+"}";i=j;}else{out+=c;++i;}
        }else if(digit(c)){size_t j=i+1;while(j<s.size()&&digit(s[j]))++j;bool idx=i>0&&(letter(s[i-1])||s[i-1]==')'||s[i-1]==']');out+=idx?"_{"+s.substr(i,j-i)+"}":s.substr(i,j-i);i=j;}
        else{out+=c;++i;}
    }return out;
}
inline std::string expandChem(const std::string&s){std::string out;for(size_t i=0;i<s.size();){size_t e;if(starts(s,i,"\\ce{")&&groupEnd(s,i+3,e)){out+=chemistry(s.substr(i+4,e-i-4));i=e+1;}else out+=s[i++];}return out;}
class Parser{
    const std::string&s;Measure measure;
    void spaces(){while(pos<s.size()&&(s[pos]==' '||s[pos]=='\t'||s[pos]=='\n'||s[pos]=='\r'))++pos;}
    Box literal(int n){unsigned char c=s[pos];size_t k=std::min(size_t(c<128?1:c<224?2:c<240?3:4),s.size()-pos);Box b=glyph(s.substr(pos,k),n,measure);pos+=k;return b;}
    Box argument(int n,int depth){
        spaces();if(pos>=s.size()){Box b;b.ok=false;return b;}
        if(s[pos]=='{'){++pos;Box b=sequence(n,depth+1,'}');if(pos<s.size()&&s[pos]=='}')++pos;else b.ok=false;return b;}
        return atom(n,depth+1);
    }
    Box optional(int n,int depth){spaces();if(pos>=s.size()||s[pos]!='[')return {}; ++pos;Box b=sequence(n,depth+1,']');if(pos<s.size()&&s[pos]==']')++pos;else b.ok=false;return b;}
    Box command(const std::string&k,int n,int d){
        if(k=="frac"||k=="dfrac"||k=="tfrac"||k=="cfrac"){Box a=argument(fractionSize(n),d),b=argument(fractionSize(n),d);return fraction(a,b);}
        if(k=="sqrt"){Box idx=optional(small(n),d),b=argument(n,d);return radical(b,idx,n);}
        if(k=="text"||k=="mathrm"||k=="mathbf"||k=="mathit"||k=="mathsf"||k=="mathtt"||k=="operatorname"||k=="mbox"||k=="mathbb"||k=="mathcal"||k=="boldsymbol")return argument(n,d);
        if(k=="left"||k=="right"||k=="middle"||k=="big"||k=="Big"||k=="bigl"||k=="bigr"||k=="Bigl"||k=="Bigr"){spaces();if(pos<s.size()&&s[pos]=='.'){++pos;return {};}return argument(n,d);}
        if(k=="overline"||k=="bar"||k=="underline"||k=="vec"||k=="hat"||k=="widehat"||k=="overrightarrow"||k=="boxed"){
            Box b=argument(n,d);int w=std::max(0,b.w-1),y=-b.above-2;
            if(k=="underline"){stroke(b,0,b.below+1,w,b.below+1);b.below+=2;}
            else if(k=="hat"||k=="widehat"){stroke(b,0,y+2,w/2,y-2);stroke(b,w/2,y-2,w,y+2);b.above+=4;}
            else if(k=="boxed"){Box r;put(r,b,2,0);r.w+=2;r.above+=2;r.below+=2;stroke(r,0,-r.above,r.w-1,-r.above);stroke(r,0,r.below,r.w-1,r.below);stroke(r,0,-r.above,0,r.below);stroke(r,r.w-1,-r.above,r.w-1,r.below);return r;}
            else {stroke(b,0,y,w,y);if(k=="vec"||k=="overrightarrow"){stroke(b,w,y,std::max(0,w-4),y-3);b.above+=5;}else b.above+=2;}return b;
        }
        if(k=="overset"||k=="stackrel"||k=="underset"){Box a=argument(small(n),d),b=argument(n,d),r;int w=std::max(a.w,b.w);put(r,b,(w-b.w)/2,0);put(r,a,(w-a.w)/2,k=="underset"?b.below+2+a.above:-b.above-2-a.below);return r;}
        if(k=="xrightarrow"||k=="xleftarrow"||k=="xleftrightarrow"||k=="xrightleftharpoons"){Box under=optional(small(n),d),over=argument(small(n),d);return arrow(k=="xleftarrow"?1:k=="xleftrightarrow"?2:k=="xrightleftharpoons"?3:0,n,over,under,true);}
        if(k=="to"||k=="rightarrow"||k=="longrightarrow"||k=="mapsto"||k=="longmapsto")return arrow(0,n,{}, {},k.find("long")==0);
        if(k=="leftarrow"||k=="longleftarrow"||k=="gets")return arrow(1,n,{}, {},k.find("long")==0);
        if(k=="leftrightarrow"||k=="longleftrightarrow"||k=="Leftrightarrow")return arrow(2,n,{}, {},k.find("long")==0);
        if(k=="rightleftharpoons"||k=="leftrightharpoons"||k=="rightleftarrows")return arrow(3,n);
        if(k=="Rightarrow"||k=="Longrightarrow"||k=="implies")return arrow(4,n,{}, {},true);
        if(k=="uparrow"||k=="downarrow")return arrow(k=="uparrow"?5:6,MIN_GLYPH_SIZE);
        if(k=="angle"||k=="measuredangle"||k=="perp"||k=="parallel"||k=="circ"||k=="degree"||k=="triangle"){
            Box b;b.w=n-1;b.above=n-2;b.below=2;int h=n-3,w=b.w-1;
            if(k=="circ"||k=="degree"){int r=std::max(5,n/2);b.w=r+1;b.above=r;b.below=1;stroke(b,2,-r,r-2,-r);stroke(b,0,-r+2,0,-2);stroke(b,r,-r+2,r,-2);stroke(b,2,0,r-2,0);stroke(b,0,-r+2,2,-r);stroke(b,r-2,-r,r,-r+2);stroke(b,0,-2,2,0);stroke(b,r,-2,r-2,0);}
            else if(k=="perp"){stroke(b,0,0,w,0);stroke(b,w/2,-h,w/2,0);}
            else if(k=="parallel"){stroke(b,2,-h,2,1);stroke(b,w-2,-h,w-2,1);}
            else if(k=="triangle"){stroke(b,0,0,w,0);stroke(b,0,0,w/2,-h);stroke(b,w/2,-h,w,0);}
            else{stroke(b,0,0,w,0);stroke(b,0,0,w,-h);}return b;
        }
        if(k=="quad"||k=="qquad"||k==","||k==";"||k==":"||k==" "||k=="!"||k=="\\"){Box b;b.w=k=="qquad"?n*2:k=="quad"?n:k=="!"?0:std::max(2,n/4);return b;}
        if(k=="limits"||k=="nolimits")return {};
        static const char* table[][2]={
            {"times","×"},{"cdot","·"},{"div","÷"},{"pm","±"},{"mp","∓"},{"neq","≠"},{"ne","≠"},{"leq","≤"},{"le","≤"},{"geq","≥"},{"ge","≥"},{"approx","≈"},{"sim","∼"},{"simeq","≃"},{"equiv","≡"},{"cong","≅"},
            {"infty","∞"},{"alpha","α"},{"beta","β"},{"gamma","γ"},{"delta","δ"},{"epsilon","ε"},{"varepsilon","ε"},{"zeta","ζ"},{"eta","η"},{"theta","θ"},{"vartheta","ϑ"},{"iota","ι"},{"kappa","κ"},{"lambda","λ"},{"mu","μ"},{"nu","ν"},{"xi","ξ"},{"pi","π"},{"rho","ρ"},{"sigma","σ"},{"tau","τ"},{"upsilon","υ"},{"phi","φ"},{"varphi","φ"},{"chi","χ"},{"psi","ψ"},{"omega","ω"},
            {"Gamma","Γ"},{"Delta","Δ"},{"Theta","Θ"},{"Lambda","Λ"},{"Xi","Ξ"},{"Pi","Π"},{"Sigma","Σ"},{"Phi","Φ"},{"Psi","Ψ"},{"Omega","Ω"},{"sum","∑"},{"prod","∏"},{"int","∫"},{"iint","∫∫"},{"oint","∮"},{"partial","∂"},{"nabla","∇"},
            {"in","∈"},{"notin","∉"},{"subset","⊂"},{"subseteq","⊆"},{"supset","⊃"},{"supseteq","⊇"},{"cup","∪"},{"cap","∩"},{"forall","∀"},{"exists","∃"},{"emptyset","∅"},{"neg","¬"},{"land","∧"},{"lor","∨"},{"ldots","…"},{"cdots","⋯"},{"dots","…"},{"langle","⟨"},{"rangle","⟩"},
            {"sin","sin"},{"cos","cos"},{"tan","tan"},{"tg","tg"},{"cot","cot"},{"ctg","ctg"},{"arcsin","arcsin"},{"arccos","arccos"},{"arctan","arctan"},{"log","log"},{"ln","ln"},{"lim","lim"},{"max","max"},{"min","min"},{"exp","exp"},{"det","det"},{"gcd","gcd"},
            {"%","%"},{"#","#"},{"$","$"},{"_","_"},{"{","{"},{"}","}"},{"vert","|"},{"mid","|"},{"Vert","‖"}
        };
        for(auto&row:table)if(k==row[0])return glyph(row[1],n,measure);
        return glyph("\\"+k,n,measure);
    }
    Box atom(int n,int d){
        if(pos>=s.size())return {};
        if(d>12){Box b=literal(n);b.ok=false;return b;}
        if(s[pos]=='{')return argument(n,d);
        if(s[pos]=='\\'){++pos;if(pos>=s.size())return glyph("\\",n,measure);size_t start=pos;if(letter(s[pos]))while(pos<s.size()&&letter(s[pos]))++pos;else ++pos;return command(s.substr(start,pos-start),n,d);}
        if(starts(s,pos,"<=>")||starts(s,pos,"<->")){bool eq=starts(s,pos,"<=>");pos+=3;return arrow(eq?3:2,n);}
        if(starts(s,pos,"->")||starts(s,pos,"<-")){bool left=s[pos]=='<';pos+=2;return arrow(left?1:0,n);}
        static const char* direct[][2]={{"→","rightarrow"},{"←","leftarrow"},{"↔","leftrightarrow"},{"⇌","rightleftharpoons"},{"⇒","Rightarrow"},{"↑","uparrow"},{"↓","downarrow"},{"∠","angle"},{"⟂","perp"},{"°","degree"},{"△","triangle"}};
        for(auto&v:direct)if(starts(s,pos,v[0])){pos+=std::char_traits<char>::length(v[0]);return command(v[1],n,d);}
        static const char* uni[][2]={{"⁰","0"},{"¹","1"},{"²","2"},{"³","3"},{"⁴","4"},{"⁵","5"},{"⁶","6"},{"⁷","7"},{"⁸","8"},{"⁹","9"},{"⁺","+"},{"⁻","-"},{"₀","0"},{"₁","1"},{"₂","2"},{"₃","3"},{"₄","4"},{"₅","5"},{"₆","6"},{"₇","7"},{"₈","8"},{"₉","9"},{"₊","+"},{"₋","-"}};
        for(size_t i=0;i<sizeof(uni)/sizeof(uni[0]);++i)if(starts(s,pos,uni[i][0])){pos+=std::char_traits<char>::length(uni[i][0]);Box b=glyph(uni[i][1],small(n),measure),r;put(r,b,0,i<12?-std::max(4,(n-2)/2):5);return r;}
        if(s[pos]==' '||s[pos]=='\t'||s[pos]=='\r'||s[pos]=='\n'){++pos;Box b;b.w=std::max(2,n/4);return b;}
        return literal(n);
    }
public:
    size_t pos=0;
    Parser(const std::string&in,Measure m):s(in),measure(m){}
    Box next(int n,int d=0){
        Box b=atom(n,d),sup,sub;if(d>12)return b;
        // Allow conventional whitespace before scripts, but do not consume
        // ordinary inter-word spaces when there is no script.
        while(pos<s.size()){
            size_t old=pos;spaces();if(pos>=s.size()||(s[pos]!='^'&&s[pos]!='_')){pos=old;break;}
            char mark=s[pos++];Box a=argument(small(n),d+1);
            if(mark=='^'){if(sup.w)put(sup,a,sup.w,0);else sup=std::move(a);}
            else{if(sub.w)put(sub,a,sub.w,0);else sub=std::move(a);}
        }
        Box r=scripts(b,sup,sub);
        // Postfix markers stay attached to their preceding atom when wrapping.
        while(pos<s.size()&&r.w&&r.ok){
            size_t old=pos;
            static const char* indices[]={ "⁰","¹","²","³","⁴","⁵","⁶","⁷","⁸","⁹","⁺","⁻","₀","₁","₂","₃","₄","₅","₆","₇","₈","₉","₊","₋" };
            bool isIndex=false;for(auto u:indices)if(starts(s,pos,u)){isIndex=true;break;}
            if(isIndex){Box a=atom(n,d);put(r,a,r.w,0);continue;}
            spaces();
            bool postfix=starts(s,pos,"↑")||starts(s,pos,"↓");
            for(auto t:{"\\uparrow","\\downarrow"})if(starts(s,pos,t)){
                size_t end=pos+std::char_traits<char>::length(t);
                if(end==s.size()||!letter(s[end]))postfix=true;
            }
            if(!postfix){pos=old;break;}
            Box a=atom(n,d);put(r,a,r.w+2,0);
        }
        return r;
    }
    Box sequence(int n,int d=0,char stop=0){
        Box r;if(d>12){r.ok=false;return r;}
        while(pos<s.size()&&(!stop||s[pos]!=stop)){size_t old=pos;Box b=next(n,d);put(r,b,r.w,0);if(pos<=old||!r.ok){r.ok=false;break;}}return r;
    }
};
inline Box layout(const std::string&s,Measure m,int n=DISPLAY_SIZE){Parser p(s,m);return p.sequence(n);}
inline bool fits(const Box&b,int w,int h){return b.ok&&b.w<=w&&b.above+b.below+4<=h;}
inline Box fit(const std::string&s,Measure m,int w,int h){Box b;for(int n:{DISPLAY_SIZE,MIN_GLYPH_SIZE}){b=layout(s,m,n);if(fits(b,w,h))return b;}b.ok=false;return b;}
struct Row{std::string source;bool math;};
inline std::vector<Row> wrap(const std::string&input,Measure m,int width,int height){
    std::string s=expandChem(input);std::vector<Row> rows;
    if(s.empty())return rows;
    if(s.size()<=256&&fits(fit(s,m,width,height),width,height)){
        rows.push_back({s,true});return rows;
    }
    Parser p(s,m);size_t start=0,preferred=0;int w=0,a=0,b=0;
    auto commit=[&](size_t end){
        if(end>start)rows.push_back({s.substr(start,end-start),true});
        start=end;preferred=end;w=a=b=0;
    };
    auto boundary=[&](size_t at){
        if(at>=s.size())return false;
        char c=s[at];
        return c=='+'||c=='='||c=='-'||c=='<'||c=='>'||
            starts(s,at,"\\rightarrow")||starts(s,at,"\\to")||
            starts(s,at,"\\rightleftharpoons")||starts(s,at,"→")||starts(s,at,"⇌");
    };
    while(p.pos<s.size()&&rows.size()<499){
        size_t old=p.pos;
        if(old>start&&(boundary(old)||s[old-1]==' '||s[old-1]=='\t'))preferred=old;
        Box box=p.next(DISPLAY_SIZE);
        if(p.pos<=old){rows.push_back({s.substr(old),false});return rows;}
        if(w+box.w>width||std::max(a,box.above)+std::max(b,box.below)+4>height||!box.ok){
            if(preferred>start&&preferred<old){
                const size_t cut=preferred;commit(cut);p.pos=cut;continue;
            }
            commit(old);
        }
        if(!fits(box,width,height)){
            auto atom=s.substr(old,p.pos-old);
            rows.push_back({atom,fits(fit(atom,m,width,height),width,height)});
            start=p.pos;preferred=start;w=a=b=0;
        }else{w+=box.w;a=std::max(a,box.above);b=std::max(b,box.below);}
    }
    commit(p.pos);return rows;
}
inline bool bareMath(const std::string&s){
    if(s.find(char(96))!=std::string::npos)return false;
    static const char* tags[]={"\\frac","\\dfrac","\\tfrac","\\sqrt","\\angle","\\ce{","\\mathrm","\\rightarrow","\\leftarrow","\\rightleftharpoons","\\xrightarrow","\\overset","\\sum","\\int","\\alpha","\\beta","\\pi","\\times","\\cdot","\\le","\\ge","\\neq","\\circ","\\sin","\\cos","\\tan","\\log","\\ln","\\vec","\\perp","\\parallel","→","⇌","↑","↓","∠","²","³","₂","₃","->","<=>","\\uparrow","\\downarrow"};
    for(auto t:tags)if(s.find(t)!=std::string::npos)return true;
    for(size_t i=1;i+1<s.size();++i)if((s[i]=='^'||s[i]=='_')&&(letter(s[i-1])||digit(s[i-1])||(static_cast<unsigned char>(s[i-1])&0xc0)==0x80||s[i-1]==')'||s[i-1]=='}')&&(digit(s[i+1])||s[i+1]=='{'||(s[i]=='_'&&letter(s[i+1]))))return true;
    return false;
}
inline bool escaped(const std::string&s,size_t p){size_t n=0;while(p&&s[--p]=='\\')++n;return n%2!=0;}
inline size_t closeAt(const std::string&s,size_t p,const std::string&close){
    for(size_t i=p;(i=s.find(close,i))!=std::string::npos;++i)
        if(!escaped(s,i)&&(close!="$"||((i==0||s[i-1]!='$')&&(i+1==s.size()||s[i+1]!='$'))))return i;
    return std::string::npos;
}
struct Span{std::string text;bool math;};
class Splitter{
    std::string closing,buffer,opening;
public:
    bool pending()const{return !closing.empty();}
    std::vector<Span> line(const std::string&s,bool detectBare=true){
        std::vector<Span> out;size_t i=0,plain=0;bool found=false;int ticks=0;
        if(pending()){size_t e=closeAt(s,0,closing);if(e==std::string::npos){if(!buffer.empty())buffer+=' ';buffer+=s;return out;}if(!buffer.empty())buffer+=' ';buffer+=s.substr(0,e);if(!buffer.empty())out.push_back({buffer,true});i=plain=e+closing.size();closing.clear();buffer.clear();opening.clear();found=true;}
        for(;i<s.size();){
            if(s[i]==char(96)&&!escaped(s,i)){int n=1;while(i+n<s.size()&&s[i+n]==char(96))++n;if(!ticks)ticks=n;else if(ticks==n)ticks=0;i+=n;continue;}
            if(ticks||escaped(s,i)){++i;continue;}
            std::string a,b;bool multiline=false;
            if(starts(s,i,"$$")){a=b="$$";multiline=true;}
            else if(starts(s,i,"\\[")){a="\\[";b="\\]";multiline=true;}
            else if(starts(s,i,"\\(")){a="\\(";b="\\)";}
            else if(s[i]=='$'){a=b="$";}
            else{++i;continue;}
            size_t e=closeAt(s,i+a.size(),b);if(e==std::string::npos&&!multiline){i+=a.size();continue;}
            if(i>plain)out.push_back({s.substr(plain,i-plain),false});found=true;
            if(e==std::string::npos){opening=a;closing=b;buffer=s.substr(i+a.size());return out;}
            if(e>i+a.size())out.push_back({s.substr(i+a.size(),e-i-a.size()),true});i=plain=e+b.size();
        }
        if(plain<s.size()||(!found&&s.empty())){auto t=s.substr(plain);out.push_back({t,!found&&detectBare&&bareMath(t)});}return out;
    }
    std::string finish(){auto r=opening+buffer;closing.clear();opening.clear();buffer.clear();return r;}
};
// Inline units and punctuation next to a math span belong to the same
// display row. In particular, "м\(^2\)" must not produce separate rows
// containing "м", "^2", and ".". Keep multi-character units atomic.
inline std::string trimmed(const std::string&s){
    size_t a=s.find_first_not_of(" \t\r\n");
    if(a==std::string::npos)return "";
    return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);
}
inline bool punctuationOnly(const std::string&s){
    return !s.empty()&&s.find_first_not_of(".,;:!?")==std::string::npos;
}
inline bool scriptOnly(const std::string&s){
    if(s=="²"||s=="³")return true;
    if(s.size()<2||s[0]!='^')return false;
    auto q=s.substr(1);
    if(q.size()>2&&q.front()=='{'&&q.back()=='}')q=q.substr(1,q.size()-2);
    return q=="2"||q=="3";
}
inline bool unitOnly(const std::string&s,std::string&out){
    static const char* units[]={"мм","см","дм","км","м","mm","cm","dm","km","m"};
    for(auto u:units){
        const size_t n=std::char_traits<char>::length(u);
        if(!starts(s,0,u))continue;
        auto tail=trimmed(s.substr(n));std::string punct;
        while(!tail.empty()&&punctuationOnly(tail.substr(tail.size()-1))){
            punct=tail.back()+punct;tail.pop_back();
        }
        if(!tail.empty()&&!scriptOnly(tail))continue;
        out=std::string("\\text{")+u+"}"+tail+punct;
        return true;
    }
    return false;
}
inline std::vector<Span> displaySpans(const std::vector<Span>&in){
    std::vector<Span> out;
    for(size_t i=0;i<in.size();++i){
        auto t=trimmed(in[i].text);std::string unit;
        if(t.empty()&&in.size()>1)continue;
        if(!out.empty()&&out.back().math&&punctuationOnly(t)){out.back().text+=t;continue;}
        if(!out.empty()&&out.back().math&&in[i].math&&scriptOnly(t)){
            out.back().text+=t;continue;
        }
        if(unitOnly(t,unit)&&(!out.empty()&&out.back().math||
              (i+1<in.size()&&in[i+1].math&&scriptOnly(trimmed(in[i+1].text))))){
            if(!out.empty()&&out.back().math)out.back().text+=" "+unit;
            else out.push_back({unit,true});
            continue;
        }
        // Plain text may precede a split unit, e.g. "Ответ: м" + "^2".
        if(!in[i].math&&i+1<in.size()&&in[i+1].math&&scriptOnly(trimmed(in[i+1].text))){
            size_t split=t.find_last_of(" \t");
            if(split!=std::string::npos&&unitOnly(t.substr(split+1),unit)){
                out.push_back({t.substr(0,split),false});out.push_back({unit,true});continue;
            }
        }
        // Recognize a standalone Unicode unit with exponent even when the
        // tokenizer originally treated it as prose after explicit math.
        if(unitOnly(t,unit)&&bareMath(t))out.push_back({unit,true});
        else out.push_back(in[i]);
    }
    return out;
}
} // namespace stickmath
