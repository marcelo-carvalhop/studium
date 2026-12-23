// Local workspace: plain files are the source of truth. No interface and no network code here.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/json.hpp"
#include "core/catalog.hpp"

namespace studium {

inline constexpr int kWorkspaceSchema = 1;
inline constexpr int kProjectSchema = 2;  // 1 (v0.1.1) is still read; it is upgraded when the record is edited

struct Project {
    std::string problem;  // why project.json could not be read; only in unreadable_projects()
    std::string id;
    std::string title;
    std::string description;
    std::string created;
    std::string status = "ativo";
    std::string visibility = "private";
    // schema 2
    std::string nature;  // key of natures()
    std::string area;
    std::string institution;
    std::string department;
    std::string programme;  // the course, or the graduate programme
    std::string advisor;
    std::string co_advisor;
    std::string question;
    std::string keywords;
    std::string citation;
    std::string start;                 // ISO date
    std::vector<std::string> authors;  // the original authorship, then coauthors: a mirror of core/origem
    int schema = kProjectSchema;
    Json raw;  // keeps keys this version does not know

    Date start_date() const;  // start, or the creation date
    Json json() const;
};

struct Draft {  // answers of the "novo projeto" panel
    std::string title, id, description, nature, area, institution, department, programme, advisor, co_advisor;
    std::string question, keywords, citation;
    std::optional<Date> start, delivery;
    bool milestones = false;
    bool versioned = true;
};

struct Document {
    std::string project;
    std::string path;  // relative to the project
    std::string title;
    uintmax_t size = 0;
    long long modified = 0;
};

struct Item {  // one line of a directory listing
    std::string path;
    std::string name;
    std::string title;  // documents only
    bool directory = false;
    bool readable = false;
    uintmax_t size = 0;
    long long modified = 0;
    int children = 0;  // directories only
};

struct Match {
    std::string project;
    std::string path;
    int line = 0;
    std::string excerpt;
};

struct Reference {  // one BibTeX entry
    std::string key, type, author, title, year;
};

std::string check_id(std::string_view value);
std::string single_line(std::string_view value, std::string_view label, size_t maximum = 160, bool empty = false);

class Workspace {
public:
    explicit Workspace(std::string_view root = {});  // argument, STUDIUM_HOME, ~/Studium

    const std::string& root() const { return root_; }
    bool initialized() const;
    void init(std::optional<std::string> author = {}, std::optional<std::string> editor = {});

    Json config() const;
    std::string setting(std::string_view key, std::string_view fallback = {}) const;  // never throws
    void configure(std::string_view key, std::string_view value) const;
    void configure(const std::vector<std::pair<std::string, std::string>>& values) const;

    std::vector<Project> projects() const;  // the readable ones: one bad project.json does not hide the others
    // Project folders whose project.json cannot be read, each with the reason in `problem`: shown, never opened.
    std::vector<Project> unreadable_projects() const;
    Project project(std::string_view id) const;
    bool has_project(std::string_view id) const;
    std::string project_path(std::string_view id) const;
    Project create(const Draft& draft);
    void save(const Project& project) const;
    std::optional<std::string> project_at(const std::string& directory) const;  // the project that contains a path

    Document new_document(std::string_view project, std::string_view title, std::string_view kind = "nota");
    std::vector<Document> documents(std::string_view project, std::string_view module = {}) const;
    std::vector<Item> list(std::string_view project, std::string_view relative = {}) const;
    std::string document_path(std::string_view project, std::string_view relative) const;
    std::vector<Match> search(std::string_view query, std::string_view project = {}, int limit = 100) const;
    std::vector<Reference> references(std::string_view project) const;

    std::vector<std::string> editor_command() const;
    static std::vector<std::string> check_editor(std::string_view command);

private:
    std::string config_file() const;
    std::string root_;
};

std::string document_title(const std::string& path);            // #+TITLE, first Markdown heading, or the file name
std::vector<Reference> parse_bibtex(std::string_view content);  // key, type, author, title and year of each entry
long count_words(std::string_view text);

}  // namespace studium
