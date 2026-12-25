#include "core/catalog.hpp"

#include "base/files.hpp"
#include "base/text.hpp"

namespace studium {

int module_index(std::string_view name) {
    const std::string wanted = text::plain(name);
    for (size_t i = 0; i < kModules.size(); ++i) {
        if (text::plain(kModules[i].name) == wanted) return static_cast<int>(i);
    }
    return -1;
}

const Template* find_template(std::string_view key) {
    const std::string wanted = text::plain(key);
    for (const Template& t : kTemplates)
        if (t.key == wanted) return &t;
    return nullptr;
}

const std::vector<Nature>& natures() {
    static const std::vector<Nature> all = {
        {"tcc",
         "Trabalho de conclusão de curso",
         "Entrega do TCC",
         {{"Revisão bibliográfica", 25},
          {"Metodologia definida", 40},
          {"Experimentos concluídos", 65},
          {"Primeira versão completa", 80},
          {"Revisão da orientação", 90}}},
        {"iniciacao",
         "Iniciação científica",
         "Relatório final",
         {{"Plano e revisão bibliográfica", 25},
          {"Relatório parcial", 50},
          {"Coleta e análise", 75},
          {"Versão para revisão", 90}}},
        {"monografia",
         "Monografia de especialização",
         "Entrega da monografia",
         {{"Revisão bibliográfica", 30},
          {"Metodologia definida", 45},
          {"Primeira versão completa", 78},
          {"Revisão da orientação", 90}}},
        {"dissertacao",
         "Dissertação de mestrado",
         "Depósito da dissertação",
         {{"Revisão bibliográfica", 20},
          {"Exame de qualificação", 45},
          {"Coleta e análise", 70},
          {"Redação completa", 85},
          {"Revisão final", 94}}},
        {"tese",
         "Tese de doutorado",
         "Depósito da tese",
         {{"Revisão bibliográfica", 15},
          {"Projeto aprovado", 25},
          {"Exame de qualificação", 50},
          {"Análise dos resultados", 72},
          {"Redação completa", 88},
          {"Revisão final", 95}}},
        {"artigo",
         "Artigo científico",
         "Submissão do artigo",
         {{"Revisão bibliográfica", 20},
          {"Resultados consolidados", 50},
          {"Manuscrito completo", 75},
          {"Revisão dos coautores", 88}}},
        {"relatorio",
         "Relatório técnico",
         "Entrega do relatório",
         {{"Estrutura definida", 20}, {"Dados reunidos", 50}, {"Rascunho completo", 75}, {"Revisão", 90}}},
        {"livre", "Projeto de estudo", "Entrega final", {}},
    };
    return all;
}

const Nature& research_plan() {
    static const Nature plan{"",
                             "Pesquisa",
                             "Entrega final",
                             {{"Revisão bibliográfica", 25},
                              {"Metodologia definida", 40},
                              {"Resultados consolidados", 75},
                              {"Revisão final", 90}}};
    return plan;
}

std::string Nature::brief() const { return key == "tcc" ? "TCC" : std::string(label.substr(0, label.find(' '))); }

const Nature* find_nature(std::string_view key) {
    const std::string wanted = text::plain(text::trim(key));
    if (wanted.empty()) return nullptr;
    for (const Nature& n : natures())
        if (n.key == wanted) return &n;
    for (const Nature& n : natures()) {
        if (text::starts_with(n.key, wanted) || text::starts_with(text::plain(n.label), wanted)) return &n;
    }
    return nullptr;
}

bool is_text(std::string_view path) {
    const std::string e = files::extension(path);
    if (e == ".tex" || e == ".markdown") return true;
    for (const std::string_view known : kTextExtensions)
        if (e == known) return true;
    return false;
}

}  // namespace studium
