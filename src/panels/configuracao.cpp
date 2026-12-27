// STU020 Configuração geral and STU021 first run: the settings of the workspace (core/settings), the editor, the
// keys known and the protection of the folder, saved in one go.

#include <algorithm>
#include <map>
#include <set>
#include "app/editors.hpp"
#include "core/assinatura.hpp"
#include "core/copia.hpp"
#include "core/credito.hpp"
#include "core/espaco.hpp"
#include "core/lixeira.hpp"
#include "core/memoria.hpp"
#include "core/settings.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/form.hpp"
#include "core/fundacao.hpp"
#include "panels/formulario.hpp"

namespace studium::panels {

namespace {

class Settings : public FormPanel {
public:
    Settings(App& a, bool first_run) : FormPanel(a), first_(first_run) {
        form_.label_width = 22;
        if (first_) {
            first_fields();
        } else {
            all_fields();
            states();
        }
        for (const settings::Setting& s : settings::all()) {
            if (s.key == "chave") continue;  // a choice of its own, made in all_fields()
            if (const std::string v = app.workspace().setting(std::string(s.key)); !v.empty())
                form_.set(std::string(s.key), v);
        }
    }

    int code() const override { return first_ ? 21 : 20; }
    std::string title() const override { return first_ ? "Primeira configuração" : "Configuração geral"; }

