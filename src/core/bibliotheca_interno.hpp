// What the parts of the Bibliotheca share among themselves: the metadata from outside, in
// bibliotheca_metadados.cpp, and the normal form of identifiers, in bibliotheca.cpp. Not a public interface:
// core/bibliotheca.hpp is.
#pragma once
#include <string>
#include <string_view>

#include "base/json.hpp"
#include "core/bibliotheca.hpp"

namespace studium::bib {

// Identifiers in the form they are compared in: ISBN-13 with its check digit, DOI and arXiv without their prefixes.
std::string compact_isbn(std::string value);
std::string canonical_isbn(std::string value);  // "" when the check digit does not match
std::string lower_id(std::string key, std::string value);

// What a provider answered, already in the fields of a record.
struct Lookup {
    Json data;
    std::string provider;
};
std::string normalize_doi(std::string doi);  // throws when it is not a DOI
std::string pmid_id(std::string value);
std::string encode_url(const std::string& s);
// curl, with the limits of time and size of a lookup; throws with the service's name.
Json fetch_json(const std::string& url, const std::string& service);
Lookup lookup(std::string doi);                                     // Crossref, then DataCite
Lookup lookup_identifier(std::string kind, const std::string& id);  // doi, pmid, isbn or arxiv
Json from_csl(const Json& j);                                       // CSL JSON to the fields of a record
std::string val(const Json& j, std::string_view k);
// Fills the empty fields of `rec` (or all of them, with `replace`) and records where each came from; returns how many.
int merge_metadata(Record& rec, const Json& data, const std::string& provider, bool replace = false);

}  // namespace studium::bib
