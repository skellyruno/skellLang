#pragma once
// Declarative static website compilation. No browser runtime or Python needed.
#include "rune_wasm.h"
#include "web_service.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

namespace skell::web {
struct Page {
    std::string slug,title,description,body;
    std::vector<std::string> targets;
    std::map<std::string,unsigned> states;
    std::set<std::string> bindings,actions;
    std::vector<std::pair<std::string,std::string>> calculations,remotes;
};
struct Site {std::string name,theme="dark",accent="#76d894",density="comfortable";std::vector<Page> pages;};
inline std::string html(View s){
    std::string out;
    for(char c:s)switch(c){
        case '&':out+="&amp;";break;case '<':out+="&lt;";break;
        case '>':out+="&gt;";break;case '"':out+="&quot;";break;
        case '\'':out+="&#39;";break;default:out+=c;
    }
    return out;
}
inline void validate_text(View s){
    // Validate Unicode scalars; reject controls, invisible bidi formatting,
    // overlong sequences and malformed UTF-8 before generating any output.
    for(std::size_t i=0;i<s.size();){
        const unsigned char c=static_cast<unsigned char>(s[i++]);unsigned cp=c,n=0,min=0;
        if(c>=0x80){
            if(c>=0xc2&&c<=0xdf){cp=c&31;n=1;min=0x80;}
            else if(c>=0xe0&&c<=0xef){cp=c&15;n=2;min=0x800;}
            else if(c>=0xf0&&c<=0xf4){cp=c&7;n=3;min=0x10000;}
            else throw std::runtime_error("invalid UTF-8");
            for(unsigned j=0;j<n;++j){
                if(i==s.size())throw std::runtime_error("truncated UTF-8");
                const auto b=static_cast<unsigned char>(s[i++]);
                if((b&0xc0)!=0x80)throw std::runtime_error("invalid UTF-8");
                cp=(cp<<6)|(b&63);
            }
            if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))throw std::runtime_error("invalid Unicode scalar");
        }
        if(cp<32||(cp>=0x7f&&cp<=0x9f)||(cp>=0x202a&&cp<=0x202e)||
           (cp>=0x2066&&cp<=0x2069)||cp==0x2028||cp==0x2029)
            throw std::runtime_error("unsupported text control");
    }
}
inline std::vector<std::string> fields(View s){
    std::vector<std::string> out;
    while(!(s=trim(s)).empty()){
        std::string word;
        if(s.front()=='"'){
            s.remove_prefix(1);bool closed=false;
            while(!s.empty()){
                const char c=s.front();s.remove_prefix(1);
                if(c=='"'){closed=true;break;}
                if(c=='\\'){
                    if(s.empty()||(s.front()!='"'&&s.front()!='\\'))throw std::runtime_error("invalid string escape");
                    word+=s.front();s.remove_prefix(1);
                }else word+=c;
            }
            if(!closed||(!s.empty()&&s.front()!=' '&&s.front()!='\t'))throw std::runtime_error("invalid quoted field");
        }else{
            const auto end=s.find_first_of(" \t");word=std::string(s.substr(0,end));
            if(end==View::npos)s={};else s.remove_prefix(end);
            if(word.find('"')!=std::string::npos)throw std::runtime_error("invalid field");
        }
        validate_text(word);
        if(word.size()>1024||out.size()>=4)throw std::runtime_error("field budget");
        out.push_back(std::move(word));
    }
    return out;
}
inline bool slug(View s){
    if(s.empty()||s.size()>48||s.front()<'a'||s.front()>'z')return false;
    for(char c:s)if(!(c>='a'&&c<='z')&&!digit(c)&&c!='-')return false;
    // Windows device names are reserved even with extensions.
    if(s=="index"||s=="con"||s=="prn"||s=="aux"||s=="nul"||
       (s.size()==4&&(prefix(s,"com")||prefix(s,"lpt"))&&digit(s[3])))return false;
    return true;
}
inline bool accent(View s){
    if(s.size()!=7||s.front()!='#')return false;
    for(char c:s.substr(1))if(!digit(c)&&!(c>='a'&&c<='f')&&!(c>='A'&&c<='F'))return false;
    return true;
}
inline bool external(View s){
    if(!prefix(s,"https://")||s.size()<=8)return false;
    for(unsigned char c:s)if(c<=32||c>=127||c=='\\'||c=='<'||c=='>'||c=='"'||c=='\'')return false;
    const auto host=s.substr(8,s.find_first_of("/?#",8)==View::npos?View::npos:s.find_first_of("/?#",8)-8);
    if(host.empty()||host.find('@')!=View::npos||host.front()=='.')return false;
    for(char c:host)if(!alpha(c)&&!digit(c)&&c!='.'&&c!='-'&&c!=':')return false;
    return true;
}
inline std::string filename(View slug_){return slug_=="home"?"index.html":std::string(slug_)+".html";}
inline Site parse(View source){
    if(source.size()>131072)throw std::runtime_error("website source exceeds 128 KiB");
    Site site;Page page;bool header=false,active=false,ended=false,component=false;
    std::map<std::string,Page> components;
    std::size_t emitted=0;
    std::vector<std::string> stack;
    std::set<std::string> names;
    std::size_t line=0,rows=0;
    while(!source.empty()){
        ++line;auto end=source.find('\n');auto s=trim(source.substr(0,end));
        if(end==View::npos)source={};else source.remove_prefix(end+1);
        if(s.empty()||s.front()=='#')continue;
        try{
            if(++rows>2048)throw std::runtime_error("website sentence budget");
            if(!header){if(s!="skelly web 1")throw std::runtime_error("expected skelly web 1");header=true;continue;}
            if(ended)throw std::runtime_error("nothing follows awaken");
            const auto f=fields(s);const auto& op=f[0];
            const auto require=[&](bool ok){if(!ok)throw std::runtime_error("invalid "+op+" statement");};
            if(!active){
                if(op=="site"){require(f.size()==2&&!f[1].empty()&&site.name.empty()&&site.pages.empty());site.name=f[1];}
                else if(op=="theme"){require(f.size()==2&&site.pages.empty()&&(f[1]=="dark"||f[1]=="light"));site.theme=f[1];}
                else if(op=="accent"){require(f.size()==2&&site.pages.empty()&&accent(f[1]));site.accent=f[1];}
                else if(op=="density"){require(f.size()==2&&site.pages.empty()&&(f[1]=="compact"||f[1]=="comfortable"));site.density=f[1];}
                else if(op=="component"){
                    require(f.size()==2&&!site.name.empty()&&site.pages.empty()&&components.size()<32&&slug(f[1])&&!components.count(f[1]));
                    page=Page{};page.slug=f[1];active=true;component=true;
                }else if(op=="page"){
                    require(f.size()==3&&!site.name.empty()&&site.pages.size()<32&&slug(f[1])&&!f[2].empty()&&names.insert(f[1]).second);
                    page=Page{};page.slug=f[1];page.title=f[2];active=true;component=false;
                }else if(op=="awaken"){require(f.size()==1);ended=true;}
                else throw std::runtime_error("expected site, theme, accent or page");
                continue;
            }
            if(op=="end"){
                require(f.size()==2);
                if(f[1]=="page"||f[1]=="component"){
                    require(stack.empty()&&(component==(f[1]=="component")));
                    if(component){auto key=page.slug;components.emplace(std::move(key),std::move(page));}
                    else{
                        for(const auto& key:page.actions)require(page.bindings.count(key)!=0);
                        for(const auto& c:page.calculations)require(page.bindings.count(c.first)!=0);
                        for(const auto& c:page.remotes)require(page.bindings.count(c.first)!=0);
                        emitted+=page.body.size();require(emitted<=4194304);
                        site.pages.push_back(std::move(page));
                    }
                    active=false;
                }else{
                    require(!stack.empty()&&stack.back()==f[1]);stack.pop_back();
                    page.body+=(f[1]=="section"?"</section>":f[1]=="card"?"</article>":f[1]=="details"?"</details>":"</div>");
                    page.body+="\n";
                }
            }else if(op=="description"){
                require(!component&&f.size()==2&&stack.empty()&&page.description.empty()&&page.body.empty());
                page.description=f[1];
            }else if(op=="use"){
                require(f.size()==2&&components.count(f[1])!=0);
                const auto& c=components.at(f[1]);
                require(page.body.size()+c.body.size()<=262144&&page.targets.size()+c.targets.size()<=4096);
                page.body+=c.body;
                page.targets.insert(page.targets.end(),c.targets.begin(),c.targets.end());
            }else if(op=="state"){
                require(!component&&f.size()==3&&stack.empty()&&page.states.size()<32&&slug(f[1])&&!page.states.count(f[1]));
                require(!f[2].empty()&&f[2].size()<=9);
                unsigned value=0;
                for(char ch:f[2]){require(digit(ch));value=value*10+static_cast<unsigned>(ch-'0');}
                page.states.emplace(f[1],value);
            }else if(op=="value"){
                require(!component&&f.size()==3&&page.states.count(f[1])&&!f[2].empty());
                page.bindings.insert(f[1]);
                page.body+="<p class=\"metric\">"+html(f[2])+" <output aria-live=\"polite\" data-skell-value=\""+f[1]+"\" data-skell-initial=\""+std::to_string(page.states.at(f[1]))+"\">"+std::to_string(page.states.at(f[1]))+"</output></p>\n";
            }else if(op=="calculate"){
                require(!component&&f.size()==4&&page.states.count(f[1])&&valid_name(f[2])&&!f[3].empty()&&page.calculations.size()<32);
                page.calculations.emplace_back(f[1],f[2]);
                page.body+="<p class=\"metric\">"+html(f[3])+" <output aria-live=\"polite\" data-skell-compute=\""+f[2]+"\" data-skell-source=\""+f[1]+"\">Loading</output></p>\n";
            }else if(op=="remote"){
                require(!component&&f.size()==4&&page.states.count(f[1])&&valid_name(f[2])&&!f[3].empty()&&page.remotes.size()<32);
                page.remotes.emplace_back(f[1],f[2]);
                page.body+="<p class=\"metric\">"+html(f[3])+" <output aria-live=\"polite\" data-skell-remote=\""+f[2]+"\" data-skell-source=\""+f[1]+"\">Loading</output></p>\n";
            }else if(op=="action"){
                require(!component&&f.size()==4&&page.states.count(f[1])&&!f[3].empty()&&
                        (f[2]=="increment"||f[2]=="decrement"||f[2]=="reset"));
                page.actions.insert(f[1]);
                page.body+="<button type=\"button\" class=\"action\" data-skell-key=\""+f[1]+"\" data-skell-action=\""+f[2]+"\">"+html(f[3])+"</button>\n";
            }else if(op=="text"||op=="heading"){
                require(f.size()==2&&!f[1].empty());
                const std::string tag=op=="text"?"p":stack.empty()?"h2":"h3";
                page.body+="<"+tag+">"+html(f[1])+"</"+tag+">\n";
            }else if(op=="section"||op=="card"||op=="details"||op=="grid"){
                require(stack.size()<8);
                if(op=="grid"){require(f.size()==1);page.body+="<div class=\"grid\">\n";}
                else{
                    require(f.size()==2&&!f[1].empty());
                    if(op=="section")page.body+="<section><h2>"+html(f[1])+"</h2>\n";
                    else if(op=="card")page.body+="<article class=\"card\"><h3>"+html(f[1])+"</h3>\n";
                    else page.body+="<details><summary>"+html(f[1])+"</summary>\n";
                }
                stack.push_back(op);
            }else if(op=="goto"||op=="link"){
                require(f.size()==3&&!f[2].empty());
                std::string href;
                if(op=="goto"){require(slug(f[1]));page.targets.push_back(f[1]);href=filename(f[1]);}
                else{require(external(f[1]));href=f[1];}
                page.body+="<p><a class=\"action\" href=\""+html(href)+"\">"+html(f[2])+"</a></p>\n";
            }else throw std::runtime_error("unsupported page statement");
            if(page.body.size()>262144||page.targets.size()>4096)throw std::runtime_error("expanded page budget");
        }catch(const std::runtime_error& e){throw std::runtime_error("line "+std::to_string(line)+": "+e.what());}
    }
    if(!header||!ended||active||site.name.empty()||names.count("home")!=1)throw std::runtime_error("website needs a closed home page and awaken");
    for(const auto& p:site.pages)for(const auto& t:p.targets)if(!names.count(t))throw std::runtime_error("unknown page: "+t);
    for(const auto& c:components)for(const auto& t:c.second.targets)if(!names.count(t))throw std::runtime_error("unknown component page: "+t);
    return site;
}
inline std::map<std::string,std::string> emit(const Site& s,const Module* math=nullptr){
    std::map<std::string,std::string> files;
    const auto roots=[&](bool remote){
        std::vector<std::size_t> calculations;
        for(const auto& p:s.pages)for(const auto& c:(remote?p.remotes:p.calculations)){
            if(!math)throw std::runtime_error("calculate requires --wasm MODULE.skell");
            const auto i=math->find(c.second);
            if(i==math->functions.size()||std::find(math->exports.begin(),math->exports.end(),i)==math->exports.end())
                throw std::runtime_error("unknown calculation export");
            if(std::find(calculations.begin(),calculations.end(),i)==calculations.end())calculations.push_back(i);
            const auto& f=math->functions[i];
            if(f.inputs.size()!=1||f.inputs[0].type!=Kind::number||f.result!=Kind::number)
                throw std::runtime_error("calculation requires one number input and number output");
        }
        return calculations;
    };
    const auto calculations=roots(false),services=roots(true);
    if(!calculations.empty()){
        const auto bytes=emit_wasm_exports(*math,calculations,true);
        files["site.wasm"]=std::string(bytes.begin(),bytes.end());
        files["compute.js"]=R"JS("use strict";
(async () => {
  const outputs = [...document.querySelectorAll("output[data-skell-compute]")];
  const values = new Map();
  for (const el of document.querySelectorAll("output[data-skell-value]"))
    if (!values.has(el.dataset.skellValue)) values.set(el.dataset.skellValue, el);
  const bySource = new Map();
  for (const el of outputs) {
    const key = el.dataset.skellSource;
    if (!bySource.has(key)) bySource.set(key, new Map());
    const functions = bySource.get(key);
    const name = el.dataset.skellCompute;
    if (!functions.has(name)) functions.set(name, []);
    functions.get(name).push(el);
  }
  let module;
  try {
    const response = await fetch("site.wasm", {credentials:"same-origin"});
    if (!response.ok) throw new Error("Module unavailable");
    module = (await WebAssembly.instantiate(await response.arrayBuffer())).instance.exports;
  } catch (_) {
    for (const el of outputs) el.textContent = "Calculation unavailable";
    return;
  }
  const previous = new Map();
  function update(key) {
    const functions = bySource.get(key);
    if (!functions) return;
    const input = values.get(key).textContent;
    if (previous.get(key) === input) return;
    previous.set(key, input);
    for (const [name, targets] of functions) {
      let text = "Calculation failed";
      try {
        const value = module[name](Number(input));
        if (Number.isFinite(value)) text = String(value);
      } catch (_) { /* Keep the failure scoped to this calculation. */ }
      for (const el of targets) if (el.textContent !== text) el.textContent = text;
    }
  }
  for (const key of bySource.keys()) update(key);
  document.addEventListener("click", event => {
    const button = event.target.closest("button[data-skell-action]");
    if (button) update(button.dataset.skellKey);
  });
})();
)JS";
    }
    files["site.css"]=":root{color-scheme:"+s.theme+";--accent:"+s.accent+";"+
        (s.theme=="dark"?"--bg:#111514;--panel:#1c2320;--fg:#f1f5f2;--muted:#bac7bd;--line:#526058;":"--bg:#fafbf9;--panel:#fff;--fg:#19231d;--muted:#48584e;--line:#a0ada4;")+"}\n"+R"CSS(*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:1rem/1.65 system-ui,sans-serif}
