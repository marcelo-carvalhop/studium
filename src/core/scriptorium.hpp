#pragma once
#include "app/commands.hpp"
#include <set>
namespace studium::scriptorium {
enum class Kind { Text, Heading, Table, Formula, Code, Figure, Error };
struct Source { std::string path; int line=1; };
struct Figure { std::string id, caption, path, source, format; int width=0,height=0,lines=10,number=0; uintmax_t bytes=0; bool missing=false,duplicate=false; };
struct Block {
    Kind kind=Kind::Text; Source origin; std::string content; Figure figure;
    int words=0, rows=0, cols=0, heading_level=0; std::string key;
};
struct Manuscript {
    std::string path,title; int order=0,words=0,figures=0; bool error=false;
    std::vector<Block> blocks; std::vector<Reference> citations;
};
struct Piece { size_t block=0; int part=0; std::string content, key; int weight=0; Source origin; };
using Page=std::vector<Piece>;
struct Format { std::string name="A4"; int words=420, lines=35; };
struct Progress { std::string format="A4",anchor; int index=0; std::set<std::string> done; };
struct Section {std::string path,title;bool included=false,missing=false;};
struct Material {std::string id,type,title,path,insertion;};
std::vector<Section> composition(const Workspace&,const std::string&);
std::vector<Material> library(const Workspace&,const std::string&);
std::vector<Command> manuscript_commands();
bool manuscript_path(std::string_view path);
std::vector<Manuscript> list(const Workspace&,const std::string&);
Manuscript compile(const Workspace&,const std::string&,const std::string&);
Format format(const Workspace&,const std::string&,std::string name={});
std::vector<Page> paginate(const Manuscript&,const Format&);
Progress progress(const Workspace&,const std::string&,const std::string&);
int locate(const std::vector<Page>&,const Progress&);
std::string citation(const Manuscript&,std::string_view key);
std::string figure_number(int n);
std::string section_path(std::string_view title,std::string_view id);
std::vector<Command> commands();
}
