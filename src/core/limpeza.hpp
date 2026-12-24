// The metadata of the files that go out in a publication (PRE-003), taken off a copy: the original in the project
// never changes. PNG, JPEG and GIF lose their text, EXIF, XMP, IPTC, comments and what comes after the end of the
// image; an SVG loses its metadata, comments and the attributes where editors keep file names. What a figure would
// run or fetch when opened is said, never published. A format without a reader here is said as such: nothing
// promises it clean.
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace studium::limpeza {

struct Cleaned {
    std::string format;                // png, jpeg, gif, svg, texto, or the extension
    std::string bytes;                 // what goes out: the original when nothing could be read
    std::vector<std::string> removed;  // "EXIF com GPS", "texto PNG: Author", "comentário", "metadados SVG"
    std::vector<std::string> active;   // run or fetched when opened: "script", "atributo onload", "busca http://…"
    std::vector<std::string> notes;  // to look at, nothing blocks: "link para https://…", "orientação do EXIF: …"
    bool verifiable = true;          // false: no reader for the format, or bytes this reader does not follow
};

Cleaned clean(std::string_view name, std::string_view bytes);
std::string_view reader(std::string_view format);  // "leitor de PNG do Studium", ...; empty when none

}  // namespace studium::limpeza