    std::vector<KeyHint> hints() const override {
        if (!first_) return FormPanel::hints();
        return {{"Enter", "", "Avançar"}, {"Ctrl+S", "", "Iniciar"}, {"Esc", "", "Encerrar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        if (first_) return FormPanel::guide();
        return form_guide("grava de qualquer campo",
                          {{"Enter numa ação", "faz o que ela diz: cria a chave, abre a proteção, as cópias"},
                           {"Identidade", "o nome que assina documentos, versões e cópias; o e-mail do Unpaywall"},
                           {"Assinatura", "a chave SSH das cópias; sem ela, as cópias saem como antes, sem assinatura"},
                           {"Trabalho", "versões, calendário, revisão espaçada e transcrição, em todos os projetos"},
                           {"Espaço", "permissões, restos de editores e as cópias recebidas"},
                           {"Shell", "config mostra; config define <nome> <valor>"}});
    }

    void draw(Area a) override {
        if (!first_) {
            FormPanel::draw(a);
            return;
        }
        a.put(
            0, 0,
            text::clip(
                "O Studium organiza pesquisa, estudo e escrita em arquivos de texto, que continuam legíveis sem o programa.",
                a.w()),
            {Ink::Text});
        a.put(0, 1, "Eles ficarão em " + files::shorten(app.workspace().root()) + ".", {Ink::Label});
        FormPanel::draw(a.sub(0, 3, a.w(), a.h() - 3));
    }

    void refresh() override {
        if (!first_) states();
    }

protected:
    std::string action() const override { return first_ ? "Iniciar" : "Gravar"; }

    void submit() override {
        if (first_) {
            const std::string editor = form_.value("editor");
            if (!editor.empty()) Workspace::check_editor(editor);
            app.workspace().init(form_.value("author"), editor);
        }
        std::vector<std::pair<std::string, std::string>> values;
        for (const settings::Setting& s : settings::all()) {
            const std::string key(s.key);
            bool present = false;
            for (const FormField& f : form_.fields) present = present || f.key == key;
            if (!present) continue;
            try {
                values.emplace_back(key, settings::check(s, form_.value(key)));
            } catch (const Error& e) {
                form_.fail(key, e.what());
                return;
            }
        }
        app.workspace().configure(values);
        if (first_) {
            app.start();
            app.say(Tone::Done, "Espaço de trabalho pronto. Tecle n para criar o primeiro projeto.");
            return;
        }
        app.execute("config define rodape " + form_.value("rodape"));  // applies the presentation at once
        app.back();
        app.say(Tone::Done, "Configuração gravada. Mouse e símbolos valem a partir da próxima abertura.");
    }

    void act(const std::string& key) override {
        if (key == "nova-chave") {
            // ssh-keygen asks for the passphrase in the terminal, which the interface lends for that moment.
            if (run_command(app, "chave cria")) {
                chave_options();
                form_.set("chave", "");
                states();
            }
        } else if (key == "conhecidas") {
            app.go("chaves");
        } else if (key == "integracoes") {
            app.attempt([&] {
                std::vector<std::string> done;
                for (const editors::Status& e : editors::status())
                    if (!e.program.empty() && !e.current) {
                        editors::install(e.name);
                        done.push_back(e.name == "nvim" ? "Neovim" : e.name == "vim" ? "Vim" : "Emacs");
                    }
                app.say(Tone::Done, done.empty() ? "As integrações já estavam em dia."
                                                 : "Integração instalada: " + text::join(done, ", ") +
                                                       ". Nenhum arquivo seu de configuração foi tocado.");
            });
            states();
        } else if (key == "memoria") {
            run_command(app, "memoria ajusta");
            states();
        } else if (key == "protecao") {
            app.go("protecao");
        } else if (key == "copias") {
            app.go("copias");
        } else if (key == "lixeira-abre") {
            app.go("lixeira");
        }
    }

private:
    void field_of(std::string_view key) {
        const settings::Setting* s = settings::find(key);
        if (!s) return;
        const std::string section = section_ == s->section ? "" : std::string(s->section);
        section_ = std::string(s->section);
        if (s->kind == settings::Kind::Choice) {
            std::vector<std::pair<std::string, std::string>> options;
            for (const settings::Option& o : s->options) options.emplace_back(o.value, o.label);
            form_.fields.push_back(choice_field(std::string(s->key), std::string(s->label), s->width,
                                                std::move(options), std::string(s->help), section));
        } else if (s->kind == settings::Kind::Toggle) {
            form_.fields.push_back(
                toggle_field(std::string(s->key), std::string(s->label), true, std::string(s->help), section));
        } else {
            form_.fields.push_back(
                text_field(std::string(s->key), std::string(s->label), s->width, std::string(s->help), section));
        }
    }

    FormField& action_field(std::string key, std::string label, std::string verb, std::string help) {
        FormField f = text_field(std::move(key), std::move(label), 0, std::move(help));
        f.kind = FormField::Action;
        f.verb = std::move(verb);
        form_.fields.push_back(std::move(f));
        return form_.fields.back();
    }

    void editor_echo() {
        for (FormField& f : form_.fields)
            if (f.key == "editor")
                f.echo = [](const Form& form) -> std::pair<std::string, Ink> {
                    const std::string typed = form.value("editor");
                    if (typed.empty()) return {"detecção automática", Ink::Muted};
                    const std::string found = process::which(typed.substr(0, typed.find(' ')));
                    return found.empty() ? std::pair{std::string("programa não encontrado"), Ink::Alert}
                                         : std::pair{found, Ink::Muted};
                };
    }

    void first_fields() {
        for (const char* key : {"author", "institution", "department", "programme", "editor"}) field_of(key);
        form_.fields[0].section = "AUTORIA";
        for (FormField& f : form_.fields)
            if (f.key == "editor") f.section = "EDIÇÃO";
        editor_echo();
    }

    // Every setting of the table, and beside them the actions that change what is not a setting: the key, the
    // integrations, the parameters of Memoria, the protection of the workspace and the copies.
    void all_fields() {
        for (const char* key : {"author", "email", "institution", "department", "programme"}) field_of(key);
        field_of("chave");
        form_.fields.back().kind = FormField::Choice;
        form_.fields.back().width = 32;
        chave_options();
        const std::string chosen = assinatura::setting(app.workspace());
        form_.set("chave", chosen);
        form_.fields.back().echo = [this](const Form& form) -> std::pair<std::string, Ink> {
            const auto it = key_state_.find(form.value("chave"));
            if (it == key_state_.end()) return {"", Ink::Muted};
            return it->second;
        };
        action_field("nova-chave", "Chave do Studium", "cria",
                     "Uma chave Ed25519 só para o Studium; o ssh-keygen pede uma senha opcional.");
        action_field("conhecidas", "Chaves conhecidas", "lista", "A sua chave e as das cópias recebidas (STU026).");
        field_of("editor");
        editor_echo();
        action_field("integracoes", "Integrações", "instala", "Emacs, Vim e Neovim; nenhum arquivo seu é tocado.");
        for (const char* key : {"versoes", "compactacao", "historico", "sessao", "semana", "retencao", "lapsos",
                                "caderno", "consultas", "acesso-aberto"})
            field_of(key);
        action_field("memoria", "Parâmetros do FSRS", "ajusta",
                     "Ajusta a revisão espaçada às suas revisões, de todos os projetos.");
        for (const char* key : {"rodape", "cor", "contraste", "fundo", "simbolos", "mouse"}) field_of(key);
        FormField pasta = fixed_field("pasta", "Pasta", "", "ESPAÇO DE TRABALHO");
        form_.fields.push_back(std::move(pasta));
        action_field("protecao", "Proteção", "abre", "Permissões e restos de editores (STU025).");
        action_field("copias", "Cópias recebidas", "abre", "As cópias .studium que este espaço pode abrir (STU008).");
        section_ = "ESPAÇO DE TRABALHO";  // the heading is already above, with the folder
        field_of("lixeira");
        action_field("lixeira-abre", "Lixeira", "abre",
                     "Os projetos excluídos, que voltam ou se apagam de vez (STU009).");
    }

    // The keys found, with what each needs to sign: worked out here, so that draw() only reads it.
    void chave_options() {
        key_state_.clear();
        std::vector<std::pair<std::string, std::string>> options;
        std::vector<assinatura::Key> found;
        app.attempt([&] { found = assinatura::candidates(); });
        const std::string dot = " " + std::string(glyphs().dot) + " ";
        const std::string lack = assinatura::missing();
        options.emplace_back("", found.empty() ? "automática: nenhuma encontrada"
                                               : "automática: " + files::name(found.front().path));
        for (assinatura::Key& k : found) {
            assinatura::probe(k);
            options.emplace_back(k.path, files::name(k.path));
            const std::pair<std::string, Ink> echo =
                lack.empty() ? std::pair<std::string, Ink>{assinatura::short_fingerprint(k.pub.fingerprint()) + dot +
                                                               assinatura::state(k),
                                                           Ink::Muted}
                             : std::pair<std::string, Ink>{lack + ": cópias sem assinatura", Ink::Warn};
            key_state_[k.path] = echo;
            if (&k == &found.front()) key_state_[""] = echo;
        }
        if (found.empty())
            key_state_[""] = {
                lack.empty() ? "cópias sem assinatura; crie uma abaixo" : lack + ": cópias sem assinatura", Ink::Muted};
        options.emplace_back("nenhuma", "nenhuma");
        key_state_["nenhuma"] = {"as cópias saem sem assinatura", Ink::Muted};
        // A path chosen before and gone stays visible, so that it is not replaced in silence.
        const std::string chosen = assinatura::setting(app.workspace());
        bool listed = false;
        for (const auto& [value, label] : options) listed = listed || value == chosen;
        // A key chosen outside the folder searched (chave usa <caminho>) is still there: it is described, not
        // called gone.
        if (!listed) {
            options.emplace_back(chosen, files::shorten(chosen));
            key_state_[chosen] = {"não está mais lá", Ink::Alert};
            try {
                if (std::optional<assinatura::Key> k = assinatura::chosen(app.workspace())) {
                    assinatura::probe(*k);
                    key_state_[chosen] = {lack.empty() ? assinatura::short_fingerprint(k->pub.fingerprint()) + dot +
                                                             assinatura::state(*k)
                                                       : lack + ": cópias sem assinatura",
                                          lack.empty() ? Ink::Muted : Ink::Warn};
                }
            } catch (const Error&) {}
        }
        for (FormField& f : form_.fields)
            if (f.key == "chave") f.options = std::move(options);
    }

    void set_state(std::string_view key, std::string text, Ink ink = Ink::Text) {
        for (FormField& f : form_.fields)
            if (f.key == key) {
                f.edit.set(std::move(text));
                f.ink = ink;
            }
    }

    // The states beside the actions. They read files and run nothing that takes long.
    void states() {
        const Workspace& w = app.workspace();
        const std::string own = files::join(assinatura::folder(), std::string(assinatura::kOwnName));
        for (FormField& f : form_.fields)
            if (f.key == "nova-chave") {
                const bool exists = files::exists(own);
                f.kind = exists ? FormField::Fixed : FormField::Action;
                f.edit.set(files::name(own) + (exists ? ", já criada" : ", ainda não existe") + " em " +
                           files::shorten(assinatura::folder()));
                f.ink = Ink::Muted;
            }
        app.attempt([&] {
            const std::vector<assinatura::Known> known = assinatura::known(w);
            std::vector<std::string> names;
            for (const assinatura::Known& k : known)
                if (std::find(names.begin(), names.end(), k.name) == names.end()) names.push_back(k.name);
            set_state("conhecidas",
                      known.empty() ? "nenhuma ainda"
                                    : text::count(static_cast<long>(known.size()), "chave", "chaves") + ": " +
                                          text::join(names, ", "),
                      known.empty() ? Ink::Muted : Ink::Text);
        });
        std::vector<std::string> editors_state;
        bool missing = false;
        for (const editors::Status& e : editors::status()) {
            const std::string name = e.name == "nvim" ? "Neovim" : e.name == "vim" ? "Vim" : "Emacs";
            if (e.program.empty()) continue;
            editors_state.push_back(name + (e.current ? " em dia" : e.installed ? " a atualizar" : " sem integração"));
            missing = missing || !e.current;
        }
        set_state("integracoes", editors_state.empty() ? "nenhum editor encontrado" : text::join(editors_state, ", "),
                  missing ? Ink::Warn : Ink::Muted);
        const memoria::Parameters p = memoria::parameters(w.root());
        set_state("memoria",
                  p.fitted ? "ajustados em " + date_text_of(p.date) + ", com " +
                                 text::count(p.reviews, "revisão", "revisões")
                           : "os publicados do FSRS-6, até haver revisões para ajustar",
                  Ink::Muted);
        app.attempt([&] {
            const espaco::Report r = espaco::survey(w);
            const std::string mode = r.exposed() ? "aberta a outros usuários" : "só do dono";
            set_state("pasta", files::shorten(w.root()) + " " + std::string(glyphs().dot) + " " + mode,
                      r.exposed() ? Ink::Alert : Ink::Text);
            const size_t removable = r.removable();
            set_state("protecao",
                      removable ? text::count(static_cast<long>(removable), "resto removível", "restos removíveis")
                                : std::string("nada a limpar"),
                      removable ? Ink::Warn : Ink::Muted);
        });
        app.attempt([&] {
            const std::vector<lixeira::Entry> trashed = lixeira::entries(w);
            std::uintmax_t bytes = 0;
            for (const lixeira::Entry& e : trashed) bytes += e.bytes;
            set_state("lixeira-abre",
                      trashed.empty() ? std::string("vazia")
                                      : text::count(static_cast<long>(trashed.size()), "projeto", "projetos") + ", " +
                                            text::size(bytes),
                      trashed.empty() ? Ink::Muted : Ink::Text);
        });
        app.attempt([&] {
            const size_t n = copia::received(w).size();
            set_state("copias",
                      files::shorten(copia::folder(w)) + " " + std::string(glyphs().dot) + " " +
                          (n ? text::count(static_cast<long>(n), "cópia", "cópias") : std::string("nenhuma")),
                      Ink::Muted);
        });
    }

    static std::string date_text_of(const std::string& iso) {
        const auto d = Date::parse(iso.substr(0, std::min<size_t>(iso.size(), 10)), Date{0});
        return d ? d->br() : iso;
    }

    bool first_;
    std::string section_;
    std::map<std::string, std::pair<std::string, Ink>> key_state_;
};

}  // namespace

Made settings(App& app, bool first_run) { return std::make_unique<Settings>(app, first_run); }

}  // namespace studium::panels
