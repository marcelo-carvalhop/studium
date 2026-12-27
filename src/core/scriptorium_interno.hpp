// What the files of the Scriptorium's texts share (core/scriptorium*.cpp): the small readers of a line and of a
// path, and the state of the reading. Not for other modules: they see core/scriptorium.hpp.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/command.hpp"
#include "core/genres.hpp"
#include "core/scriptorium.hpp"

namespace studium::scriptorium::texts {

int integer(std::string_view s, int fallback = 0);

std::string fingerprint(std::string_view s);

bool begins(std::string_view s, std::string_view p);

std::string value(std::string_view s);

std::string resolve(const std::string& root, const std::string& origin, const std::string& relative);

int heading(std::string_view s);

bool private_heading(const std::string& low);

std::string block_end(const std::string& t);

bool private_block(const std::string& t);

void image_info(const std::string& full, Figure& f);

std::string root(const Workspace& w, const std::string& p);

Json state(const Workspace& w, const std::string& p);

void save(const Workspace& w, const std::string& p, const std::string& path, const Progress& pr);

std::vector<const Piece*> flat(const std::vector<Page>& pages);

std::string path_arg(const Arguments& a, bool principal = false);

Result said_result(std::string message);

Result changed(std::string message);

// Where a new text goes when no position is given: an abstract after the texts that open the work, a conclusion
// at the end, anything else before the first text that closes it.
int position_by_form(const std::vector<Manuscript>& docs, const genres::Genre& genre);

}  // namespace studium::scriptorium::texts
