// Scriptorium: modelo de painel, dados em refresh(), componentes compartilhados em draw().
#include "base/text.hpp"
#include "base/files.hpp"
#include "core/scriptorium.hpp"
#include "core/notae.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/form.hpp"
#include <algorithm>
#include <regex>

namespace studium::panels {
namespace {
using namespace scriptorium;
bool run(App& app,std::string_view cmd,std::vector<std::string> words,std::map<std::string,std::string,std::less<>> opts={}){
    for(const auto& c:studium::commands())if(c.name==cmd)return app.execute(c,Arguments{std::move(words),std::move(opts)});
    return false;
}
std::string count_pages(size_t n){return text::count(long(n),"folha","folhas");}
class Catalogue : public Panel {
public:
    explicit Catalogue(App& a):Panel(a){
        table.columns={{"Ordem",7,true},{"Seção",19,false,3},{"Título",0,false,0,18},{"Palavras",10,true,1},{"A4/B5",10,true,2},{"Situação",15,false,0}};
        table.operations={{'s',"ler"},{'c',"transcrever"},{'e',"editar"},{'v',"registrar versão"},{'d',"retirar",true}};
        table.empty="Nenhuma seção. Tecle n para criar.";refresh();
    }
    int code()const override{return 140;}
    std::string title()const override{return "Scriptorium";}
    std::vector<KeyHint> hints()const override{return {{"F1","?","Ajuda"},{"F2","n","Nova"},{"Enter","s","Ler"},{"c","","Transcrever"},{"F4","e","Editar"},{"F6","v","Versão"},{"M","","Composição"},{"B","","Biblioteca"},{"F3","q","Voltar"}};}
    std::vector<std::pair<std::string,std::string>> guide()const override{return {{"s  Enter","ler a seção compilada"},{"c","retomar sessão de transcrição"},{"e  F4","editar arquivo Org"},{"v  F6","registrar versão da seção"},{"d  Enter","retirar a seção; restaurar com scriptorium restaurar"},{"n  F2","criar seção"},{"P","abrir os demais arquivos e diretórios"},{"x","exportar manuscrito principal"},{"M","organizar composição principal"},{"B","biblioteca de materiais para arquivo selecionado"},{"N","criar vários arquivos independentes"}};}
    std::string status()const override{return "SEÇÕES "+table.position();}
    std::string help()const override{auto p=table.pending_text();return !p.empty()?p:!mirror.empty()?mirror:docs.empty()?"":docs[table.cursor].path;}
    void refresh()override{
        auto p=app.session().id();mirror=notae::mirror_notice(app.workspace(),p);docs=scriptorium::list(app.workspace(),p);table.rows.clear();long words=0,figs=0,a4=0,b5=0,done=0,total=0;int ordinal=0;
        for(auto& m:docs){
            auto a=paginate(m,format(app.workspace(),p,"A4")),b=paginate(m,format(app.workspace(),p,"B5"));auto pr=progress(app.workspace(),p,m.path);const auto& pages=pr.format=="B5"?b:a;
            long d=0,t=0;for(auto& f:pages)for(auto& part:f){++t;if(pr.done.count(part.key))++d;}
            words+=m.words;figs+=m.figures;a4+=a.size();b5+=b.size();done+=d;total+=t;
            auto s=m.error?ui::Value{"revisar",Ink::Alert}:t&&d==t?ui::Value{"transcrita",Ink::Good}:d?ui::Value{"em cópia",Ink::Record}:ui::Value{"em redação",Ink::Label};
            table.rows.push_back({{{std::to_string(++ordinal),Ink::Muted},{files::stem(m.path),Ink::Link},{m.title,Ink::Text},{number(m.words),Ink::Text},{std::to_string(a.size())+"/"+std::to_string(b.size()),Ink::Muted},s}});
        }
        summary=text::count(words,"palavra","palavras")+" · "+text::count(figs,"figura","figuras");sheets="A4: "+count_pages(a4)+" · B5: "+count_pages(b5);
        copied=std::to_string(done)+" de "+text::count(total,"bloco","blocos");table.clamp();
    }
    void draw(Area a)override{
        ui::section(a,0,0,a.w(),"REDAÇÃO E MANUSCRITOS");
        ui::field(a,0,1,15,a.w(),"Volume",summary);
        ui::field(a,0,2,15,a.w(),"Estimativa",sheets);
        ui::field(a,0,3,15,a.w(),"Transcrição",copied);
        ui::section(a,0,5,a.w(),"ESTRUTURA DO MANUSCRITO",text::count(docs.size(),"seção","seções"),true);
        table.draw(a.sub(0,6,a.w(),a.h()-6),true,[this](int row){table.cursor=row;});
    }
    bool key(const Key& k)override{
        if(k.is(Key::F2)||k.is(U'n')){app.open(scriptorium_new(app));return true;}
        if(k.is(U'P')){app.open(module(app,3,"Scriptorium"));return true;}
        if(k.is(U'M')){app.open(scriptorium_composition(app));return true;}
        if(k.is(U'B')){app.open(scriptorium_library(app,docs.empty()?"":docs[table.cursor].path));return true;}
        if(k.is(U'N')){app.ask("scriptorium novas ");return true;}
        if(k.is(U'x')){app.open(scriptorium_export(app));return true;}
        auto r=table.handle(k.is(Key::F4)?Key::of(U'e'):k.is(Key::F6)?Key::of(U'v'):k);
        if(r.activated&&!docs.empty()){app.open(scriptorium_reader(app,docs[table.cursor].path));return true;}
        // Snapshot paths before refresh invalidates the table model.
        std::vector<std::pair<std::string,char>> ops;for(auto [i,op]:r.run)if(i>=0&&i<int(docs.size()))ops.emplace_back(docs[i].path,op);
        for(auto& [p,op]:ops){
            if(op=='s')app.open(scriptorium_reader(app,p));
            else if(op=='c')app.open(scriptorium_reader(app,p,true));
            else if(op=='e')app.edit(p,1);
            else if(op=='v')run(app,"scriptorium versao",{p});
            else if(op=='d')run(app,"scriptorium remover",{p},{{"confirmar","sim"}});
        }return r.handled;
    }
private:
    std::vector<Manuscript> docs;ui::Table table;std::string summary,sheets,copied,mirror;
};
class NewSection : public Panel {
public:
    explicit NewSection(App& a):Panel(a){
        form.label_width=20;
        auto add=[&](std::string key,std::string label,int width,std::string help){ui::FormField f;f.key=std::move(key);f.label=std::move(label);f.width=width;f.help=std::move(help);form.fields.push_back(std::move(f));};
        add("title","Título",54,"Título da seção do manuscrito.");
        add("id","Identificador",36,"Em branco, deriva do título.");
        add("order","Posição",10,"Ordem numérica; 0 acrescenta ao fim.");
        form.set("order","0");
        for(int i:{0,1})form.fields[i].echo=[](const ui::Form& f){return std::pair{f.value("title").empty()&&f.value("id").empty()?std::string{}:section_path(f.value("title"),f.value("id")),Ink::Muted};};
    }
    int code()const override{return 141;}
    std::string title()const override{return "Scriptorium";}
    bool typing()const override{return true;}
    std::vector<KeyHint> hints()const override{return {{"F1","?","Ajuda"},{"Ctrl+S","","Criar"},{"Tab","","Campo"},{"F3","q","Voltar"}};}
    std::vector<std::pair<std::string,std::string>> guide()const override{return {{"Tab","próximo campo"},{"Ctrl+S","criar seção e registrar versão"},{"F3","cancelar criação"},{"Posição","ordem numérica; empates pelo nome do arquivo"}};}
    std::string status()const override{return "NOVA SEÇÃO";}
    std::string help()const override{return form.error().empty()?form.help():form.error();}
    void draw(Area a)override{ui::section(a,0,0,a.w(),"REDAÇÃO E MANUSCRITOS");ui::section(a,0,2,a.w(),"NOVA SEÇÃO",{},true);form.draw(a.sub(0,3,a.w(),a.h()-3));}
    bool key(const Key& k)override{
        auto e=form.handle(k);if(e==ui::Form::Event::Cancel){app.back();return true;}
        if(e==ui::Form::Event::Submit){if(text::trim(form.value("title")).empty()){form.fail("title","Título: obrigatório.");return true;}run(app,"scriptorium nova",{form.value("title")},{{"id",form.value("id")},{"posicao",form.value("order")}});return true;}return e==ui::Form::Event::Handled;
    }
private: ui::Form form;
};
ui::Line decorated(const Manuscript& m,const std::string& line,Ink ink,bool expanded){
    static const std::regex token(R"(\[\[fig:([^\]]+)\]\]|\[cite:@([A-Za-z0-9_.:/-]+)([^\]]*)\]|@([A-Za-z0-9_.:/-]+))");
    ui::Line out;size_t last=0;
    for(std::sregex_iterator it(line.begin(),line.end(),token),end;it!=end;++it){
        const auto& match=*it;size_t pos=match.position();if(pos>last)out.push_back({line.substr(last,pos-last),{ink}});
        std::string rendered=match.str();Ink tint=Ink::Cite;
        if(match[1].matched){tint=Ink::Alert;for(auto& b:m.blocks)if(b.kind==Kind::Figure&&b.figure.id=="fig:"+match[1].str()){rendered="Figura "+figure_number(b.figure.number);tint=Ink::Link;break;}}
        else if(expanded){auto key=match[2].matched?match[2].str():match[4].str();rendered=citation(m,key);if(match[2].matched&&!text::trim(match[3].str()).empty())rendered+=", "+text::trim(match[3].str());}
        out.push_back({rendered,{tint}});last=pos+match.length();
    }
    if(last<line.size())out.push_back({line.substr(last),{ink}});return out;
}
class ManuscriptPanel : public Panel {
public:
    ManuscriptPanel(App& a,std::string p,bool transcribe,int line):Panel(a),path(std::move(p)),trans(transcribe),initial_line(line){refresh();}
    int code()const override{return trans?144:145;}
    std::string title()const override{return "Scriptorium";}
    std::vector<KeyHint> hints()const override{
        if(trans)return {{"F1","?","Ajuda"},{"j","","Avançar"},{"k","","Recuar"},{"v","","Concluir folha"},{"m","","A4/B5"},{"F4","e","Editar"},{"o","","Figura"},{"F3","q","Voltar"}};
        return {{"F1","?","Ajuda"},{"j","","Bloco seguinte"},{"k","","Anterior"},{"c","","Transcrever"},{"F4","e","Editar"},{"o","","Figura"},{"F3","q","Voltar"}};
    }
    std::vector<std::pair<std::string,std::string>> guide()const override{
        if(trans)return {{"Espaço  j","avançar e gravar progresso"},{"k","recuar bloco"},{"v","concluir folha e avançar"},{"[  ]","folha anterior ou seguinte"},{"m","alternar A4 e B5"},{"F4  e","editar arquivo e linha do bloco"},{"o","abrir figura em segundo plano"},{"F7  F8","rolar conteúdo da folha"},{"F3","voltar"}};
        return {{"j  k","mover foco entre blocos"},{"F7  F8","rolar leitura"},{"c","transcrever a partir do bloco ativo"},{"F4  e","editar arquivo e linha do bloco"},{"o","abrir figura em segundo plano"},{"x","exportar compilação"},{"B","inserir material antes do bloco em foco"}};
    }
    std::string status()const override{
        if(!trans)return "LEITURA "+std::to_string(model.blocks.empty()?0:focus+1)+"/"+std::to_string(model.blocks.size());
        return "TRANSCRIÇÃO "+fmt.name+" · FOLHA "+figure_number(pages.empty()?0:page+1)+"/"+figure_number(pages.size())+" · BLOCO "+std::to_string(pages.empty()?0:local+1)+"/"+std::to_string(pages.empty()?0:pages[page].size());
    }
    std::string help()const override{return message;}
    void refresh()override{
        auto p=app.session().id();std::string oldkey;if(!trans&&focus<int(model.blocks.size()))oldkey=model.blocks[focus].key;
        model=compile(app.workspace(),p,path);pr=progress(app.workspace(),p,path);fmt=format(app.workspace(),p,pr.format);
        if(trans){pages=paginate(model,fmt);int pos=locate(pages,pr);page=0;local=pos;while(page+1<int(pages.size())&&local>=int(pages[page].size()))local-=int(pages[page++].size());}
        else{
            if(!oldkey.empty())for(size_t i=0;i<model.blocks.size();++i)if(model.blocks[i].key==oldkey){focus=int(i);break;}
            if(initial_line>0){for(size_t i=0;i<model.blocks.size();++i)if(model.blocks[i].origin.path==path&&model.blocks[i].origin.line<=initial_line)focus=int(i);initial_line=0;}
            focus=std::clamp(focus,0,std::max(0,int(model.blocks.size())-1));
        }
        prepare();
    }
    void draw(Area a)override{
        ui::section(a,0,0,a.w(),trans?"SESSÃO DE TRANSCRIÇÃO":"REDAÇÃO E MANUSCRITOS");
        ui::field(a,0,1,12,a.w(),"Seção",model.title);
        ui::section(a,0,3,a.w(),trans?"FOLHA VIRTUAL":"TEXTO COMPILADO",trans?leaf_status: text::count(model.words,"palavra","palavras"),true);
        if(trans&&leaf_done)ui::field(a,0,2,12,a.w(),"Situação","folha concluída",Ink::Good);
        pager.draw(a.sub(0,4,std::min(a.w(),ui::kReadingWidth),a.h()-4));
    }
    bool key(const Key& k)override{
        if(k.is(U'e')||k.is(Key::F4)){if(auto s=source())app.edit(s->path,s->line);return true;}
        if(k.is(U'o')){if(auto b=current();b&&b->kind==Kind::Figure)run(app,"scriptorium figura",{path,std::to_string(b->figure.number)});else app.say(Tone::Info,"Posicione o foco sobre uma figura.");return true;}
        if(k.is(U'B')){auto s=source();if(s&&manuscript_path(s->path))app.open(scriptorium_library(app,s->path,s->line));else app.say(Tone::Info,"Selecione um bloco de arquivo de redação.");return true;}
        if(k.is(U'x')){if(path=="@principal")app.open(scriptorium_export(app));else run(app,"scriptorium exportar",{path});return true;}
        if(trans){
            std::string action;
            if(k.is(U'j')||k.is(U' ')||k.is(Key::Down))action="avancar";
            else if(k.is(U'k')||k.is(Key::Up))action="recuar";
            else if(k.is(U'v'))action="concluir";
            else if(k.is(U'['))action="anterior";
            else if(k.is(U']'))action="seguinte";
            else if(k.is(U'm'))action="alternar";
            if(!action.empty()){run(app,"scriptorium transcricao",{path},{{"acao",action}});return true;}
            return pager.handle(k);
        }
        if(k.is(U'c')){if(run(app,"scriptorium transcricao",{path},{{"bloco",std::to_string(focus)},{"acao","posicionar"}}))app.open(scriptorium_reader(app,path,true));return true;}
        if(k.is(U'j')||k.is(Key::Down)||k.is(U'k')||k.is(Key::Up)){focus=std::clamp(focus+(k.is(U'j')||k.is(Key::Down)?1:-1),0,std::max(0,int(model.blocks.size())-1));prepare();return true;}
        if(pager.handle(k)){int off=pager.offset;for(size_t i=0;i<starts.size();++i)if(starts[i]<=off)focus=int(i);prepare(false);pager.offset=off;return true;}return false;
    }
private:
    const Block* current()const{if(trans){if(pages.empty())return nullptr;return &model.blocks[pages[page][local].block];}return model.blocks.empty()?nullptr:&model.blocks[focus];}
    std::optional<Source> source()const{if(trans&&!pages.empty())return pages[page][local].origin;if(auto b=current())return b->origin;return {};}
    void prepare(bool scroll=true){
        pager.lines.clear();starts.clear();int width=std::max(16,std::min(app.width()-4,ui::kReadingWidth));leaf_done=false;
        auto render=[&](const Block& b,const std::string& content,Ink ink,bool active,int part){
            starts.push_back(int(pager.lines.size()));std::vector<ui::Line> lines;
            auto append=[&](ui::Line line){auto wrap=ui::wrap_spans(line,width-2);lines.insert(lines.end(),wrap.begin(),wrap.end());};
            auto field=[&](std::string_view label,const std::string& val,Ink tint){auto fields=ui::field_lines(label,val,width-2,16);for(auto& l:fields){if(!l.empty())l.back().style.fg=tint;lines.push_back(std::move(l));}};
            if(b.kind==Kind::Figure){
                auto& f=b.figure;append({{"FIGURA "+figure_number(f.number),{Ink::Strong}},{" · "+f.id,{Ink::Link}},{" "+text::repeat(glyphs().rule,std::max(0,width-17-text::width(f.id))),{Ink::Trace}}});
                field("Legenda",f.caption,ink);if(f.duplicate)field("Identificador","Identificador de figura duplicado.",Ink::Alert);
                field("Arquivo",f.missing?"Arquivo ausente: "+f.path:f.path+" ("+(f.width&&f.height?std::to_string(f.width)+"×"+std::to_string(f.height)+" px":"dimensões não identificadas")+" · "+f.format+" · "+size_text(f.bytes)+")",f.missing?Ink::Alert:Ink::Muted);
                if(!f.source.empty()){auto s=f.source;auto sep=s.find(' ');auto ref=s.front()=='@'?citation(model,s.substr(1,sep==s.npos?s.npos:sep-1)):s;if(s.front()=='@'&&sep!=s.npos)ref+=", "+text::trim(s.substr(sep+1));field("Fonte",ref,Ink::Cite);}
                field("Espaço caderno",text::count(f.lines,"linha","linhas")+(part?" · continuação":"")+" · tecle o para abrir",ink);
                append({{text::repeat(glyphs().rule,width-2),{Ink::Trace}}});
            }else{
                if(b.kind==Kind::Table)append({{"TABELA · "+std::to_string(b.cols)+" col × "+std::to_string(b.rows)+" lin",{ink}}});
                if(b.kind==Kind::Heading)append({{content,{ink,Ink::Canvas,kBold}}});
                else if(b.kind==Kind::Error)append({{content,{Ink::Alert}}});
                else if(b.kind==Kind::Code||b.kind==Kind::Formula||b.kind==Kind::Table){
                    for(auto& line:text::lines(content)){
                        // Literal lines preserve indentation and hard-wrap at terminal width.
                        std::string segment;int used=0;
                        for(size_t pos=0;pos<line.size();){size_t start=pos;auto ch=text::decode(line,pos);if(ch=='\t'){int n=4-used%4;segment+=std::string(n,' ');used+=n;continue;}int n=text::char_width(ch);if(used+n>width-2){lines.push_back({{segment,{ink}}});segment.clear();used=0;}segment+=line.substr(start,pos-start);used+=n;}
                        lines.push_back({{segment,{ink}}});
                    }
                }else for(auto& line:text::lines(content))append(decorated(model,line,ink,trans));
            }
            for(auto& l:lines){l.insert(l.begin(),{active||b.kind==Kind::Formula||b.kind==Kind::Code?std::string(glyphs().bar)+" ":"  ",{active?Ink::Focus:ink}});pager.lines.push_back(std::move(l));}
            pager.lines.push_back({});
        };
        if(trans&&!pages.empty()){
            auto& f=pages[page];leaf_done=std::all_of(f.begin(),f.end(),[&](auto& b){return pr.done.count(b.key)>0;});
            leaf_status=fmt.name+" · "+count_pages(pages.size());
            for(size_t i=0;i<f.size();++i){auto& b=f[i];render(model.blocks[b.block],b.content,int(i)==local?Ink::Strong:pr.done.count(b.key)||int(i)<local?Ink::Muted:Ink::Label,int(i)==local,b.part);}
            if(scroll&&local<int(starts.size()))pager.show(starts[local]);
        }else if(!trans){for(size_t i=0;i<model.blocks.size();++i){auto& b=model.blocks[i];render(b,b.content,int(i)==focus?Ink::Strong:Ink::Text,int(i)==focus,0);}if(scroll&&focus<int(starts.size()))pager.show(starts[focus]);}
        if(pager.lines.empty())pager.lines.push_back({{"Nenhum conteúdo. Tecle e para editar.",{Ink::Muted}}});
        if(auto s=source())message=s->path+":"+std::to_string(s->line);else message=path;
    }
    std::string path,message,leaf_status;bool trans,leaf_done=false;int initial_line=0,focus=0,page=0,local=0;Manuscript model;Progress pr;Format fmt;std::vector<Page> pages;std::vector<int> starts;ui::Pager pager;
};
}
Made scriptorium_catalogue(App& app){return std::make_unique<Catalogue>(app);}
Made scriptorium_new(App& app){return std::make_unique<NewSection>(app);}
Made scriptorium_reader(App& app,std::string path,bool transcribe,int line){return std::make_unique<ManuscriptPanel>(app,std::move(path),transcribe,line);}
}
