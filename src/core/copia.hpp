// The copy of a whole project in one file (.studium), to be opened by another Studium: every file of the project,
// the history of its versions (a Git bundle, with the author and the date of each change) and a manifest with the
// SHA-256 of each file and the origin of the project. It is a tar stream compressed by gzip, readable by any tar;
// the manifest comes first, so that a copy can be described without being opened.
//
// Importing checks everything before anything reaches the workspace: the format, every name (no link, no path that
// leaves the copy), every size and fingerprint, the history, and the origin against its own history. A copy whose
// declared authorship differs from what its history recorded is refused.
//
// A backup (core/backup) is another thing: the whole workspace, kept for safety, encrypted or not, never opened as
// a project. Both write through the same checked stream (tar::Stream), the same reader and writer (files::Input,
// files::Output) and the same SHA-256 (files::sha256_of).
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/command.hpp"
#include "core/assinatura.hpp"
#include "core/origem.hpp"
#include "core/workspace.hpp"

namespace studium::copia {

inline constexpr std::string_view kExtension = ".studium";
inline constexpr std::string_view kFolder = "Copias";  // in the workspace: where copies are written and found
inline constexpr std::string_view kManifest = "studium/manifesto.json";
inline constexpr std::string_view kBundle = "studium/historico.bundle";
inline constexpr std::string_view kSignature = "studium/manifesto.sig";  // right after the manifest, when signed
inline constexpr std::string_view kReceived = ".studium/copias";  // in a project: manifests of the copies it came from

struct File {  // one file of the project, as the manifest describes it
    std::string path;
    std::uint64_t bytes = 0;
    std::string sha256;
    std::string modified;          // ISO date and time of the file
    std::string created, creator;  // the version that brought it, when the project has history
};

struct Manifest {
    std::string studium;             // the version that wrote it
    std::string exported, exporter;  // when, and the name configured where it was written
    std::string project, title;
    origem::Origin origin;
    bool history = false;
    std::string bundle_sha256, head;
    std::uint64_t bundle_bytes = 0;
    std::vector<std::string> roots;
    long versions = 0;
    long pending = 0;  // files changed after the last version
    std::vector<File> files;
    std::vector<std::string> folders;
    std::uint64_t total = 0;  // bytes of the files
    // Who signed the manifest, with which key: the signature itself comes in its own entry, kSignature.
    std::string signer, signer_key, signer_fingerprint;
    bool signed_copy() const { return !signer_key.empty(); }

    Json json() const;
    static Manifest from(const Json& j);  // throws Error on anything out of place
};

struct Summary {       // what the person sees of a copy
    std::string file;  // absolute path
    std::uint64_t bytes = 0;
    long long modified = 0;
    Manifest manifest;
    std::string fingerprint;  // SHA-256 of the whole file, once read through
    bool verified = false;
    struct Signature {
        enum State { None, Good, Bad, Unchecked } state = None;
        std::string why;  // why it is bad, or could not be checked
        assinatura::Trust trust = assinatura::Trust::New;
        std::string trust_detail;
    } signature;
};

struct Exported {
    std::string file;
    std::string fingerprint;
    std::uint64_t bytes = 0;
    size_t files = 0;
    long versions = 0;
    std::vector<std::string> skipped;  // what stayed out, and why: "Notae/x.org~ (cópia de segurança de editor)"
    std::string signer, signer_fingerprint;  // empty when the copy went unsigned
};

struct Contents {  // what a copy of the project would take, before it is written
    size_t files = 0, folders = 0, private_notes = 0;
    std::uint64_t bytes = 0;
    long versions = 0, pending = 0;
    std::vector<std::string> skipped;
};

std::string folder(const Workspace& w);  // <workspace>/Copias
Contents survey(const Workspace& w, const std::string& id);
// With a key, the manifest is signed by it, in the name configured here; the key must be in the origin already.
Exported write(const Workspace& w, const std::string& id, const std::string& destination = {},
               const assinatura::Key* key = nullptr);
// The manifest and its signature alone: fast, nothing else verified. With a workspace, the signature is weighed
// against the keys known there.
Summary describe(const std::string& file, const Workspace* w = nullptr);
Summary verify(const Workspace& w, const std::string& file);  // everything read and checked; throws on the first fault
struct Imported {
    std::string id;
    Summary summary;
};
// A copy already imported here (the same file, by its SHA-256) is refused, saying as which project; with `again`
// it becomes an independent project, under `as`.
Imported import(const Workspace& w, const std::string& file, const std::string& as = {}, bool again = false);
// The project of this workspace that came from the copy with this SHA-256, and when: "" when none did.
std::pair<std::string, std::string> imported_as(const Workspace& w, std::string_view fingerprint);
std::vector<Summary> received(const Workspace& w);  // the copies in <workspace>/Copias, newest first

std::vector<Command> commands();

}  // namespace studium::copia
