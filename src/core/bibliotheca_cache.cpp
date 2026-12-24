// What the bibliographic services answered, kept for a while (BIB-010): in the cache, apart from the catalogue, by
// the kind and the normalized identifier, with the moment of the lookup. A lookup asked for reuses an answer that
// is still valid; an answer past its days is used only when the network fails, and then with its age said; nothing
// renews it by itself. Only answers that were found are kept: a failure says nothing about the reference.
#include <algorithm>

#include "base/files.hpp"
#include "base/json.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/bibliotheca_interno.hpp"

namespace studium::bib {
namespace cache {
namespace {

std::string folder() { return files::join(files::cache_root(), "bibliografia"); }

std::string normal_id(std::string_view kind, const std::string& id) {
    const std::string k = text::plain(kind);
    try {
        if (k == "doi") return text::fold(normalize_doi(id));
        if (k == "pmid") return pmid_id(id);
        if (k == "isbn") return compact_isbn(id);
        if (k == "acesso-aberto") return text::fold(normalize_doi(id));
    } catch (const Error&) {
        throw;
    }
    return text::fold(text::trim(id));
}

std::string file_of(std::string_view kind, const std::string& id) {
    return files::join(folder(), text::plain(kind) + "/" + sha256(normal_id(kind, id)).substr(0, 32) + ".json");
}

// Whole days between two ISO moments of the same form; 0 when one cannot be read.
long long days_between(const std::string& then, const Date& today) {
    const std::optional<Date> d = then.size() >= 10 ? Date::parse(then.substr(0, 10), today) : std::nullopt;
    return d ? std::max(0, today - *d) : 0;
}

}  // namespace

std::optional<Hit> get(std::string_view kind, std::string_view id, int days) {
    const files::Loaded l = files::load(file_of(kind, std::string(id)), 4u << 20);
    if (!l.ok()) return std::nullopt;
    try {
        const Json j = Json::parse_strict(l.bytes);
        if (j.str("formato") != "studium-cache-bibliografico" || j.num("versao_formato", 0) != 1) return std::nullopt;
        if (j.str("identificador") != normal_id(kind, std::string(id))) return std::nullopt;  // another one, same sum
        const Json* data = j.find("dados");
        if (!data || !data->is_object()) return std::nullopt;
        Hit h;
        h.found = {*data, j.str("provedor")};
        h.at = j.str("consultado");
        h.age = days_between(h.at, Moment::now().date);
        h.expired = h.age > days;
        return h;
    } catch (const Error&) {
        return std::nullopt;  // a damaged entry is as good as none: the next lookup writes it again
    }
}

void put(std::string_view kind, std::string_view id, const Lookup& found) {
    const std::string file = file_of(kind, std::string(id));
    try {
        files::make_directories(files::parent(file));
        const Json j = Json::object()
                           .set("formato", "studium-cache-bibliografico")
                           .set("versao_formato", 1)
                           .set("tipo", text::plain(kind))
                           .set("identificador", normal_id(kind, std::string(id)))
                           .set("provedor", found.provider)
                           .set("consultado", iso_now())
                           .set("dados", found.data);
        files::write_atomic(file, j.dump() + "\n", 0600);
    } catch (const std::exception&) {}  // a cache that cannot be written only costs the next lookup
}

int days_for(const Workspace& w, std::string_view kind) {
    const std::string key = text::plain(kind) == "acesso-aberto" ? "cache_acesso_aberto" : "cache_metadados";
    const std::string fallback = key == "cache_acesso_aberto" ? "7" : "90";
    const std::string v = w.setting(key, fallback);
    if (v.empty() || v.size() > 4 || v.find_first_not_of("0123456789") != std::string::npos) return std::stoi(fallback);
    return std::stoi(v);
}

}  // namespace cache

namespace {
std::string when(const cache::Hit& h) {
    const std::optional<Date> d =
        h.at.size() >= 10 ? Date::parse(h.at.substr(0, 10), Moment::now().date) : std::nullopt;
    return (d ? d->br() : h.at) + (h.age == 0   ? ", hoje"
                                   : h.age == 1 ? ", há 1 dia"
                                                : ", há " + std::to_string(h.age) + " dias");
}
}  // namespace

Lookup lookup_kept(const Workspace& w, const std::string& kind, const std::string& id, bool refresh, bool offline,
                   std::string* note) {
    const int days = cache::days_for(w, kind);
    const std::optional<cache::Hit> kept = cache::get(kind, id, days);
    if (offline) {
        if (!kept)
            throw Error("Nenhuma consulta guardada de " + text::plain(kind) + " " + id +
                        "; sem --sem-rede, a consulta vai à rede.");
        if (note)
            *note = "Dados da consulta de " + when(*kept) +
                    (kept->expired ? ", além da validade de " + std::to_string(days) + " dias" : "") +
                    "; nada foi à rede.";
        return kept->found;
    }
    if (kept && !kept->expired && !refresh) {
        if (note) *note = "Dados da consulta de " + when(*kept) + ", guardada no cache; --atualiza consulta de novo.";
        return kept->found;
    }
    try {
        Lookup found = lookup_identifier(kind, id);
        cache::put(kind, id, found);
        if (note) note->clear();
        return found;
    } catch (const Error& e) {
        if (!kept) throw;
        if (note)
            *note =
                std::string("A consulta falhou (") + e.what() + "); valem os dados da consulta de " + when(*kept) + ".";
        return kept->found;
    }
}

namespace {

Result cache_state(Context&, const Arguments&) {
    Result r;
    r.heads = {"Tipo", "Entradas", "Tamanho", "Mais antiga", "Mais nova"};
    r.json = Json::array();
    long long all = 0;
    if (files::is_directory(cache::folder()))
        for (const files::Entry& kind : files::list(cache::folder())) {
            if (!kind.directory || kind.link) continue;
            long long n = 0;
            uintmax_t bytes = 0;
            long long oldest = 0, newest = 0;
            for (const files::Entry& f : files::list(files::join(cache::folder(), kind.name))) {
                if (!f.regular) continue;
                ++n;
                bytes += f.size;
                oldest = oldest == 0 ? f.modified : std::min(oldest, f.modified);
                newest = std::max(newest, f.modified);
            }
            all += n;
            r.rows.push_back({kind.name, std::to_string(n), text::size(bytes),
                              n ? Moment::from_unix(oldest).date.br() : "",
                              n ? Moment::from_unix(newest).date.br() : ""});
            r.json.push(
                Json::object().set("tipo", kind.name).set("entradas", n).set("bytes", static_cast<long long>(bytes)));
        }
    r.message = all ? text::count(all, "consulta guardada", "consultas guardadas") + " em " +
                          files::shorten(cache::folder()) +
                          ". O acervo não depende delas: referencia cache limpa as apaga."
                    : "Nenhuma consulta guardada.";
    return r;
}

Result cache_clear(Context&, const Arguments& a) {
    Result r;
    if (!files::is_directory(cache::folder())) {
        r.message = "Nenhuma consulta guardada.";
        return r;
    }
    if (!a.has("confirmar")) {
        r.message = "Apagar as consultas guardadas em " + files::shorten(cache::folder()) +
                    "? O acervo não muda; as próximas consultas vão à rede. Repita com --confirmar.";
        return r;
    }
    files::remove_tree(cache::folder());
    r.message = "Consultas guardadas apagadas; o acervo não mudou.";
    return r;
}

}  // namespace

std::vector<Command> cache_commands() {
    return {
        {"referencia cache situacao",
         "",
         "",
         "Mostra as consultas bibliográficas guardadas no cache",
         {},
         Scope::Everywhere,
         cache_state},
        {"referencia cache limpa",
         "",
         "",
         "Apaga as consultas guardadas, sem mudar o acervo",
         {{"confirmar", "", "", "apaga de fato"}},
         Scope::Everywhere,
         cache_clear},
    };
}

}  // namespace studium::bib
