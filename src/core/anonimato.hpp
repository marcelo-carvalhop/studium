// What may identify the authorship in a package for blind review (PRE-002): the names of the authorship and of the
// advisors, the institution, e-mails, ORCID, sections of acknowledgements and the works of the authorship among the
// references. A list to look at, never a promise: the text itself, the figures and the subject can still say who
// wrote it, and only the person can judge that.
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace studium {
class Workspace;
}

namespace studium::anonimato {

struct Term {
    std::string text;  // as written in the project: "Ana Lima", "UFRGS"
    std::string kind;  // "nome da autoria", "orientação", "instituição"
};

struct Hit {
    std::string file;  // inside the publication
    int line = 0;      // one based; 0 when the file is not text
    std::string kind;  // "nome da autoria", "e-mail", "ORCID", "agradecimentos", "autocitação", ...
    std::string found;
};

// The names and institutions of the project, and the surname of each name as a term of its own.
std::vector<Term> terms_of(const Workspace& w, const std::string& project);

// Every line of a text that carries one of the terms, an e-mail, an ORCID, or a heading of acknowledgements.
std::vector<Hit> scan_text(const std::vector<Term>& terms, std::string_view file, std::string_view text);

// The terms inside the bytes of a file that is not text: metadata left by the program that made it.
std::vector<Hit> scan_bytes(const std::vector<Term>& terms, std::string_view file, std::string_view bytes);

// A surname of the authorship among the authors of a reference.
bool cites_authorship(const std::vector<Term>& terms, std::string_view authors);

}  // namespace studium::anonimato
