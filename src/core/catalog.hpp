// Fixed vocabulary of the application: modules, templates, kinds of project, citation styles.
// New sub-applications start here: a module is one line in kModules.
#pragma once
#include <array>
#include <string>
#include <string_view>
#include <vector>

#ifndef STUDIUM_VERSION
#define STUDIUM_VERSION "1.3.0"
#endif

namespace studium {

inline constexpr std::string_view kVersion = STUDIUM_VERSION;
inline constexpr std::string_view kRelease = "Dictionarium";

struct Module {
    std::string_view name;      // directory on disk; never translated
    std::string_view label;     // what it holds, in Portuguese; always shown beside the Latin name
    std::string_view document;  // template suggested by "novo"
    std::string_view noun;      // "nota", "referência": used in counts
    std::string_view nouns;
    std::string_view description = {};  // longer form of the label, for the module's own panel when it fits
};

// The position is the shortcut (1 to 7) and the tens digit of the panel code (STU1x0).
// A label has at most 22 columns: it must fit beside the name in STU100, whole.
inline constexpr std::array<Module, 7> kModules = {{
    {"Bibliotheca", "Fontes e fichamentos", "fichamento", "documento", "documentos"},
    {"Notae", "Notas de estudo", "nota", "nota", "notas"},
    {"Investigatio", "Experimentos e dados", "experimento", "registro", "registros"},
    {"Scriptorium", "Textos em redação", "texto", "texto", "textos"},
    {"Memoria", "Revisão espaçada", "revisao", "cartão", "cartões", "Consolidação e revisão espaçada"},
    {"Agenda", "Prazos e compromissos", "reuniao", "documento", "documentos"},
    {"Praesentatio", "Comunicação científica", "progresso", "pacote", "pacotes"},
}};
int module_index(std::string_view name);  // case and accent insensitive; -1 when unknown

struct Template {
    std::string_view key;
    std::string_view folder;
    std::string_view label;
};

inline constexpr std::array<Template, 8> kTemplates = {{
    {"nota", "Notae", "Nota de estudo"},
    {"fichamento", "Bibliotheca/Fichamentos", "Fichamento bibliográfico"},
    {"hipotese", "Investigatio/Hipoteses", "Hipótese de pesquisa"},
    {"experimento", "Investigatio/Experimentos", "Registro experimental"},
    {"texto", "Scriptorium", "Rascunho de seção ou artigo"},
    {"revisao", "Memoria", "Revisão de conceitos"},
    {"reuniao", "Agenda/Reunioes", "Registro de reunião"},
    {"progresso", "Praesentatio", "Pauta de comunicação científica"},
}};
const Template* find_template(std::string_view key);

// Suggested schedule: each milestone is a percentage of the interval between start and delivery.
struct Milestone {
    std::string_view title;
    int percent;
};

struct Nature {
    std::string_view key;
    std::string_view label;
    std::string_view delivery;  // title of the final entry in the agenda
    std::vector<Milestone> plan;
    std::string brief() const;  // for narrow columns: "TCC", "Dissertação"
};

const std::vector<Nature>& natures();
const Nature* find_nature(std::string_view key);
const Nature& research_plan();

inline constexpr std::array<std::string_view, 7> kCitationStyles = {"ABNT",    "IEEE", "APA", "Vancouver",
                                                                    "Chicago", "SBC",  "ACM"};

inline constexpr std::array<std::string_view, 4> kTextExtensions = {".org", ".md", ".bib", ".txt"};
bool is_text(std::string_view path);

}  // namespace studium