header,main,footer{max-width:72rem;margin:auto;padding:1.5rem clamp(1rem,4vw,3rem)}
header{display:flex;align-items:center;justify-content:space-between;gap:1.5rem;flex-wrap:wrap;border-bottom:1px solid var(--line)}
.brand{font-weight:750;letter-spacing:.06em}
nav{display:flex;flex-wrap:wrap;gap:.8rem 1.3rem}
a{color:inherit;text-underline-offset:.2em}
a[aria-current]{font-weight:750}
a:focus-visible,summary:focus-visible,button:focus-visible{outline:3px solid currentColor;outline-offset:4px}
.skip{position:absolute;left:1rem;top:-10rem;background:var(--panel);padding:.6rem}
.skip:focus{top:1rem}
h1{font-size:clamp(2.5rem,6vw,4.5rem);line-height:1.05;letter-spacing:-.045em;margin:2rem 0}
h2{font-size:clamp(1.5rem,3vw,2rem)}
p{max-width:68ch;color:var(--muted)}
section{margin:3rem 0}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,16rem),1fr));gap:1rem}
.card,details{background:var(--panel);border:1px solid var(--line);border-radius:.75rem;padding:1.25rem;border-top:3px solid var(--accent)}
.card h3{margin-top:0}details{margin:1rem 0}summary{cursor:pointer;font-weight:700}
.action{display:inline-block;border:1px solid currentColor;border-radius:.45rem;padding:.65rem 1rem;font-weight:650}
button.action{font:inherit;font-weight:650;color:var(--fg);background:var(--panel);cursor:pointer;margin:.2rem .45rem .2rem 0}
.metric output{font-variant-numeric:tabular-nums;font-weight:750;color:var(--fg)}
@media(prefers-reduced-motion:reduce){*,*::before,*::after{scroll-behavior:auto!important}}
footer{border-top:1px solid var(--line);color:var(--muted)}
)CSS";
    if(s.density=="compact")files["site.css"]+="\nheader,main,footer{padding-block:.9rem}section{margin:1.5rem 0}.grid{gap:.65rem}.card,details{padding:.9rem}\n";
    for(const auto& p:s.pages){
        std::string out="<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n";
        out+="<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src 'self'; base-uri 'none'; form-action 'none'";
        if(!p.calculations.empty())out+="; script-src 'self' 'wasm-unsafe-eval'; connect-src 'self'";
        else if(!p.remotes.empty())out+="; script-src 'self'; connect-src 'self'";
        else if(!p.actions.empty())out+="; script-src 'self'";
        out+="\">\n";
        out+="<title>"+html(p.title)+" | "+html(s.name)+"</title>\n";
        if(!p.description.empty())out+="<meta name=\"description\" content=\""+html(p.description)+"\">\n";
        out+="<link rel=\"stylesheet\" href=\"site.css\"></head><body>\n<a class=\"skip\" href=\"#content\">Skip to content</a>\n<header><a class=\"brand\" href=\"index.html\">"+html(s.name)+"</a><nav aria-label=\"Main navigation\">";
        for(const auto& q:s.pages)out+="<a href=\""+filename(q.slug)+"\""+(q.slug==p.slug?" aria-current=\"page\"":"")+">"+html(q.title)+"</a>";
        out+="</nav></header>\n<main id=\"content\"><h1>"+html(p.title)+"</h1>\n"+p.body+"</main>\n<footer>"+html(s.name)+"</footer>";
        if(!p.actions.empty()){
            out+="<script src=\"site.js\" defer></script>";
            files["site.js"]=R"JS("use strict";
(() => {
  const groups = new Map();
  for (const el of document.querySelectorAll("output[data-skell-value]")) {
    const key = el.dataset.skellValue;
    const initial = Number(el.dataset.skellInitial);
    if (!groups.has(key)) groups.set(key, {initial, value: initial, outputs: []});
    groups.get(key).outputs.push(el);
  }
  for (const button of document.querySelectorAll("button[data-skell-action]")) {
    const group = groups.get(button.dataset.skellKey);
    if (!group) continue;
    button.addEventListener("click", () => {
      const before = group.value;
      switch (button.dataset.skellAction) {
        case "increment": group.value = Math.min(999999999, group.value + 1); break;
        case "decrement": group.value = Math.max(0, group.value - 1); break;
        case "reset": group.value = group.initial; break;
        default: return;
      }
      if (before === group.value) return;
      const text = String(group.value);
      for (const el of group.outputs) el.textContent = text;
    });
  }
})();
)JS";
        }
        if(!p.calculations.empty())out+="<script src=\"compute.js\" defer></script>";
        if(!p.remotes.empty())out+="<script src=\"remote.js\" defer></script>";
        out+="</body></html>\n";
        files[filename(p.slug)]=std::move(out);
    }
    if(!services.empty()){
        files["remote.js"]=client_script();
        std::string assets;
        for(const auto& entry:files)assets+="'"+entry.first+"',";
        const auto bytes=emit_wasm_exports(*math,services,true);
        files["service.wasm"]=std::string(bytes.begin(),bytes.end());
        files["server.mjs"]=server_script(assets);
    }
    return files;
}
inline void build(View source,const std::filesystem::path& output,const Module* math=nullptr){
    const auto files=emit(parse(source),math);
    if(!std::filesystem::create_directory(output))throw std::runtime_error("website output already exists");
    for(const auto& file:files){
        std::ofstream stream(output/file.first,std::ios::binary);
        stream.write(file.second.data(),static_cast<std::streamsize>(file.second.size()));
        stream.close();
        if(!stream)throw std::runtime_error("website output write failed");
    }
}
}
