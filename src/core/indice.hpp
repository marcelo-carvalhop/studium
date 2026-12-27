// The search index (ORD-005) and the search with filters (ORD-006).
//
// The index is derived and disposable: the files of the project stay the only source. For each text document it
// keeps what the filters ask (module, title, author, date, tags, identifier, state) and the distinct words of the
// content, without accents and in lower case. A search reads the index to choose the documents that can hold the
// text, then reads those documents as they are now: what is found is always the current text, never the index.
// Before each search the index reads again only the documents whose size, inode or modification changed, drops
// those that are gone, and is saved when something changed. A cache that cannot be read, of another format or of
// another folder is thrown away and made again; a cache that cannot be written leaves the search working.
//
// Where: $XDG_CACHE_HOME/studium/indice/<workspace>/<scope>.idx, 0600, outside the projects, never in a version,
// a copy or a backup. A project's index has only that project; the Diarium has an index of its own ("diario"),
// combined with the projects only when the person asks. Never indexed: hidden folders (.studium, with keys and
// records), temporaries, links, files above the text limit, and the copies the Studium makes (Notae/Versoes,
// Notae/Resultados, the exports, Praesentatio/publicados, the runs of experiments).
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/command.hpp"
#include "base/date.hpp"
#include "core/workspace.hpp"

namespace studium::indice {

inline constexpr int kFormat = 1;
inline constexpr std::string_view kDiary = "diario";  // the scope of the Diarium

struct Doc {
    std::string path;  // relative to the scope's folder
    long long size = 0, modified = 0, inode = 0;
    std::string kind;  // bibliotheca, notae, scriptorium, investigatio, memoria, agenda, praesentatio, diarium
    std::string title, author, date;  // date: ISO day, of #+DATE or of the last modification
    std::vector<std::string> tags;    // without accents, lower case
    std::string id, state;            // the note's identifier and state, the reference's key and reading
    std::vector<std::string> words;   // distinct words of the content, sorted
};

class Index {
public:
    // The index of a project, or of the Diarium with kDiary: the cache when it is valid, otherwise empty.
    Index(const Workspace& w, std::string scope);
    // Reads again only what changed since the last time, and saves when something changed. Returns how many
    // documents were read; refresh never throws for the cache, only for the project.
    // `read` hears how many documents were read again so far, every 100 of them.
    int refresh(const std::function<void(long read)>& read = {});
    int rebuild(const std::function<void(long read)>& read = {});  // forgets the cache and reads every document
    const std::vector<Doc>& docs() const { return docs_; }
    const std::string& scope() const { return scope_; }
    const std::string& folder() const { return folder_; }
    std::string cache() const;    // where it is kept
    std::string problem() const;  // why the cache was not used or not written; empty when it was
    bool from_cache() const { return from_cache_; }

private:
    void load();
    void save();
    const Workspace& workspace_;
    std::string scope_, folder_;
    std::vector<Doc> docs_;
    bool from_cache_ = false;
    std::string problem_;
};

// "texto exato tipo:notae etiqueta:can autor:duarte desde:2027-01-01 ate:31/03/2027 estado:lido id:eva2025
// em:Notae/Acervo". What is not a filter is the text, found in one line as it was written (upper and lower case
// alike; accents count, unless `accents` is false). A filter value with spaces goes between quotes:
// autor:"Marina Duarte". A filter of an unknown name is text, as before the filters existed.
struct Query {
    std::string text;
    std::vector<std::string> kinds, tags, authors, ids, states, folders;
    std::optional<Date> since, until;
    bool accents = true;
};
Query parse(std::string_view expression, Date today);  // throws Error for a filter with no value or a bad date
const std::vector<std::pair<std::string, std::string>>& filters();  // name, meaning: for the help

struct Hit {
    std::string scope, path, title, kind;
    int line = 0;  // 1 based; 0 for a document found by its filters alone
    std::string excerpt;
};
struct Page {
    std::vector<Hit> hits;
    bool more = false;  // another page has results
};
// `page` starts at 1. The scopes are searched in the order given, each index refreshed first.
Page search(const Workspace& w, const std::vector<std::string>& scopes, const Query& q, int limit, int page = 1);
// The same over indexes already open and refreshed (a panel keeps its own between keys).
Page search(const std::vector<const Index*>& indexes, const Query& q, int limit, int page = 1);

std::vector<Command> commands();  // indice reconstroi, indice situacao

}  // namespace studium::indice
