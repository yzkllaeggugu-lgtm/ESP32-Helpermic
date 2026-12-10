#include "MathLayout.h"
#include <cassert>
#include <iostream>
using namespace stickmath;
static int measure(const std::string&s,int n){int count=0;for(unsigned char c:s)if((c&0xc0)!=0x80)++count;return count*n/2;}
int main(){
    auto plain=layout("ab",measure),frac=layout(R"(\frac{a}{b})",measure);
    assert(frac.ok&&frac.above+frac.below>plain.above+plain.below&&frac.below>plain.below&&frac.ops.back().line);
    for(const auto&op:frac.ops)if(!op.line)assert(op.size==16);
    auto nested=layout(R"(\frac{1}{\frac{2}{3}})",measure);assert(nested.ok&&nested.below>frac.below);
    auto power=layout("x^{12}_3",measure);assert(power.ok&&power.above>plain.above&&power.below>plain.below);
    auto root=layout(R"(\sqrt[3]{x^2})",measure);assert(root.ok&&root.above>plain.above);
    auto angle=layout(R"(\angle ABC=60^\circ)",measure);assert(angle.ok&&angle.ops[0].line);
    auto arrows=layout(R"(\rightarrow\rightleftharpoons\xrightarrow{t^\circ})",measure);assert(arrows.ok&&arrows.above>plain.above);
    assert(expandChem(R"(\ce{2H2 + O2 -> 2H2O})")==R"(2H_{2} + O_{2} \rightarrow  2H_{2}O)");
    assert(expandChem(R"(\ce{SO4^2- + Ba^2+ <=> BaSO4})").find("SO_{4}^{2-}")!=std::string::npos);
    assert(layout(expandChem(R"(\ce{H2 + O2 ->[t] H2O})"),measure).ok);
    auto rows=wrap(R"(a+b+c+d+e+f+g+\frac{1}{2})",measure,40,70);assert(rows.size()>1);
    for(const auto&row:rows)if(row.math)assert(fits(fit(row.source,measure,40,70),40,70));
    Splitter s;auto v=s.line(R"(Text \(\frac{1}{2}\) and $x^2$.)");assert(v.size()==5&&v[1].math&&v[3].math);
    assert(s.line("$$").empty()&&s.pending());assert(s.line(R"(\frac{a}{b})").empty());
    auto d=s.line("$$");assert(d.size()==1&&d[0].math&&!s.pending());
    auto code=s.line(std::string("example ")+char(96)+"\\frac{a}{b}"+char(96));assert(code.size()==1&&!code[0].math);
    auto money=s.line("price $10");assert(money.size()==1&&!money[0].math);
    assert(s.line(R"(\ce{H2O})")[0].math);
    assert(!fit(R"(\frac{1}{)",measure,208,72).ok);
    auto unknown=layout(R"(\notACommand)",measure);assert(unknown.ok&&unknown.ops[0].text=="\\notACommand");
    std::string deep(40,'{');deep+="x";deep+=std::string(40,'}');assert(!layout(deep,measure).ok);
    // Real-world regression: sine rule with three fractions and 2R.
    auto sine=wrap(R"(\frac{a}{\sin\alpha}=\frac{b}{\sin\beta}=\frac{c}{\sin\gamma}=2R)",measure,208,72);
    assert(!sine.empty());
    for(const auto&row:sine){
        assert(row.math);
        auto box=fit(row.source,measure,208,72);assert(fits(box,208,72));
        for(const auto&op:box.ops)if(!op.line)assert(op.size==12||op.size==16||op.size==24);
    }
    for(const auto&op:nested.ops)if(!op.line)assert(op.size>=MIN_GLYPH_SIZE);
    auto large=layout("x^2",measure);assert(large.ops.front().size==24);
    std::cout<<"Math layout tests passed\n";
}
