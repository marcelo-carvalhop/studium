#include "check.hpp"
#include "fixture.hpp"
#include "core/scriptorium.hpp"
using namespace studium;
using namespace studium::scriptorium;
using fixture::Space;
using fixture::Screen;
namespace {
Result cmd(Space& s,std::string_view name,std::vector<std::string> words={},std::map<std::string,std::string,std::less<>> options={}){
    Context c{s.ws,"tcc",false};for(auto& x:studium::commands())if(x.name==name)return x.run(c,Arguments{words,options});throw Error("Comando não encontrado");
}
const std::string file="Scriptorium/artigo.org";
void seed(Space& s){
    s.simple();auto root=s.ws.project_path("tcc");
    files::make_directories(root+"/Scriptorium/figuras");
    std::string png("\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR\0\0\x07\x80\0\0\x04\x38",24);
    files::write_new(root+"/Scriptorium/figuras/rede.png",png);
    files::write_new(root+"/Scriptorium/figuras/rede.svg","<svg viewBox='0 0 900 600'></svg>");
    files::write_new(root+"/Notae/tabelas.org","#+NAME: dados\n| A | B |\n|---+---|\n| 1 | 2 |\n\n#+BEGIN_COMMENT\nSEGREDO\n#+END_COMMENT\n");
    files::write_new(root+"/"+file,"#+TITLE: Artigo\n#+TAGS: interna\n#+STATUS: privado\n\nIntrodução @silva2024. Ver [[fig:rede]].\n\n#+TRANSCLUIR: Notae/tabelas.org#dados\n\n#+CAPTION: Rede\n#+LABEL: fig:rede\n#+ATTR_STUDIUM: :caderno-linhas 8 :fonte @silva2024\n[[file:figuras/rede.png]]\n\n#+LABEL: fig:svg\n[[file:figuras/rede.svg]]\n\n#+BEGIN_SRC python\n    print(42)\n#+END_SRC\n\n* Interno :noexport:\nNão publicar.\n* Discussão\nConclusão.\n");
}
}
TEST(compilacao_figuras_e_privacidade){
    Space s;seed(s);
    auto m=compile(s.ws,"tcc",file);CHECK(!m.error);EQUAL(m.figures,2);
    bool table=false,png=false,svg=false,code=false;
    for(auto& b:m.blocks){
        CHECK(b.content.find("SEGREDO")==std::string::npos);CHECK(b.content.find("Não publicar")==std::string::npos);
        if(b.kind==Kind::Table){table=true;EQUAL(b.rows,2);EQUAL(b.cols,2);EQUAL(b.origin.path,std::string("Notae/tabelas.org"));EQUAL(b.origin.line,2);}
        if(b.kind==Kind::Figure&&b.figure.format=="PNG"){png=true;EQUAL(b.figure.width,1920);EQUAL(b.figure.height,1080);EQUAL(b.figure.lines,8);}
        if(b.kind==Kind::Figure&&b.figure.format=="SVG"){svg=true;EQUAL(b.figure.width,900);EQUAL(b.figure.height,600);}
        if(b.kind==Kind::Code){code=true;CHECK(b.content.find("    print")!=std::string::npos);}
    }CHECK(table&&png&&svg&&code);
    cmd(s,"scriptorium exportar",{file});
    auto out=files::read(s.ws.project_path("tcc")+"/Scriptorium/Exportacoes/artigo.org");
    CHECK(out.find("SEGREDO")==std::string::npos);CHECK(out.find("#+TAGS")==std::string::npos);CHECK(out.find("../figuras/rede.png")!=std::string::npos);
}
TEST(paginacao_persistencia_e_retomada){
    Space s;seed(s);auto m=compile(s.ws,"tcc",file);auto pages=paginate(m,{"B5",28,4});CHECK(pages.size()>1);
    for(auto& page:pages){int total=0;for(auto& b:page)total+=b.weight;CHECK(total<=28);}
    cmd(s,"scriptorium transcricao",{file},{{"caderno","B5"}});
    auto pr=progress(s.ws,"tcc",file);EQUAL(pr.format,std::string("B5"));
    cmd(s,"scriptorium transcricao",{file},{{"acao","avancar"}});
    pr=progress(s.ws,"tcc",file);CHECK(!pr.done.empty());EQUAL(pr.index,1);
    Screen s1(s.ws,120,36,"tcc/transcricao/"+file);EQUAL(s1.code(),144);CHECK(s1.shows("TRANSCRIÇÃO B5"));
    s1.press({"v"});CHECK(progress(s.ws,"tcc",file).done.size()>=pr.done.size());
    s1.press({"m"});EQUAL(progress(s.ws,"tcc",file).format,std::string("A4"));
    Screen s2(s.ws,120,36,"tcc/Scriptorium/artigo.org");EQUAL(s2.code(),145);CHECK(s2.shows("Figura 01"));s2.press({"c"});EQUAL(s2.code(),144);
}
TEST(ciclo_ausencia_e_retirada){
    Space s;seed(s);auto root=s.ws.project_path("tcc");
    files::write_new(root+"/Scriptorium/ciclo.org","#+TRANSCLUIR: Scriptorium/ciclo.org\n");
    CHECK(compile(s.ws,"tcc","Scriptorium/ciclo.org").error);
    THROWS(cmd(s,"scriptorium exportar",{"Scriptorium/ciclo.org"}));
    files::remove_file(root+"/Scriptorium/figuras/rede.png");CHECK(compile(s.ws,"tcc",file).error);
    THROWS(cmd(s,"scriptorium remover",{file}));
    cmd(s,"scriptorium remover",{file},{{"confirmar","sim"}});CHECK(files::is_file(root+"/Scriptorium/Retiradas/artigo.org"));
    cmd(s,"scriptorium restaurar",{file});CHECK(files::is_file(root+"/"+file));
}
TEST(formulario_ordem_e_ajuda){
    Space s;seed(s);Screen screen(s.ws,120,36,"tcc/scriptorium");screen.press({"n"});EQUAL(screen.code(),141);
    screen.type("Nova seção").press({"ctrl+s"});EQUAL(screen.code(),145);
    CHECK(files::is_file(s.ws.project_path("tcc")+"/Scriptorium/nova-secao.org"));
    cmd(s,"scriptorium nova",{"Primeira"},{{"posicao","1"}});
    EQUAL(list(s.ws,"tcc").front().title,std::string("Primeira"));
    screen.press({"F1"});EQUAL(screen.code(),90);
}
TEST(bloco_nomeado_longo_e_configuracao){
    Space s;seed(s);auto root=s.ws.project_path("tcc");
    files::write_new(root+"/Notae/codigos.org","#+NAME: codigo\n#+BEGIN_SRC python\n    a = 1\n\n    b = 2\n#+END_SRC\n\n#+NAME: outro\nNão incluir.\n");
    files::write_new(root+"/Scriptorium/codigo.org","#+TRANSCLUIR: Notae/codigos.org#codigo\n");
    auto m=compile(s.ws,"tcc","Scriptorium/codigo.org");
    CHECK(!m.error);EQUAL(m.blocks.size(),size_t{1});CHECK(m.blocks[0].content.find("    b = 2")!=std::string::npos);
    CHECK(m.blocks[0].content.find("Não incluir")==std::string::npos);
    EQUAL(m.blocks[0].origin.line,2);
    files::make_directories(root+"/.studium");
    files::write_new(root+"/.studium/config","caderno=B5\nB5_palavras=300\nB5_linhas=25\n");
    auto f=format(s.ws,"tcc");EQUAL(f.name,std::string("B5"));EQUAL(f.words,300);EQUAL(f.lines,25);
    files::write_new(root+"/Notae/privada.org","#+BEGIN_COMMENT\n#+NAME: secreto\nNÃO EXPOR\n#+END_COMMENT\n");
    files::write_new(root+"/Scriptorium/privada.org","#+TRANSCLUIR: Notae/privada.org#secreto\n");
    m=compile(s.ws,"tcc","Scriptorium/privada.org");CHECK(m.error);
    for(auto& b:m.blocks)CHECK(b.content.find("NÃO EXPOR")==std::string::npos);
}
int main(int argc,char** argv){return check::run(argc,argv);}
