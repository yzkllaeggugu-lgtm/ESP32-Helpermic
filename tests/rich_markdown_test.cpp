#include "RichMarkdown.h"
#include <cassert>
using namespace richmd;
int main(){
 auto r=parse("A **bold** *italic* _курсив_ __жирный__ ***оба*** <u>низ</u> ~~нет~~");
 assert(plain(r)=="A bold italic курсив жирный оба низ нет");
 assert(r[1].style==Bold && r[3].style==Italic && r[5].style==Italic && r[7].style==Bold);
 assert(r[9].style==(Bold|Italic)&&r[11].style==Underline&&r[13].style==Strike);
 r=parse("**bold *inside***");
 assert(plain(r)=="bold inside"&&r.size()==2&&r[1].style==(Bold|Italic));
 r=parse("x_i file_name.txt \\*literal\\*");
 assert(plain(r)=="x_i file_name.txt *literal*"&&!styled(r));
 r=parse("Use \x60*x_y*\x60 [site](https://site.test/a(b)) &lt;3");
 assert(plain(r)=="Use *x_y* site <3"&&r[1].style==Code&&r[3].style==(Underline|Link));
 r=parse("a̲b̶");
 assert(r.size()==2&&r[0].style==Underline&&r[1].style==Strike);
 assert(plain(parse("**unfinished"))=="**unfinished");
 auto m=[](const std::string&,uint8_t){return 6;};
 auto rows=wrap(parse("one **two three** four"),30,m);
 assert(rows.size()==4&&plain(rows[1])=="two"&&rows[1][0].style==Bold&&plain(rows[2])=="three");
 rows=wrap(Row{{"  a  b",Code}},60,m);assert(plain(rows[0])=="  a  b");
 rows=wrap(parse("ab**cd**ef"),24,m);assert(rows.size()==2&&plain(rows[0])=="abcd"&&plain(rows[1])=="ef");
 assert(preview("# Heading\n**word**")=="Heading\nword");
}
