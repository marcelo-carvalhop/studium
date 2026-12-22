// Organização, biblioteca de materiais e publicação do manuscrito.
#include "core/scriptorium.hpp"
#include "core/bibliotheca.hpp"
#include "core/notae.hpp"
#include "core/investigatio.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "base/process.hpp"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <regex>
#include <set>
#include <unistd.h>
namespace studium::scriptorium {
namespace {
constexpr const char* manifest="Scriptorium/Estrutura/manuscrito.org";
std::string safe(const Workspace& w,const std::string& p,std::string_view path){return files::safe(w.project_path(p),path);}
std::string metadata(const std::string& raw,std::string_view key){for(auto& l:text::lines(raw)){if(text::fold(l).starts_with(key))return text::trim(l.substr(key.size()));}return {};}
int integer(std::string_view s,int def=0){int n;auto r=std::from_chars(s.data(),s.data()+s.size(),n);return r.ec==std::errc{}&&r.ptr==s.data()+s.size()?n:def;}
Result changed(std::string s){Result r;r.message=std::move(s);r.changed=true;return r;}
void save_order(Context& c,const std::vector<Section>& sections){auto p=c.need_project();auto f=safe(c.workspace,p,manifest);files::make_directories(files::parent(f));std::string raw="#+TITLE: Composição do manuscrito principal\n\n";for(auto& s:sections)if(s.included)raw+="- [[file:../"+files::name(s.path)+"]]\n";files::write_atomic(f,raw);record_change(c,"Scriptorium: composição do manuscrito",{manifest});}
}
std::vector<Section> composition(const Workspace& w,const std::string& p){
    std::vector<Section> all,out;std::map<std::string,int> ordinal;auto dir=safe(w,p,"Scriptorium");
    for(auto& e:files::list(dir))if(e.regular&&!e.link&&files::extension(e.name)==".org"){auto path="Scriptorium/"+e.name;auto raw=files::read(safe(w,p,path));auto title=metadata(raw,"#+title:");ordinal[path]=integer(metadata(raw,"#+ordem:"));all.push_back({path,title.empty()?files::stem(path):title,false,false});}
    std::sort(all.begin(),all.end(),[&](auto& a,auto& b){auto x=ordinal[a.path],y=ordinal[b.path];if(x<=0)x=INT32_MAX;if(y<=0)y=INT32_MAX;return x==y?a.path<b.path:x<y;});
    auto f=safe(w,p,manifest);if(!files::is_file(f)){for(auto& s:all)s.included=true;return all;}
    std::set<std::string> used;for(auto& l:text::lines(files::read(f))){auto t=text::trim(l);if(!t.starts_with("- [[file:../")||!t.ends_with("]]"))continue;auto path="Scriptorium/"+t.substr(12,t.size()-14);if(!manuscript_path(path)||!used.insert(path).second)continue;auto it=std::find_if(all.begin(),all.end(),[&](auto& s){return s.path==path;});if(it!=all.end()){auto s=*it;s.included=true;out.push_back(s);}else if(!files::is_file(safe(w,p,"Scriptorium/Retiradas/"+files::name(path))))out.push_back({path,files::stem(path),true,true});}
    for(auto& s:all)if(!used.count(s.path))out.push_back(s);return out;
}
std::vector<Material> library(const Workspace& w,const std::string& p){
    std::vector<Material> out;std::set<std::string> retired;for(auto& b:bib::list(w,p))if(b.retired())retired.insert(b.key);
    for(auto& r:w.references(p))if(!retired.count(r.key))out.push_back({"cite:"+r.key,"Citações",r.title,"Bibliotheca/referencias.bib","[cite:@"+r.key+"]"});
    for(auto& n:notae::list(w,p)){if(n.legacy||n.archived||n.missing||n.format!="org"||(n.epistemic!="confirmado"&&n.epistemic!="nao-classificada"))continue;std::string type=n.type=="tabela"?"Tabelas":n.type=="formula"?"Fórmulas":n.type=="codigo"?"Código":n.type=="citacao"?"Citações":n.type=="ensaio"||n.type=="tecnica"?"Textos":"";if(type.empty())continue;out.push_back({"nota:"+n.id,type,n.title,n.path,"\n"+notae::marker(n.id)+"\n"});}
    auto add=[&](std::string path){auto ext=text::fold(files::extension(path));auto title=files::stem(path);if(ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".svg"){auto id="fig:"+text::slug(path);out.push_back({id,"Figuras",title,path,"\n#+CAPTION: "+title+"\n#+LABEL: "+id+"\n[[file:"+path+"]]\n"});}else if(ext==".csv")out.push_back({"csv:"+path,"Tabelas",title,path,"\n#+TRANSCLUIR: "+path+"\n"});};
    auto images=[&](auto&& self,const std::string& folder,int depth)->void{if(depth>5||out.size()>2000)return;for(auto& f:files::list(safe(w,p,folder))){if(f.link||f.name.starts_with("."))continue;auto path=folder+"/"+f.name;if(f.directory)self(self,path,depth+1);else if(f.regular&&(files::extension(path)==".png"||files::extension(path)==".svg"||files::extension(path)==".jpg"||files::extension(path)==".jpeg"))add(path);}};
    images(images,"Scriptorium/figuras",0);images(images,"Notae/Resultados",0);
    for(auto& r:bib::list(w,p))if(!r.legacy&&!r.retired())images(images,bib::directory(r.key),0);
    for(auto& e:investigatio::experiments(w,p))if(!e.retired)for(auto& f:investigatio::artifacts(w,p,e))add(f.path);
    std::sort(out.begin(),out.end(),[](auto& a,auto& b){return std::tie(a.type,a.id)<std::tie(b.type,b.id);});return out;
}
namespace {
Result export_main(Context& c,const Arguments& a){
    auto p=c.need_project(),base=c.workspace.project_path(p);auto m=compile(c.workspace,p,"@principal");if(m.error||m.blocks.empty())throw Error("Manuscrito vazio ou com erros de compilação.");
    auto fmt=text::fold(a.get("formato","org"));if(fmt=="latex")fmt="tex";if(fmt=="odf")fmt="odt";if(fmt!="org"&&fmt!="tex"&&fmt!="pdf"&&fmt!="txt"&&fmt!="odt"&&fmt!="docx"&&fmt!="html")throw Error("Formato: org, tex, pdf, txt, odt, docx ou html.");
    auto dir=safe(c.workspace,p,"Scriptorium/Exportacoes"),dest="Scriptorium/Exportacoes/manuscrito."+fmt,target=safe(c.workspace,p,dest);
    if(files::exists(target)&&!a.has("confirmar"))throw Error("Exportação já existe. Use --confirmar.");
    files::make_directories(dir);std::string out="#+TITLE: "+m.title+"\n\n";bool cite=false;
    static const std::regex citation_rx(R"((\[cite:[^\]]+\])|@([A-Za-z0-9_.:/-]+))");
    auto normalize_citations=[&](const std::string& content){
        std::string r;size_t pos=0;
        for(std::sregex_iterator it(content.begin(),content.end(),citation_rx),end;it!=end;++it){
            auto v=*it;size_t at=v.position();r+=content.substr(pos,at-pos);pos=at+v.length();
            if(v[1].matched){r+=v.str();cite=true;continue;}
            if(at&&((content[at-1]>='a'&&content[at-1]<='z')||(content[at-1]>='A'&&content[at-1]<='Z')||(content[at-1]>='0'&&content[at-1]<='9'))){r+=v.str();continue;}
            auto key=v[2].str();std::string suffix;
            while(!key.empty()&&(key.back()=='.'||key.back()==':')&&std::none_of(m.citations.begin(),m.citations.end(),[&](auto& ref){return ref.key==key;})){suffix=key.back()+suffix;key.pop_back();}
            r+="[cite:@"+key+"]"+suffix;cite=true;
        }
        r+=content.substr(pos);return r;
    };
    for(auto& b:m.blocks){if(b.kind==Kind::Figure){auto& f=b.figure;out+="#+CAPTION: "+normalize_citations(f.caption)+(f.source.empty()?"":" ("+normalize_citations(f.source)+")")+"\n#+LABEL: "+f.id+"\n[[file:"+files::relative(dir,safe(c.workspace,p,f.path))+"]]\n\n";continue;}
        auto content=b.content;if(b.kind==Kind::Text||b.kind==Kind::Heading){content=normalize_citations(content);
        for(auto& f:m.blocks)if(f.kind==Kind::Figure){auto marker="[["+f.figure.id+"]]";size_t i=0;while((i=content.find(marker,i))!=content.npos){auto rep="Figura "+figure_number(f.figure.number);content.replace(i,marker.size(),rep);i+=rep.size();}}}
        out+=(b.kind==Kind::Heading?text::repeat("*",std::max(1,b.heading_level))+" ":"")+content+"\n\n";}
    if(fmt=="org"){files::write_atomic(target,out);record_change(c,"Scriptorium: exportar manuscrito",{dest});return changed("Exportação: "+dest);}
    auto pandoc=process::which("pandoc");if(pandoc.empty())throw Error("Instale pandoc para exportar neste formato.");
    auto norm=a.get("norma",c.workspace.project(p).citation);std::string csl;
    if(!norm.empty()){std::string id=norm;for(auto& [label,key]:bib::installed_styles(base))if(text::plain(label)==text::plain(norm)||key==norm)id=key;auto candidate=safe(c.workspace,p,"Bibliotheca/Estilos/"+id+".csl");if(files::is_file(candidate))csl=candidate;else if(cite)throw Error("Instale o estilo CSL antes de exportar: "+norm);}
    auto tmp=dir+"/.exportacao-XXXXXX";std::vector<char> temp(tmp.begin(),tmp.end());temp.push_back(0);if(!mkdtemp(temp.data()))throw Error("Não foi possível criar área temporária de exportação.");std::string work=temp.data();
    struct Cleanup{std::string path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{work};
    auto output=work+"/manuscrito."+fmt;std::vector<std::string> cmd{pandoc,"--from=org","--standalone","--output="+output,"--resource-path="+dir+":"+base};
    if(fmt=="tex")cmd.push_back("--to=latex");else if(fmt=="txt")cmd.push_back("--to=plain");
    if(cite){auto bibfile=safe(c.workspace,p,"Bibliotheca/referencias.bib");if(!files::is_file(bibfile))throw Error("Bibliografia ausente.");cmd.push_back("--citeproc");cmd.push_back("--fail-if-warnings");cmd.push_back("--bibliography="+bibfile);if(!csl.empty())cmd.push_back("--csl="+csl);}
    if(fmt=="pdf"||fmt=="tex"){cmd.push_back("-V");cmd.push_back("papersize:a4");auto n=text::plain(norm);if(n=="abnt"||n=="associacao-brasileira-de-normas-tecnicas"){for(auto v:{"geometry:top=3cm,bottom=2cm,left=3cm,right=2cm","fontsize:12pt","linestretch:1.5"}){cmd.push_back("-V");cmd.push_back(v);}}else if(n=="apa"){for(auto v:{"geometry:margin=1in","fontsize:12pt","linestretch:2"}){cmd.push_back("-V");cmd.push_back(v);}}}
    if(a.has("modelo")){if(fmt!="odt"&&fmt!="docx")throw Error("Modelo externo: use ODT ou DOCX.");auto model=safe(c.workspace,p,a.get("modelo"));if(!files::is_file(model))throw Error("Modelo ausente.");cmd.push_back("--reference-doc="+model);}
    auto res=process::capture(cmd,{},out,120000,dir);if(res.code!=0||!files::is_file(output))throw Error("Falha na exportação Pandoc: "+text::clip(res.err.empty()?res.out:res.err,300));std::filesystem::rename(output,target);record_change(c,"Scriptorium: exportar manuscrito",{dest});return changed("Exportação: "+dest);
}
}
std::vector<Command> manuscript_commands(){return {
    {"scriptorium novas","","<título> ...","Cria vários arquivos independentes de redação",{},Scope::Everywhere,[](Context& c,const Arguments& a){auto p=c.need_project();std::set<std::string> used;std::vector<std::pair<std::string,std::string>> create;for(auto& t:a.words){auto title=single_line(t,"Título"),path=section_path(title,"");if(!manuscript_path(path)||files::stem(path).empty()||!used.insert(path).second||files::exists(safe(c.workspace,p,path)))throw Error("Identificador repetido ou inválido: "+path);create.emplace_back(path,title);}if(create.empty())throw Error("Informe títulos.");auto sections=composition(c.workspace,p);save_order(c,sections);std::vector<std::string> paths;for(auto& [path,title]:create){files::write_new(safe(c.workspace,p,path),"#+TITLE: "+title+"\n\n");paths.push_back(path);}record_change(c,"Scriptorium: criar arquivos de redação",paths);return changed(text::count(paths.size(),"arquivo criado","arquivos criados"));}},
    {"scriptorium compoe","","<arquivo>","Altera a composição sem modificar os textos",{{"acao","","<ação>","incluir, excluir, subir ou descer"}},Scope::Everywhere,[](Context& c,const Arguments& a){auto v=composition(c.workspace,c.need_project());auto it=std::find_if(v.begin(),v.end(),[&](auto& s){return s.path==a.word(0);});if(it==v.end())throw Error("Arquivo não encontrado.");auto action=a.get("acao");if(action=="incluir"){if(it->missing)throw Error("Arquivo ausente.");it->included=true;}else if(action=="excluir")it->included=false;else if(action=="subir"||action=="descer"){if(!it->included)throw Error("Inclua o arquivo primeiro.");int i=it-v.begin(),step=action=="subir"?-1:1,j=i+step;while(j>=0&&j<int(v.size())&&!v[j].included)j+=step;if(j>=0&&j<int(v.size()))std::swap(v[i],v[j]);}else throw Error("Ação inválida.");save_order(c,v);return changed("Composição atualizada.");}},
    {"scriptorium composicao lista","","","Lista arquivos e ordem do manuscrito",{},Scope::Everywhere,[](Context& c,const Arguments&){Result r;r.heads={"Arquivo","Título","Inclusão"};r.json=Json::array();for(auto& s:composition(c.workspace,c.need_project())){r.rows.push_back({s.path,s.title,s.included?"sim":"não"});r.json.push(Json::object().set("arquivo",s.path).set("titulo",s.title).set("incluido",s.included).set("ausente",s.missing));}return r;}},
    {"scriptorium biblioteca","","","Lista materiais reutilizáveis por tipo",{{"tipo","","<tipo>","categoria de material"}},Scope::Everywhere,[](Context& c,const Arguments& a){Result r;r.heads={"Tipo","Identificador","Título","Arquivo"};r.json=Json::array();for(auto& m:library(c.workspace,c.need_project()))if(!a.has("tipo")||text::plain(m.type)==text::plain(a.get("tipo"))){r.rows.push_back({m.type,m.id,m.title,m.path});r.json.push(Json::object().set("tipo",m.type).set("id",m.id).set("titulo",m.title).set("arquivo",m.path).set("insercao",m.insertion));}return r;}},
    {"scriptorium inserir","","<arquivo> <id>","Insere material em linha e coluna de um arquivo salvo",{{"linha","","<n|fim>","linha de origem; fim por padrão"},{"coluna","","<n>","coluna em bytes, a partir de 1"}},Scope::Everywhere,[](Context& c,const Arguments& a){auto p=c.need_project(),path=a.word(0);if(!manuscript_path(path))throw Error("Informe um arquivo Org de redação.");auto f=safe(c.workspace,p,path);if(!files::is_file(f))throw Error("Arquivo ausente.");auto raw=files::read(f);auto ls=library(c.workspace,p);auto it=std::find_if(ls.begin(),ls.end(),[&](auto& m){return m.id==a.word(1);});if(it==ls.end())throw Error("Material indisponível.");size_t pos=raw.size();if(a.get("linha","fim")!="fim"){int line=integer(a.get("linha"),-1),col=integer(a.get("coluna","1"),-1);if(line<1||col<1)throw Error("Posição inválida.");pos=0;for(int i=1;i<line;++i){auto n=raw.find('\n',pos);if(n==raw.npos)throw Error("Linha fora do arquivo.");pos=n+1;}auto end=raw.find('\n',pos);if(end==raw.npos)end=raw.size();if(size_t(col-1)>end-pos)throw Error("Coluna fora da linha.");pos+=col-1;if(pos<raw.size()&&(static_cast<unsigned char>(raw[pos])&0xc0)==0x80)throw Error("Coluna corta caractere UTF-8.");}auto insert=it->insertion;if(pos==raw.size()&&!raw.empty()&&raw.back()!='\n')insert="\n"+insert;raw.insert(pos,insert);files::write_atomic(f,raw);record_change(c,"Scriptorium: inserir "+it->id,{path});return changed("Material inserido: "+it->id);}},
    {"scriptorium exportar-manuscrito","","","Exporta composição principal e aplica estilo CSL",{{"formato","","<formato>","org, tex, pdf, txt, odt, docx, html"},{"norma","","<estilo>","estilo CSL instalado"},{"modelo","","<arquivo>","modelo ODT/DOCX local"},{"confirmar","","","confirma sobrescrita"}},Scope::Everywhere,export_main}
};}
}
