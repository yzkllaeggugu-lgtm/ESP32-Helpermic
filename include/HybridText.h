#pragma once
#include "RichMarkdown.h"
#include "MathLayout.h"
namespace hybrid {
inline bool simple(const std::string& value,std::string& out){
    static const char* symbols[][2]={{"\\rightarrow","→"},{"\\to","→"},{"\\leftarrow","←"},{"\\leftrightarrow","↔"},{"\\Rightarrow","⇒"},{"\\rightleftharpoons","⇌"},{"\\uparrow","↑"},{"\\downarrow","↓"},{"\\times","×"},{"\\cdot","·"},{"\\div","÷"},{"\\pm","±"},{"\\neq","≠"},{"\\ne","≠"},{"\\leq","≤"},{"\\le","≤"},{"\\geq","≥"},{"\\ge","≥"},{"\\approx","≈"},{"\\infty","∞"},{"\\angle","∠"},{"\\perp","⟂"},{"\\parallel","∥"},{"\\circ","°"},{"\\alpha","α"},{"\\beta","β"},{"\\pi","π"},{"\\Delta","Δ"}};
    static const char* super[]={"⁰","¹","²","³","⁴","⁵","⁶","⁷","⁸","⁹","⁺","⁻","⁼"};
    static const char* sub[]={"₀","₁","₂","₃","₄","₅","₆","₇","₈","₉","₊","₋","₌"};
    out.clear();
    for(size_t i=0;i<value.size();){
        char ch=value[i];
        if(ch=='\\'){
            bool found=false;
            for(auto& sym:symbols){
                size_t n=std::char_traits<char>::length(sym[0]);
                if(stickmath::starts(value,i,sym[0])&&(i+n==value.size()||!stickmath::letter(value[i+n]))){
                    out+=sym[1];i+=n;found=true;break;
                }
            }
            if(!found)return false;
        }else if(ch=='^'||ch=='_'){
            bool raised=ch=='^';++i;if(i==value.size())return false;
            bool group=value[i]=='{';if(group)++i;
            size_t start=i;
            do {
                if(i==value.size())return false;
                char c=value[i];int index=c>='0'&&c<='9'?c-'0':c=='+'?10:c=='-'?11:c=='='?12:-1;
                if(index<0)return false;
                out+=(raised?super:sub)[index];++i;
            }while(group&&i<value.size()&&value[i]!='}');
            if(i==start)return false;
            if(group){if(i==value.size()||value[i]!='}')return false;++i;}
        }else if(ch=='{'||ch=='}'||ch=='$'||ch=='*'||ch=='\x60')return false;
        else {size_t n=richmd::bytes(value,i);out+=value.substr(i,n);i+=n;}
    }
    return true;
}
inline bool inlineOnly(const std::string& source,std::string& result){
    if(source.find("$$")!=std::string::npos||source.find("\\[")!=std::string::npos)return false;
    stickmath::Splitter splitter;
    auto spans=splitter.line(source,false);
    if(splitter.pending())return false;
    result.clear();
    for(const auto& span:spans){
        if(!span.math){result+=span.text;continue;}
        std::string converted;if(!simple(span.text,converted))return false;
        result+=converted;
    }
    if(spans.size()==1&&!spans[0].math&&!richmd::styled(richmd::parse(source))){
        if(source.find('\\')!=std::string::npos&&stickmath::bareMath(source)){
            std::string converted;if(!simple(source,converted))return false;result=converted;
        }else if(source.find('^')!=std::string::npos||source.find('_')!=std::string::npos){
            std::string converted;if(simple(source,converted))result=converted;
        }
    }
    return true;
}
}
