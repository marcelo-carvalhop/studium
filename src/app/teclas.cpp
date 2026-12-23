#include "app/teclas.hpp"

#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/text.hpp"
#include "term/terminal.hpp"

namespace studium::teclas {

namespace {

constexpr std::string_view kFile = ".studium/teclas.json";
constexpr std::string_view kReservedCtrl = "cdghijlmnpqsuvz";  // global, moving, editing, the terminal's own
constexpr std::string_view kReservedAlt = "nvx";               // captura, page up, command line

bool same(const Key& a, const Key& b) { return a.code == b.code && a.ch == b.ch && a.ctrl == b.ctrl && a.alt == b.alt; }

const Action* action_named(std::string_view name) {
    const std::string wanted = text::plain(name);
    for (const Action& a : actions())
        if (a.name == wanted) return &a;
    return nullptr;
}

const Action* action_of(Key::Code code) {
    for (const Action& a : actions())
        if (a.key == code) return &a;
    return nullptr;
}

std::string file_of(const std::string& root) { return files::join(root, std::string(kFile)); }

Result said(std::string message) {
    Result r;
    r.message = std::move(message);
    return r;
}

}  // namespace

const std::vector<Action>& actions() {
    static const std::vector<Action> v = {
        {"ajuda", Key::F1, "?", "ajuda da tela"},     {"novo", Key::F2, "n", "criar o que a tela contém"},
        {"voltar", Key::F3, "q", "voltar"},           {"editar", Key::F4, "e", "editar no editor de texto"},
        {"calendario", Key::F5, "6", "calendário"},   {"versoes", Key::F6, "v", "versões"},
        {"acima", Key::F7, "", "página acima"},       {"abaixo", Key::F8, "", "página abaixo"},
        {"busca", Key::F9, "/", "buscar no projeto"}, {"comando", Key::F10, ":", "linha de comando"},
    };
    return v;
}

std::string label(const Key& key) {
    if (key.code >= Key::F1 && key.code <= Key::F12) return "F" + std::to_string(key.code - Key::F1 + 1);
    if (key.code != Key::Char) return "?";
    std::string letter;
    letter += static_cast<char>(key.ch >= 'a' && key.ch <= 'z' ? key.ch - 'a' + 'A' : key.ch);
    return (key.ctrl ? "Ctrl+" : key.alt ? "Alt+" : "") + letter;
}

std::optional<Key> parse(std::string_view typed, std::string* why) {
    const auto refuse = [&](std::string reason) -> std::optional<Key> {
        if (why) *why = std::move(reason);
        return std::nullopt;
    };
    const std::string t = text::plain(text::trim(typed));
    if (t.size() >= 2 && t[0] == 'f' && t.find_first_not_of("0123456789", 1) == std::string::npos) {
        const int n = std::atoi(t.c_str() + 1);
        if (n < 1 || n > 12) return refuse("as teclas de função vão de F1 a F12");
        return Key::of(static_cast<Key::Code>(Key::F1 + n - 1));
    }
    const bool ctrl = text::starts_with(t, "ctrl+"), alt = text::starts_with(t, "alt+");
    if (!ctrl && !alt)
        return refuse("use uma tecla de função (F1 a F12), Ctrl ou Alt com uma letra; as letras sozinhas são da tela");
    const std::string letter = t.substr(ctrl ? 5 : 4);
    if (letter.size() != 1 || letter[0] < 'a' || letter[0] > 'z') return refuse("depois de Ctrl+ ou Alt+, uma letra");
    if ((ctrl ? kReservedCtrl : kReservedAlt).find(letter[0]) != std::string_view::npos)
        return refuse(label(Key::parse(t)) + " já tem um uso em toda tela (mover, editar, voltar ou o terminal)");
    Key k = Key::of(static_cast<char32_t>(letter[0]));
    k.ctrl = ctrl;
    k.alt = alt;
    return k;
}

std::string profile_of(std::string_view term) {
    const std::string t = text::plain(text::trim(term));
    return t.empty() || t.size() > 64 || t.find_first_of("/\\ \t") != std::string::npos ? "padrao" : t;
}

Map Map::load(const std::string& root, std::string_view term) {
    Map m;
    const files::Loaded l = files::load(file_of(root), 64u << 10);
    if (l.missing()) return m;
    try {
        if (!l.ok()) throw Error(l.reason());
        const Json j = Json::parse_strict(l.bytes);
        if (j.str("formato") != "studium-teclas" || j.num("versao_formato") != 1) throw Error("de outro formato");
        const Json* profiles = j.find("perfis");
        if (!profiles || !profiles->is_object()) return m;
        const std::string mine = profile_of(term);
        const Json* chosen = profiles->find(mine);
        m.profile_ = chosen ? mine : "padrao";
        if (!chosen) chosen = profiles->find("padrao");
        if (!chosen || !chosen->is_object()) return m;
        for (const auto& [name, value] : chosen->members()) {
            const Action* a = action_named(name);
            const std::optional<Key> k = a && value.kind() == Json::Kind::String ? parse(value.text()) : std::nullopt;
            if (!k) continue;  // a key that cannot be given is passed over; teclas lista says it
            m.chosen_[std::string(a->name)] = value.text();
            m.keys_.emplace_back(*k, a->key);
        }
    } catch (const std::exception& e) {
        m.chosen_.clear();
        m.keys_.clear();
        m.problem_ = std::string(kFile) + " não pôde ser lido (" + e.what() + "): valem as teclas padrão";
    }
    return m;
}

Key Map::translate(const Key& key) const {
    for (const auto& [mine, function] : keys_)
        if (same(key, mine)) return Key::of(function);
    return key;
}

std::string Map::shown(Key::Code function) const {
    for (const auto& [mine, code] : keys_)
        if (code == function) return label(mine);
    return {};
}

// ---------------------------------------------------------------- commands

namespace {

struct Stored {
    Json data;
    files::Loaded before;
};

Stored open_file(const std::string& root) {
    Stored s;
    s.before = files::load_for_change(file_of(root));
    if (s.before.missing()) {
        s.data = Json::object().set("formato", "studium-teclas").set("versao_formato", 1).set("perfis", Json::object());
        return s;
    }
    try {
        s.data = Json::parse_strict(s.before.bytes);
        if (s.data.str("formato") != "studium-teclas" || s.data.num("versao_formato") != 1)
            throw Error("de outro formato");
        if (!s.data.has("perfis") || !s.data.find("perfis")->is_object()) s.data.set("perfis", Json::object());
    } catch (const std::exception& e) {
        throw Error(std::string(kFile) + " não pôde ser lido (" + e.what() + "). Nada foi alterado.");
    }
    return s;
}

void store(const std::string& root, const Stored& s) {
    files::make_directories(files::parent(file_of(root)));
    files::replace(file_of(root), s.data.dump(2) + "\n", s.before, 0600);
}

std::string chosen_profile(const Arguments& a) {
    const std::string typed = a.get("perfil", "padrao");
    if (text::plain(typed) == "este") {
        const char* term = std::getenv("TERM");
        return profile_of(term ? term : "");
    }
    const std::string p = profile_of(typed);
    if (p != text::plain(text::trim(typed)))
        throw Error("Perfil: o nome de um terminal, como o TERM o diz (xterm-kitty), ou padrao, ou este.");
    return p;
}

Result list_command(Context& c, const Arguments& a) {
    const char* term = std::getenv("TERM");
    const std::string profile = a.has("perfil") ? chosen_profile(a) : profile_of(term ? term : "");
    const Map m = Map::load(c.workspace.root(), profile);
    Result r;
    r.heads = {"Ação", "Tecla", "Letra", "Sua tecla", "O que faz"};
    r.json = Json::array();
    for (const Action& act : actions()) {
        const auto it = m.chosen().find(std::string(act.name));
        const std::string mine = it == m.chosen().end() ? "" : label(*parse(it->second));
        r.rows.push_back({std::string(act.name), label(Key::of(act.key)), std::string(act.letter),
                          mine.empty() ? std::string("—") : mine, std::string(act.meaning)});
        r.json.push(Json::object()
                        .set("acao", act.name)
                        .set("tecla", label(Key::of(act.key)))
                        .set("letra", act.letter)
                        .set("sua", mine));
    }
    r.message = "Perfil " + m.profile() + (term && *term ? " (TERM=" + std::string(term) + ")." : ".") +
                " teclas define <ação> <tecla> escolhe outra; teclado testa mostra o que o terminal envia.";
    if (!m.problem().empty()) r.text = "Aviso: " + m.problem() + ".\n";
    return r;
}

Result define_command(Context& c, const Arguments& a) {
    const Action* act = action_named(a.word(0));
    if (!act) {
        std::vector<std::string> names;
        for (const Action& x : actions()) names.emplace_back(x.name);
        throw Error("Ação: " + text::join(names, ", ") + ".");
    }
    std::string why;
    const std::optional<Key> key = parse(a.word(1), &why);
    if (!key) throw Error("Tecla " + a.word(1) + ": " + why + ".");
    const std::string profile = chosen_profile(a);
    Stored s = open_file(c.workspace.root());
    Json profiles = *s.data.find("perfis");
    Json mine = profiles.has(profile) && profiles.find(profile)->is_object() ? *profiles.find(profile) : Json::object();
    const std::string typed = text::plain(a.word(1));
    // Its own function key: the action goes back to it alone.
    if (key->code == act->key) {
        mine.erase(act->name);
    } else {
        // Another action's function key, or another action's key of its own: refused, unless the person moves it.
        std::string other;
        if (const Action* owner = action_of(key->code); owner && key->code != Key::Char) other = owner->name;
        for (const auto& [name, value] : mine.members())
            if (name != act->name && value.kind() == Json::Kind::String)
                if (const auto k = parse(value.text()); k && same(*k, *key)) other = name;
        if (!other.empty() && !a.has("substitui"))
            throw Error(label(*key) + " já é de " + other + ". Repita com --substitui para passá-la a " +
                        std::string(act->name) + "; " + other + " fica com a letra e o comando.");
        if (!other.empty()) mine.erase(other);
        mine.set(act->name, typed);
    }
    profiles.set(profile, std::move(mine));
    s.data.set("perfis", std::move(profiles));
    store(c.workspace.root(), s);
    Result r;
    r.changed = true;
    r.message = key->code == act->key
                    ? std::string(act->name) + " volta a " + label(*key) + " no perfil " + profile + "."
                    : std::string(act->name) + ": " + label(*key) + " no perfil " + profile + ", com " +
                          label(Key::of(act->key)) + (act->letter.empty() ? "" : " e " + std::string(act->letter)) +
                          ".";
    return r;
}

Result default_command(Context& c, const Arguments& a) {
    const std::string profile = chosen_profile(a);
    Stored s = open_file(c.workspace.root());
    Json profiles = *s.data.find("perfis");
    if (!profiles.has(profile)) return said("O perfil " + profile + " já usa as teclas padrão.");
    profiles.erase(profile);
    s.data.set("perfis", std::move(profiles));
    store(c.workspace.root(), s);
    Result r;
    r.changed = true;
    r.message = "Perfil " + profile + " de volta às teclas padrão.";
    return r;
}

// teclado testa (UX-002): what the terminal sends for each key, and what the Studium understands of it, until q
// twice. Only the keys of this test are read, and nothing is kept (term/terminal.hpp, RawKeys).
std::string named(const Key& k) {
    switch (k.code) {
        case Key::Char:
            if (k.ch == ' ') return k.ctrl ? "Ctrl+Espaço" : k.alt ? "Alt+Espaço" : "Espaço";
            {
                std::string s;
                text::encode(k.ch, s);
                return std::string(k.ctrl ? "Ctrl+" : "") + (k.alt ? "Alt+" : "") + s;
            }
        case Key::Enter: return "Enter";
        case Key::Tab: return "Tab";
        case Key::BackTab: return "Shift+Tab";
        case Key::Escape: return "Esc";
        case Key::Backspace: return "Backspace";
        case Key::Delete: return "Delete";
        case Key::Insert: return "Insert";
        case Key::Up: return std::string(k.ctrl ? "Ctrl+" : "") + "↑";
        case Key::Down: return std::string(k.ctrl ? "Ctrl+" : "") + "↓";
        case Key::Left: return std::string(k.ctrl ? "Ctrl+" : "") + "←";
        case Key::Right: return std::string(k.ctrl ? "Ctrl+" : "") + "→";
        case Key::Home: return "Home";
        case Key::End: return "End";
        case Key::PageUp: return "PageUp";
        case Key::PageDown: return "PageDown";
        case Key::Paste: return "colagem de " + text::count(static_cast<long>(k.text.size()), "byte", "bytes");
        case Key::Click: return "clique";
        default:
            if (k.code >= Key::F1 && k.code <= Key::F12)
                return std::string(k.ctrl ? "Ctrl+" : "") + (k.alt ? "Alt+" : "") + "F" +
                       std::to_string(k.code - Key::F1 + 1);
            return "desconhecida";
    }
}

Result test_command(Context& c, const Arguments&) {
    if (!::isatty(STDIN_FILENO) || !::isatty(STDOUT_FILENO))
        throw Error("teclado testa precisa de um terminal interativo: é o que ele mede.");
    const char* term = std::getenv("TERM");
    winsize size{};
    ::ioctl(STDOUT_FILENO, TIOCGWINSZ, &size);
    const Map map = Map::load(c.workspace.root(), term ? term : "");
    std::string head = "Teste do teclado. TERM=" + std::string(term && *term ? term : "(vazio)") +
                       ", COLORTERM=" + std::string(std::getenv("COLORTERM") ? std::getenv("COLORTERM") : "(vazio)") +
                       ", NO_COLOR " + (std::getenv("NO_COLOR") ? "definido" : "ausente") + ", " +
                       std::to_string(size.ws_col) + "x" + std::to_string(size.ws_row) + ", " +
                       (terminal_speaks_utf8() ? "UTF-8" : "sem UTF-8: use simbolos ascii") + ", perfil de teclas " +
                       map.profile() + ".\r\n" +
                       "Tecle o que quiser; q duas vezes encerra. Uma tecla que o terminal guarda para si (F10, F11) "
                       "não chega aqui: escolha outra com teclas define.\r\n\r\n";
    RawKeys raw;
    if (!raw.active()) throw Error("O terminal não aceitou o modo de leitura de teclas.");
    raw.write(head);
    KeyDecoder decoder;
    std::string bytes;
    int quits = 0;
    bool closed = false;
    auto last = std::chrono::steady_clock::now();
    while (quits < 2 && !closed && std::chrono::steady_clock::now() - last < std::chrono::seconds(120)) {
        std::vector<Key> keys;
        if (const std::string arrived = raw.read(60, closed); !arrived.empty()) {
            bytes += arrived;
            decoder.feed(arrived, keys);
            last = std::chrono::steady_clock::now();
        } else if (decoder.pending()) {
            decoder.feed({}, keys, true);  // an Esc alone: nothing followed it in time
        }
        for (const Key& k : keys) {
            std::string hex;
            for (const unsigned char ch : bytes.substr(0, 48)) {
                char x[4];
                std::snprintf(x, sizeof x, "%02x ", ch);
                hex += x;
            }
            const Key seen = map.translate(k);
            std::string line = "  bytes " + (hex.empty() ? std::string("(nenhum) ") : hex) + "  tecla " + named(k);
            if (!same(seen, k)) line += ", a sua para " + named(seen);
            raw.write(line + "\r\n");
            bytes.clear();
            quits = k.is(U'q') ? quits + 1 : 0;
        }
    }
    raw.write("\r\n");
    return said("Teste encerrado. Nada do que foi teclado ficou guardado.");
}

}  // namespace

std::vector<Command> commands() {
    const Option profile = {"perfil", "", "<terminal|padrao|este>", "perfil de teclas; padrao, se omitido"};
    return {
        {"teclas lista",
         "teclas listar",
         "",
         "Mostra as ações, as teclas padrão e as suas, do perfil deste terminal",
         {profile, {"json", "", "", "saída em JSON"}},
         Scope::Everywhere,
         list_command},
        {"teclas define",
         "teclas definir",
         "<ação> <tecla>",
         "Dá a uma ação outra tecla: F1 a F12, Ctrl ou Alt com uma letra",
         {profile, {"substitui", "", "", "passa a tecla de outra ação para esta"}},
         Scope::Everywhere,
         define_command},
        {"teclas padrao",
         "teclas padrão",
         "",
         "Volta às teclas padrão do perfil",
         {profile},
         Scope::Everywhere,
         default_command},
        {"teclado testa",
         "teclado testar",
         "",
         "Mostra o que o terminal envia a cada tecla, e o que o Studium entende",
         {},
         Scope::Shell,
         test_command},
    };
}

}  // namespace studium::teclas
