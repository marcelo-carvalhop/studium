// QUA-008: workspaces written by earlier versions (tests/fixtures/compat, made by tools/fixtures.sh with the
// executables of 0.6.0 to 0.13.0). Opened by this version, they read whole, reading changes no byte, and the first
// change keeps what this version does not know.
#include <fstream>
#include <map>

#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "check.hpp"
#include "core/agenda.hpp"
#include "core/bibliotheca.hpp"
#include "core/diarium.hpp"
#include "core/history.hpp"
#include "core/lixeira.hpp"
#include "core/memoria.hpp"
#include "core/notae.hpp"
#include "core/praesentatio.hpp"
#include "core/settings.hpp"
#include "fixture.hpp"

using namespace studium;

namespace {

struct Release {
    const char* name;
    bool memoria, praesentatio, diarium, lixeira;
};
constexpr Release kReleases[] = {
    {"0.6.0", false, false, false, false}, {"0.8.0", true, true, true, false}, {"0.10.0", true, true, true, false},
    {"0.12.0", true, true, true, true},    {"0.13.0", true, true, true, true},
};

std::string bytes_of(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

// The SHA-256 of every file under `root`. The index of each Git repository is left out: Git refreshes the times it
// keeps there whenever it looks at a folder whose files were just unpacked, and that says nothing of the data.
void fingerprints(const std::string& root, const std::string& relative, std::map<std::string, std::string>& out) {
    for (const files::Entry& e : files::list(files::join(root, relative))) {
        const std::string path = relative.empty() ? e.name : relative + "/" + e.name;
        if (e.link) {
            out[path] = "link";
        } else if (e.directory) {
            fingerprints(root, path, out);
        } else if (e.name != "index" || files::name(relative) != ".git") {
            out[path] = sha256(bytes_of(files::join(root, path)));
        }
    }
}
std::map<std::string, std::string> fingerprints(const std::string& root) {
    std::map<std::string, std::string> out;
    fingerprints(root, "", out);
    return out;
}

Result command(Workspace& ws, std::string_view name, std::vector<std::string> words,
               std::map<std::string, std::string, std::less<>> options = {}) {
    Context c{ws, "compat", false};
    for (const Command& cmd : commands())
        if (cmd.name == name) return cmd.run(c, Arguments{std::move(words), std::move(options)});
    throw Error("Comando ausente: " + std::string(name));
}

}  // namespace

TEST(fixtures_das_versoes_anteriores) {
    for (const Release& v : kReleases) {
        fixture::Temporary t;
        const std::string archive = std::string(STUDIUM_SOURCE) + "/tests/fixtures/compat/" + v.name + ".tar.gz";
        const auto unpacked = process::capture({"tar", "-xzf", archive, "-C", t.path});
        if (!unpacked.ok()) {
            check::fail(archive.c_str(), 0, "não foi possível extrair: " + unpacked.err);
            continue;
        }
        const std::string root = t.path + "/Pesquisa", project = root + "/Proiecta/compat";
        EQUAL(text::trim(bytes_of(root + "/.versao-da-fixture")), std::string(v.name));
        const auto before = fingerprints(root);

        // Read: every part opens, nothing is unreadable, nothing is written.
        Workspace ws(root);
        for (const settings::Issue& i : settings::review(ws))
            if (i.critical) check::fail(v.name, 0, "configuração: " + i.text);
        CHECK(ws.unreadable_projects().empty());
        const Project p = ws.project("compat");
        EQUAL(p.title, std::string("Estudo de compatibilidade"));
        CHECK(p.raw.find("campo_de_teste") != nullptr);
        History history(project);
        history.load();
        CHECK(history.problem().empty());
        CHECK(!history.versions().empty());
        Agenda agenda(project);
        agenda.load();
        CHECK(agenda.entries().size() >= 2);
        const auto records = bib::list(ws, "compat");
        CHECK(records.size() == 1 && records.front().key == "lamport1978" && records.front().problem.empty());
        CHECK(notae::unreadable(ws, "compat").empty());
        bool method = false;
        for (const notae::Note& n : notae::list(ws, "compat")) method = method || n.id == "metodo";
        CHECK(method);
        const memoria::Deck deck = memoria::load(project);
        CHECK(deck.problems.empty());
        if (v.memoria) CHECK(!deck.cards.empty());
        for (const praesentatio::Package& k : praesentatio::list(project)) CHECK(k.problem.empty());
        if (v.praesentatio) CHECK(!praesentatio::list(project).empty());
        if (v.diarium) CHECK(!diarium::entries(ws).empty());
        if (v.lixeira) EQUAL(lixeira::entries(ws).size(), size_t{1});
        for (const char* address : {"=000", "compat", "compat/agenda", "compat/bibliotheca", "compat/notae",
                                    "compat/versoes", "compat/ficha"}) {
            fixture::Screen s(ws, 100, 30, address);
            CHECK(!s.text().empty());
        }
        const auto read = fingerprints(root);
        for (const auto& [path, sha] : before) {
            const auto found = read.find(path);
            if (found == read.end() || found->second != sha) check::fail(v.name, 0, "a leitura alterou " + path);
        }
        EQUAL(read.size(), before.size());

        // The first change: recorded as a version; what this version does not know stays; the origin of the
        // project, where there was one, keeps every byte.
        const std::string origin = project + "/.studium/origem.json";
        const bool had_origin = files::is_file(origin);
        const std::string origin_before = had_origin ? bytes_of(origin) : "";
        const size_t versions = history.versions().size();
        command(ws, "agenda nova", {"Conferir a migração", "2027-03-26"});
        History after(project);
        after.load();
        EQUAL(after.versions().size(), versions + 1);
        const Json ficha = Json::parse(bytes_of(project + "/project.json"));
        const Json* kept = ficha.find("campo_de_teste");
        CHECK(kept && kept->str("origem") == "fixture");
        CHECK(files::is_file(origin));
        if (had_origin) EQUAL(bytes_of(origin), origin_before);
        Agenda again(project);
        again.load();
        EQUAL(again.entries().size(), agenda.entries().size() + 1);
    }
}

int main(int argc, char** argv) { return check::run(argc, argv); }
