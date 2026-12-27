#include "app/retomada.hpp"

#include <algorithm>

#include "base/files.hpp"
#include "base/json.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"

namespace studium::retomada {

namespace {

constexpr size_t kWorkspaces = 20;
constexpr std::uintmax_t kLimit = 64u << 10;

std::string identity(const Workspace& w) { return sha256(files::absolute(w.root())).substr(0, 16); }

bool plain_word(std::string_view s, size_t limit) { return s.size() <= limit && !text::has_control(s); }

}  // namespace

std::string file() { return files::join(files::state_root(), "sessao.json"); }

bool resumable(int code) {
    for (const int c : {0, 30, 100, 110, 120, 130, 140, 147, 150, 160, 170, 180, 186})
        if (c == code) return true;
    return false;
}

std::optional<State> load(const Workspace& w, std::string* problem) {
    const files::Loaded l = files::load(file(), kLimit);
    if (l.missing()) return std::nullopt;
    const auto fail = [&](const std::string& why) -> std::optional<State> {
        if (problem) *problem = why;
        return std::nullopt;
    };
    if (!l.ok()) return fail("a sessão anterior não pôde ser lida (" + l.reason() + ")");
    try {
        const Json j = Json::parse_strict(l.bytes);
        if (j.str("formato") != "studium-sessao" || j.num("versao_formato") != 1)
            return fail("a sessão anterior é de outro formato");
        const Json* all = j.find("espacos");
        if (!all || all->kind() != Json::Kind::Array) return fail("a sessão anterior não pôde ser lida");
        const std::string me = identity(w);
        for (const Json& e : all->items()) {
            if (e.str("espaco") != me) continue;
            State s;
            s.project = e.str("projeto");
            s.code = static_cast<int>(e.num("codigo"));
            s.place = e.str("linha");
            if (!plain_word(s.project, 64) || !plain_word(s.place, 256) || !resumable(s.code))
                return fail("a sessão anterior não pôde ser lida");
            return s;
        }
    } catch (const std::exception&) {
        return fail("a sessão anterior não pôde ser lida");
    }
    return std::nullopt;
}

void save(const Workspace& w, const State& s) {
    try {
        Json others = Json::array();
        const std::string me = identity(w);
        if (const files::Loaded l = files::load(file(), kLimit); l.ok()) {
            try {
                const Json j = Json::parse_strict(l.bytes);
                if (const Json* all = j.find("espacos"); all && all->kind() == Json::Kind::Array)
                    for (const Json& e : all->items())
                        if (e.str("espaco") != me && others.items().size() + 1 < kWorkspaces) others.push(e);
            } catch (const std::exception&) {}  // what cannot be read is replaced: it is only a cache
        }
        Json mine = Json::object();
        mine.set("espaco", me).set("projeto", s.project).set("codigo", s.code);
        mine.set("linha", plain_word(s.place, 256) ? s.place : std::string());
        mine.set("em", Moment::now().date.iso());
        Json all = Json::array();
        all.push(std::move(mine));
        for (const Json& e : others.items()) all.push(e);
        Json out = Json::object();
        out.set("formato", "studium-sessao").set("versao_formato", 1).set("espacos", std::move(all));
        files::make_directories(files::parent(file()), 0700);
        files::write_replacing(file(), out.dump(2) + "\n", 0600);
    } catch (const std::exception&) {}
}

}  // namespace studium::retomada
