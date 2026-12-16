#include "web_site.h"
#include <cstdio>
int main(){
    const auto s=skell::web::parse("skelly web 1\nsite \"A & B\"\npage home \"Home\"\ntext \"<script>\"\ngoto about \"About\"\nend page\npage about \"About\"\ndetails \"More\"\ntext \"Safe\"\nend details\nend page\nawaken\n");
    const auto files=skell::web::emit(s);
    const auto& home=files.at("index.html");
    if(files.size()!=3||home.find("&lt;script&gt;")==std::string::npos||home.find("<script>")!=std::string::npos||
       home.find("href=\"about.html\"")==std::string::npos||home.find("aria-current=\"page\"")==std::string::npos)return 1;
    for(const char* bad:{"skelly web 1\nsite X\npage home Home\nlink javascript:alert(1) Bad\nend page\nawaken",
        "skelly web 1\nsite X\npage home Home\ngoto missing Bad\nend page\nawaken",
        "skelly web 1\nsite X\npage home Home\nsection A\nend page\nawaken",
        "skelly web 1\nsite X\npage ../bad Bad\nend page\nawaken"}){
        bool rejected=false;try{(void)skell::web::parse(bad);}catch(const std::runtime_error&){rejected=true;}
        if(!rejected)return 2;
    }
    const auto dynamic=skell::web::emit(skell::web::parse("skelly web 1\nsite X\ncomponent shared\ntext \"Repeated\"\nend component\npage home Home\nuse shared\nstate count 1\nvalue count Count\naction count increment Add\nend page\npage about About\nuse shared\nend page\nawaken\n"));
    if(dynamic.count("site.js")!=1||dynamic.at("about.html").find("<script")!=std::string::npos||
       dynamic.at("index.html").find("data-skell-initial=\"1\"")==std::string::npos)return 3;
    for(const char* bad:{"skelly web 1\nsite X\ncomponent c\nuse c\nend component\npage home Home\nend page\nawaken",
        "skelly web 1\nsite X\npage home Home\nstate n 0\naction n increment Add\nend page\nawaken",
        "skelly web 1\nsite X\ncomponent c\nstate n 0\nend component\npage home Home\nend page\nawaken"}){
        bool rejected=false;try{(void)skell::web::parse(bad);}catch(const std::runtime_error&){rejected=true;}
        if(!rejected)return 4;
    }
    std::puts("PASS: native website compiler, reusable components, typed page state, escaping and routes");
}
