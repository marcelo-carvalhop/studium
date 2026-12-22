// The Contributor Roles Taxonomy (CRediT, ANSI/NISO Z39.104-2022): fourteen roles that say what each person did in
// a piece of research, and that many journals ask for, as a statement, when an article is submitted. Optional:
// nothing asks for it, and a project without roles lacks nothing.
//
// The roles of a project are events of its origin (core/origem): "papel" gives one to a person, "papel retirado"
// takes it away, and the roles in force are what the events say, in their order. Who gave which role to whom, and
// when, stays in the history and travels with the copy; a correction is one more event, never an erasure.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "app/commands.hpp"
#include "core/origem.hpp"
#include "core/workspace.hpp"

namespace studium::credito {

struct Role {
    std::string_view id;                    // "conceptualization": https://credit.niso.org/contributor-roles/<id>/
    std::string_view key;                   // "conceitualizacao": what one types
    std::string_view label;                 // "Conceitualização"
    std::string_view english;               // "Conceptualization", as CRediT names it
    std::string_view definition;            // one line, in Portuguese
    std::string_view group;                 // the section of the form of a person: "IDEIA E MÉTODO", "PESQUISA"...
    std::vector<std::string_view> aliases;  // other words for it: "orientacao" for Supervisão
};

const std::vector<Role>& roles();  // in the order of CRediT, the order of every statement
const Role* by_id(std::string_view id);
// The roles a typed word can be: a key, a label or an English name, with or without accents, or the start of one
// (four letters or more). Several when the word is ambiguous ("escrita"), none when it is no role.
std::vector<const Role*> matches(std::string_view typed);
std::string url(const Role& r);

enum class Standing { Original, Coauthor, Collaborator };
std::string_view standing_label(Standing s);  // "autoria original", "coautoria", "colaboração"

// What each person does in the project, as the events of the origin say now: the authorship first, in its order,
// with or without roles; then those who collaborated without authorship and have a role.
struct Contribution {
    std::string person;
    Standing standing = Standing::Original;
    std::vector<const Role*> roles;  // in the order of CRediT
};
std::vector<Contribution> contributions(const origem::Origin& o);
bool any(const origem::Origin& o);  // some role is recorded

// "Marina Duarte: Conceitualização, Metodologia. Heitor Valadares: Supervisão." Collaboration without authorship
// comes last, apart. In English, with the names of CRediT. "" when no role is recorded.
std::string statement(const origem::Origin& o, bool english);

std::vector<Command> commands();

}  // namespace studium::credito
