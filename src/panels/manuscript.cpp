#include "panels/panels.hpp"
#include "panels/common.hpp"
#include "core/scriptorium.hpp"
#include "core/bibliotheca.hpp"
#include "base/text.hpp"
#include "base/files.hpp"
#include "ui/form.hpp"
#include <algorithm>
namespace studium::panels {
namespace {
using namespace scriptorium;
bool run(App& a,std::string_view cmd,std::vector<std::string> w={},std::map<std::string,std::string,std::less<>> opts={}){for(auto& c:studium::commands())if(c.name==cmd)return a.execute(c,Arguments{std::move(w),std::move(opts)});return false;}
class Library:public Panel{
    ui::Table table;std::vector<Material> all,items;std::string path;int line,category=0;const std::vector<std::string> categories={"Citações","Figuras","Tabelas","Fórmulas","Código","Textos"};
    void select(){items.clear();table.rows.clear();for(auto& m:all)if(m.type==categories[category]){items.push_back(m);table.rows.push_back({{{m.id,Ink::Link},{m.title,Ink::Text},{m.path,Ink::Muted}}});}table.cursor=0;table.clamp();}
public:
    Library(App& a,std::string p,int l):Panel(a),path(std::move(p)),line(l){table.columns={{"Identificador",23,false,1},{"Título",0},{"Origem",25,false,2}};table.operations={{'s',"inserir"}};table.empty="Nenhum material nesta biblioteca.";refresh();}
    int code()const override{return 142;}std::string title()const override{return "Scriptorium";}std::string status()const override{return text::upper(categories[category])+" "+table.position();}
    std::string help()const override{return path.empty()?"Inserção no cursor do editor: consulte F1.":path+(line>0?":"+std::to_string(line):" · fim do arquivo");}
    std::vector<KeyHint> hints()const override{return {{"F1","?","Ajuda"},{"Tab","","Biblioteca"},{"Enter","s","Inserir"},{"F3","q","Voltar"}};}
    std::vector<std::pair<std::string,std::string>> guide()const override{return {{"Tab","alternar categorias"},{"Enter s","inserir no arquivo selecionado, na posição indicada"},{"B","abrir biblioteca a partir de um arquivo ou bloco de leitura"},{"StudiumBiblioteca","inserir no cursor real do Vim/Neovim, inclusive buffer não salvo"},{"studium-insert-material","inserir no cursor real do Emacs"},{"F3","voltar"}};}
    void refresh()override{all=library(app.workspace(),app.session().id());select();}
    void draw(Area a)override{ui::section(a,0,0,a.w(),"REDAÇÃO E MANUSCRITOS");ui::field(a,0,1,12,a.w(),"Destino",path.empty()?"Selecione um arquivo na redação":path);std::string rest=categories[category];ui::section(a,0,3,a.w(),text::upper(rest),text::count(items.size(),"material","materiais"),true);table.draw(a.sub(0,4,a.w(),a.h()-4),true,[this](int i){table.cursor=i;});}
    bool key(const Key& k)override{if(k.is(Key::Tab)){category=(category+1)%categories.size();select();return true;}auto r=table.handle(k);if((r.activated||!r.run.empty())&&!items.empty()){if(path.empty())app.say(Tone::Info,"Abra a biblioteca com B na redação ou use a integração do editor.");else {auto id=items[table.cursor].id;if(run(app,"scriptorium inserir",{path,id},{{"linha",line>0?std::to_string(line):"fim"}}))app.back();}return true;}return r.handled;}
};
class Composition:public Panel{
    ui::Table table;std::vector<Section> sections;
public:
    Composition(App& a):Panel(a){table.columns={{"Ordem",8,true},{"Arquivo",23,false,1},{"Título",0},{"Situação",14}};table.operations={{'i',"incluir"},{'r',"excluir da composição",true},{'u',"subir"},{'b',"descer"},{'e',"editar"}};table.empty="Nenhum arquivo. Tecle n para criar.";refresh();}
    int code()const override{return 143;}std::string title()const override{return "Scriptorium";}std::string status()const override{return "COMPOSIÇÃO "+table.position();}std::string help()const override{return table.pending_text();}
    std::vector<KeyHint> hints()const override{return {{"F1","?","Ajuda"},{"i","","Incluir"},{"r","","Excluir"},{"u/b","","Ordenar"},{"Enter","","Ler"},{"x","","Exportar"},{"F3","q","Voltar"}};}
    std::vector<std::pair<std::string,std::string>> guide()const override{return {{"i","incluir arquivo no manuscrito"},{"r Enter","retirar da composição sem excluir o arquivo"},{"u b","subir ou descer arquivo incluído"},{"Enter","ler composição principal"},{"F4 e","editar arquivo escolhido"},{"n","criar arquivo"},{"x","exportar manuscrito"},{"F3","voltar"}};}
    void refresh()override{sections=composition(app.workspace(),app.session().id());table.rows.clear();int rank=0;for(auto& s:sections)table.rows.push_back({{{s.included?std::to_string(++rank):"—",Ink::Muted},{files::name(s.path),Ink::Link},{s.title,Ink::Text},{s.missing?"ausente":s.included?"incluído":"independente",s.missing?Ink::Alert:s.included?Ink::Good:Ink::Muted}}});table.clamp();}
    void draw(Area a)override{ui::section(a,0,0,a.w(),"REDAÇÃO E MANUSCRITOS");ui::section(a,0,2,a.w(),"COMPOSIÇÃO PRINCIPAL",text::count(sections.size(),"arquivo","arquivos"),true);table.draw(a.sub(0,3,a.w(),a.h()-3),true,[this](int i){table.cursor=i;});}
    bool key(const Key& k)override{if(k.is(U'n')||k.is(Key::F2)){app.open(scriptorium_new(app));return true;}if(k.is(U'x')){app.open(scriptorium_export(app));return true;}auto r=table.handle(k.is(Key::F4)?Key::of(U'e'):k);if(r.activated){app.open(scriptorium_reader(app,"@principal"));return true;}std::vector<std::pair<std::string,char>> ops;for(auto [i,o]:r.run)if(i>=0&&i<int(sections.size()))ops.emplace_back(sections[i].path,o);for(auto& [p,o]:ops){if(o=='e')app.edit(p,1);else{run(app,"scriptorium compoe",{p},{{"acao",o=='i'?"incluir":o=='r'?"excluir":o=='u'?"subir":"descer"}});for(size_t i=0;i<sections.size();++i)if(sections[i].path==p)table.cursor=i;}}return r.handled;}
};
class Export:public Panel{
    ui::Form form;
public:
    Export(App& a):Panel(a){auto field=[&](std::string k,std::string l,std::string h){ui::FormField f;f.key=k;f.label=l;f.help=h;form.fields.push_back(f);};field("format","Formato","Selecione com as setas.");form.fields.back().kind=ui::FormField::Choice;form.fields.back().options={{"org","Org"},{"tex","LaTeX"},{"pdf","PDF"},{"txt","Texto puro"},{"odt","OpenDocument"},{"docx","DOCX"},{"html","HTML"}};field("style","Norma CSL","Estilo instalado na Bibliotheca; Org mantém as citações.");form.fields.back().kind=ui::FormField::Choice;form.fields.back().options={{"","Padrão do projeto"}};for(auto& [name,id]:bib::installed_styles(app.session().root))form.fields.back().options.push_back({id,name});field("model","Modelo","Modelo ODT/DOCX relativo ao projeto, opcional.");field("overwrite","Sobrescrever","Autoriza substituir uma exportação anterior.");form.fields.back().kind=ui::FormField::Toggle;}
    int code()const override{return 146;}std::string title()const override{return "Scriptorium";}bool typing()const override{return true;}std::string status()const override{return "EXPORTAÇÃO";}std::string help()const override{return form.error().empty()?form.help():form.error();}
    std::vector<KeyHint> hints()const override{return {{"F1","?","Ajuda"},{"Ctrl+S","","Exportar"},{"Tab","","Campo"},{"F3","q","Voltar"}};}
    std::vector<std::pair<std::string,std::string>> guide()const override{return {{"Tab","próximo campo"},{"Setas","escolher formato e estilo"},{"Ctrl+S","exportar composição principal"},{"Norma","CSL para bibliografia; modelos ODT/DOCX para estilos de página"},{"PDF","requer Pandoc e mecanismo LaTeX"},{"F3","voltar"}};}
    void draw(Area a)override{ui::section(a,0,0,a.w(),"REDAÇÃO E MANUSCRITOS");ui::section(a,0,2,a.w(),"EXPORTAÇÃO DO MANUSCRITO",{},true);form.draw(a.sub(0,3,a.w(),a.h()-3));}
    bool key(const Key& k)override{auto e=form.handle(k);if(e==ui::Form::Event::Cancel){app.back();return true;}if(e==ui::Form::Event::Submit){std::map<std::string,std::string,std::less<>> opts{{"formato",form.value("format")}};if(!form.value("style").empty())opts["norma"]=form.value("style");if(!form.value("model").empty())opts["modelo"]=form.value("model");if(form.value("overwrite")=="sim")opts["confirmar"]="sim";run(app,"scriptorium exportar-manuscrito",{},opts);return true;}return e==ui::Form::Event::Handled;}
};
}
Made scriptorium_library(App& a,std::string p,int l){return std::make_unique<Library>(a,std::move(p),l);}
Made scriptorium_composition(App& a){return std::make_unique<Composition>(a);}
Made scriptorium_export(App& a){return std::make_unique<Export>(a);}
}
