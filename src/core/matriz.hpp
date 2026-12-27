// Literature matrices (BIB-001): references of the Bibliotheca in rows, columns the person names, and cells the
// person writes, a short text or a note of the Notae as evidence. A module of its own, above both of them.
#pragma once
#include "core/command.hpp"

namespace studium::matriz {

std::vector<Command> commands();  // matriz nova, lista, mostra, inclui, retira, restaura, define, coluna, exporta

}  // namespace studium::matriz
