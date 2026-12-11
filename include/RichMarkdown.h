#pragma once
#include <algorithm>
#include <cstdint>
#include <cctype>
#include <string>
#include <vector>

namespace richmd {
enum Style : uint8_t { Bold=1, Italic=2, Underline=4, Strike=8, Code=16, Link=32, Highlight=64 };
struct Run {
    std::string text;
    uint8_t style;
    Run(const std::string& value, uint8_t flags=0):text(value),style(flags){}
};
using Row=std::vector<Run>;
inline void append(Row& out,const std::string& text,uint8_t style) {
    if(text.empty())return;
    if(!out.empty()&&out.back().style==style)out.back().text+=text;
    else out.emplace_back(text,style);
}
inline bool starts(const std::string& s,size_t p,const std::string& t){
    return p<=s.size()&&s.compare(p,t.size(),t)==0;
}
inline bool space(char c){return c==' '||c=='\t'||c=='\r'||c=='\n';}
inline bool word(char c){return uint8_t(c)>=128||std::isalnum(static_cast<unsigned char>(c));}
inline size_t bytes(const std::string& s,size_t p){
    const unsigned char c=s[p];size_t n=c<128?1:c>=194&&c<224?2:c<240&&c>=224?3:c>=240&&c<=244?4:1;
    if(p+n>s.size())return 1;
    for(size_t j=1;j<n;++j)if((uint8_t(s[p+j])&192)!=128)return 1;
    return n;
}
inline uint32_t codepoint(const std::string& s,size_t p,size_t n){
    uint8_t c=s[p];if(n==1)return c<128?c:0xfffd;
    uint32_t u=c&((1u<<(7-n))-1);
    for(size_t j=1;j<n;++j)u=(u<<6)|(uint8_t(s[p+j])&63);
    if(u>0x10ffff||(u>=0xd800&&u<=0xdfff)||(n==3&&u<0x800)||(n==4&&u<0x10000))return 0xfffd;
    return u;
}
inline size_t count(const std::string& s,size_t p,size_t end,char c){
    size_t i=p;while(i<end&&s[i]==c)++i;return i-p;
}
inline bool escapable(char c){
    return uint8_t(c)<128&&std::ispunct(static_cast<unsigned char>(c));
}
inline size_t backtickEnd(const std::string& s,size_t p,size_t end,size_t n) {
    for(size_t i=p+n;i<end;){
        if(s[i]!='\x60'){++i;continue;}
        size_t k=count(s,i,end,'\x60');if(k==n)return i;i+=k;
    }return std::string::npos;
}
inline size_t markerEnd(const std::string& s,size_t p,size_t end,char marker,size_t n){
    for(size_t i=p+n;i<end;){
        if(s[i]=='\\'&&i+1<end&&escapable(s[i+1])){i+=2;continue;}
        if(s[i]=='\x60'){size_t k=count(s,i,end,'\x60');auto e=backtickEnd(s,i,end,k);i=e==std::string::npos?i+k:e+k;continue;}
        if(s[i]!=marker){++i;continue;}
        size_t k=count(s,i,end,marker);
        // Closing underscores are not allowed inside identifiers/words.
        bool close=i>p+n&&!space(s[i-1])&&(marker!='_'||i+k==end||!word(s[i+k]));
        bool opensNested=i>0&&space(s[i-1]);
        if(close&&!opensNested&&k>=n&&
            (marker=='~'||marker=='='?k==n:n==1?k%2==1:n==2?k>=2:k==3)){
            return i+k-n;
        }
        i+=k;
    }return std::string::npos;
}
inline void parsePart(const std::string& s,size_t start,size_t end,uint8_t flags,Row& out,unsigned depth=0){
    if(depth>12){append(out,s.substr(start,end-start),flags);return;}
    struct Tag{const char* open;const char* close;uint8_t style;};
    static const Tag tags[]={{"<u>","</u>",Underline},{"<ins>","</ins>",Underline},{"<b>","</b>",Bold},{"<strong>","</strong>",Bold},{"<i>","</i>",Italic},{"<em>","</em>",Italic},{"<s>","</s>",Strike},{"<del>","</del>",Strike},{"<mark>","</mark>",Highlight},{"<code>","</code>",Code}};
    static const char* entities[][2]={{"&amp;","&"},{"&lt;","<"},{"&gt;",">"},{"&quot;","\""},{"&apos;","'"},{"&nbsp;"," "},{"&#160;"," "}};
    for(size_t i=start;i<end;){
        char ch=s[i];
        if(ch=='\\'&&i+1<end&&escapable(s[i+1])){append(out,s.substr(i+1,1),flags);i+=2;continue;}
        if(ch=='\x60'){
            size_t n=count(s,i,end,ch),e=backtickEnd(s,i,end,n);
            if(e!=std::string::npos&&e>i+n){
                append(out,s.substr(i+n,e-i-n),flags|Code);i=e+n;continue;
            }
            append(out,s.substr(i,n),flags);i+=n;continue;
        }
        bool matched=false;
        if(ch=='<'){
            for(const auto& tag:tags){
                size_t n=std::char_traits<char>::length(tag.open),m=std::char_traits<char>::length(tag.close);
                if(i+n>end||!starts(s,i,tag.open))continue;
                size_t e=s.find(tag.close,i+n);
                if(e==std::string::npos||e+m>end)continue;
                if(tag.style==Code)append(out,s.substr(i+n,e-i-n),flags|Code);
                else parsePart(s,i+n,e,flags|tag.style,out,depth+1);
                i=e+m;matched=true;break;
            }
            if(matched)continue;
            if(starts(s,i,"<br>")&&i+4<=end){append(out,"\n",flags);i+=4;continue;}
            if(starts(s,i,"<br/>")&&i+5<=end){append(out,"\n",flags);i+=5;continue;}
        }
        if(ch=='&'){
            for(const auto& e:entities){
                size_t n=std::char_traits<char>::length(e[0]);
                if(i+n<=end&&starts(s,i,e[0])){append(out,e[1],flags);i+=n;matched=true;break;}
            }
            if(matched)continue;
        }
        if(ch=='['){
            size_t m=s.find("](",i+1);
            if(m!=std::string::npos&&m<end){
                // Balanced URL parentheses, bounded by the current inline span.
                size_t e=m+2;int nesting=1;
                for(;e<end;++e){
                    if(s[e]=='\\'&&e+1<end){++e;continue;}
                    if(s[e]=='(')++nesting;
                    else if(s[e]==')'&&!--nesting)break;
                }
                if(e<end&&m>i+1){
                    parsePart(s,i+1,m,flags|Link|Underline,out,depth+1);i=e+1;continue;
                }
            }
        }
        if(ch=='*'||ch=='_'||ch=='~'||ch=='='){
            size_t n=count(s,i,end,ch);
            bool valid=(ch=='*'||ch=='_')?n<=3:n==2;
            if(valid&&i+n<end&&!space(s[i+n])&&(ch!='_'||i==start||!word(s[i-1]))){
                const auto e=markerEnd(s,i,end,ch,n);
                if(e!=std::string::npos){
                    uint8_t f=ch=='~'?Strike:ch=='='?Highlight:n==1?Italic:n==2?Bold:Bold|Italic;
                    parsePart(s,i+n,e,flags|f,out,depth+1);i=e+n;continue;
                }
            }
            append(out,s.substr(i,n),flags);i+=n;continue;
        }
        size_t n=std::min(bytes(s,i),end-i);
        uint32_t u=codepoint(s,i,n);
        // Unicode combining underline/strike applies to the preceding character,
        // not to the whole style run. Preserve other combining marks for glyph fallback.
        if((u==0x0332||u==0x0336)&&!out.empty()&&!out.back().text.empty()){
            auto old=out.back();out.pop_back();
            size_t k=old.text.size()-1;
            while(k&&(uint8_t(old.text[k])&192)==128)--k;
            append(out,old.text.substr(0,k),old.style);
            append(out,old.text.substr(k),old.style|(u==0x0332?Underline:Strike));
        }else append(out,s.substr(i,n),flags);
        i+=n;
    }
}
inline Row parse(const std::string& s,uint8_t base=0){
    Row out;parsePart(s,0,s.size(),base,out);return out;
}
inline std::string plain(const Row& row){
    std::string s;for(const auto& r:row)s+=r.text;return s;
}
inline bool styled(const Row& row){
    for(const auto& r:row)if(r.style)return true;return false;
}
inline std::string trim(const std::string& s){
    auto a=s.find_first_not_of(" \t\r\n");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);
}
// Word wrapping with style preserved across wrapped rows. A style change does
// not create a word break. Code preserves indentation and repeated spaces.
template<class Measure>
std::vector<Row> wrap(const Row& runs,int limit,Measure measure,size_t cap=500){
    std::vector<Row> rows;Row row,token;int rowW=0,tokenW=0,spaceW=0;uint8_t spaceStyle=0;
    auto commit=[&](){if(rows.size()<cap)rows.push_back(std::move(row));row=Row();rowW=0;};
    auto put=[&](const std::string& t,uint8_t style,int w){
        if(rowW&&rowW+w>limit)commit();
        append(row,t,style);rowW+=w;
    };
    auto flush=[&](){
        if(token.empty())return;
        if(rowW&&rowW+spaceW+tokenW>limit){commit();spaceW=0;}
        if(rowW&&spaceW)put(" ",spaceStyle,spaceW);
        spaceW=0;
        for(const auto& part:token){
            for(size_t i=0;i<part.text.size();){
                size_t n=bytes(part.text,i);auto g=part.text.substr(i,n);i+=n;
                put(g,part.style,measure(g,part.style));
            }
        }
        token.clear();tokenW=0;
    };
    for(const auto& part:runs){
        for(size_t i=0;i<part.text.size()&&rows.size()<cap;){
            size_t n=bytes(part.text,i);auto g=part.text.substr(i,n);i+=n;
            if(g=="\n"){flush();commit();spaceW=0;continue;}
            if(g==" "||g=="\t"){
                flush();
                if(part.style&Code){spaceW=0;int repeat=g=="\t"?4:1;while(repeat--)put(" ",part.style,measure(" ",part.style));}
                else {spaceStyle=part.style;spaceW=measure(" ",spaceStyle);}
                continue;
            }
            append(token,g,part.style);tokenW+=measure(g,part.style);
            if(tokenW>limit){flush();}
        }
    }
    flush();if(!row.empty()||rows.empty())commit();return rows;
}
// Complete inline markup is cleaned in the live preview. Incomplete trailing
// delimiters are withheld until more text arrives; the final parser is lossless.
inline std::string preview(const std::string& s){
    std::string result;
    for(size_t from=0;from<=s.size();){
        auto e=s.find('\n',from);bool last=e==std::string::npos;if(last)e=s.size();
        std::string line=s.substr(from,e-from);
        if(last){
            size_t tail=line.size();
            while(tail&&std::string("*_~\x60").find(line[tail-1])!=std::string::npos)--tail;
            if(tail<line.size()&&line.size()-tail<=3&&!styled(parse(line)))line.resize(tail);
        }
        if(!line.empty()&&line[0]=='#'){
            size_t n=count(line,0,line.size(),'#');if(n<=6&&n<line.size()&&line[n]==' ')line.erase(0,n+1);
        }
        result+=plain(parse(line));
        if(last)break;result+='\n';from=e+1;
    }
    return result;
}
}
