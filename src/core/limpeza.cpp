#include "core/limpeza.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <set>

#include "base/files.hpp"
#include "base/text.hpp"

namespace studium::limpeza {

namespace {

uint8_t at8(std::string_view s, size_t i) { return static_cast<uint8_t>(s[i]); }

uint32_t be32(std::string_view s, size_t i) {
    return (uint32_t(at8(s, i)) << 24) | (uint32_t(at8(s, i + 1)) << 16) | (uint32_t(at8(s, i + 2)) << 8) |
           uint32_t(at8(s, i + 3));
}

Cleaned unreadable(std::string format, std::string_view in) {
    Cleaned c;
    c.format = std::move(format);
    c.bytes.assign(in);
    c.verifiable = false;
    return c;
}

// The first directory of a TIFF block (EXIF), read without trusting any offset: the GPS directory (0x8825) and the
// orientation (0x0112).
struct Exif {
    bool gps = false;
    int orientation = 1;
};

Exif read_exif(std::string_view tiff) {
    Exif e;
    if (tiff.size() < 8) return e;
    const bool little = tiff.substr(0, 2) == "II";
    if (!little && tiff.substr(0, 2) != "MM") return e;
    const auto u16 = [&](size_t i) -> uint32_t {
        if (i + 2 > tiff.size()) return 0;
        const uint32_t a = at8(tiff, i), b = at8(tiff, i + 1);
        return little ? (b << 8 | a) : (a << 8 | b);
    };
    const auto u32 = [&](size_t i) -> uint32_t {
        if (i + 4 > tiff.size()) return 0;
        return little ? (u16(i + 2) << 16 | u16(i)) : (u16(i) << 16 | u16(i + 2));
    };
    const uint32_t ifd = u32(4);
    if (ifd < 8 || ifd + 2 > tiff.size()) return e;
    const uint32_t n = std::min<uint32_t>(u16(ifd), 512);
    for (uint32_t i = 0; i < n; ++i) {
        const size_t entry = ifd + 2 + size_t(i) * 12;
        if (entry + 12 > tiff.size()) break;
        const uint32_t tag = u16(entry);
        if (tag == 0x8825) e.gps = true;
        if (tag == 0x0112) e.orientation = static_cast<int>(u16(entry + 8));
    }
    return e;
}

void exif_found(Cleaned& c, std::string_view tiff) {
    const Exif e = read_exif(tiff);
    c.removed.push_back(e.gps ? "EXIF com GPS" : "EXIF");
    if (e.orientation > 1 && e.orientation <= 8)
        c.notes.push_back(
            "a orientação da foto estava no EXIF e saiu com ele: a imagem pode aparecer girada; gire o original");
}

// PNG: the chunks that draw the image stay, and the ancillary ones that say how to show its colours; text, EXIF,
// time, content credentials and what the format does not name go.
Cleaned png(std::string_view in) {
    static const std::set<std::string> keep = {"tRNS", "gAMA", "cHRM", "sRGB", "iCCP", "sBIT", "bKGD", "pHYs",
                                               "hIST", "acTL", "fcTL", "fdAT", "cICP", "mDCV", "cLLI"};
    Cleaned c;
    c.format = "png";
    c.bytes.assign(in.substr(0, 8));
    size_t at = 8;
    bool end = false;
    while (!end) {
        if (at + 12 > in.size()) return unreadable("png", in);
        const uint32_t length = be32(in, at);
        if (length > in.size() - at - 12) return unreadable("png", in);
        const std::string type(in.substr(at + 4, 4));
        for (char ch : type)
            if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z'))) return unreadable("png", in);
        const bool critical = type[0] >= 'A' && type[0] <= 'Z';
        if (critical || keep.count(type)) {
            c.bytes.append(in.substr(at, 12 + size_t(length)));
        } else if (type == "tEXt" || type == "zTXt" || type == "iTXt") {
            const std::string_view data = in.substr(at + 8, length);
            c.removed.push_back("texto PNG: " + text::printable(data.substr(0, std::min<size_t>(data.find('\0'), 40))));
        } else if (type == "eXIf") {
            exif_found(c, in.substr(at + 8, length));
        } else {
            c.removed.push_back(type == "tIME" ? "data de modificação" : "bloco PNG " + type);
        }
        end = type == "IEND";
        at += 12 + size_t(length);
    }
    if (at < in.size()) c.removed.push_back("dados depois do fim da imagem");
    return c;
}

// JPEG: JFIF (APP0), the colour profile (APP2 ICC) and Adobe's colour transform (APP14) stay; EXIF, XMP, IPTC, the
// other application segments and the comments go, and so does what comes after the end of the image (phones put a
// second picture there, with its own EXIF).
Cleaned jpeg(std::string_view in) {
    Cleaned c;
    c.format = "jpeg";
    c.bytes.assign(in.substr(0, 2));
    size_t at = 2;
    while (true) {
        if (at + 2 > in.size() || at8(in, at) != 0xFF) return unreadable("jpeg", in);
        while (at + 2 < in.size() && at8(in, at + 1) == 0xFF) ++at;  // fill bytes
        const uint8_t marker = at8(in, at + 1);
        if (marker == 0xD9) {  // end of image
            c.bytes.append(in.substr(at, 2));
            if (at + 2 < in.size()) c.removed.push_back("dados depois do fim da imagem");
            return c;
        }
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            c.bytes.append(in.substr(at, 2));
            at += 2;
            continue;
        }
        if (at + 4 > in.size()) return unreadable("jpeg", in);
        const size_t length = (size_t(at8(in, at + 2)) << 8) | at8(in, at + 3);
        if (length < 2 || at + 2 + length > in.size()) return unreadable("jpeg", in);
        const std::string_view data = in.substr(at + 4, length - 2);
        const bool app = marker >= 0xE0 && marker <= 0xEF;
        const bool icc = marker == 0xE2 && data.substr(0, 12) == std::string_view("ICC_PROFILE\0", 12);
        if (marker == 0xFE) {
            c.removed.push_back("comentário");
        } else if (app && marker != 0xE0 && marker != 0xEE && !icc) {
            if (marker == 0xE1 && data.substr(0, 6) == std::string_view("Exif\0\0", 6))
                exif_found(c, data.substr(6));
            else
                c.removed.push_back(marker == 0xE1   ? "XMP"
                                    : marker == 0xED ? "IPTC"
                                                     : "segmento APP" + std::to_string(marker - 0xE0));
        } else {
            c.bytes.append(in.substr(at, 2 + length));
        }
        at += 2 + length;
        if (marker == 0xDA) {  // the scan: coded data up to the next marker
            const size_t start = at;
            while (at + 1 < in.size() && !(at8(in, at) == 0xFF && at8(in, at + 1) != 0x00 &&
                                           !(at8(in, at + 1) >= 0xD0 && at8(in, at + 1) <= 0xD7)))
                ++at;
            if (at + 1 >= in.size()) return unreadable("jpeg", in);
            c.bytes.append(in.substr(start, at - start));
        }
    }
}

// GIF: the images and their colours stay, with the looping of animations; comments and the other application
// blocks (XMP among them) go.
Cleaned gif(std::string_view in) {
    Cleaned c;
    c.format = "gif";
    if (in.size() < 13) return unreadable("gif", in);
    size_t at = 13;
    if (at8(in, 10) & 0x80) at += 3u * (2u << (at8(in, 10) & 7));
    if (at > in.size()) return unreadable("gif", in);
    c.bytes.assign(in.substr(0, at));
    // Sub-blocks from `i`: the position after the terminator, or npos.
    const auto blocks = [&](size_t i) -> size_t {
        while (i < in.size()) {
            const size_t n = at8(in, i);
            if (n == 0) return i + 1;
            i += 1 + n;
        }
        return std::string::npos;
    };
    while (true) {
        if (at >= in.size()) return unreadable("gif", in);
        const uint8_t kind = at8(in, at);
        if (kind == 0x3B) {
            c.bytes.push_back(';');
            if (at + 1 < in.size()) c.removed.push_back("dados depois do fim da imagem");
            return c;
        }
        if (kind == 0x21) {
            if (at + 2 > in.size()) return unreadable("gif", in);
            const uint8_t label = at8(in, at + 1);
            const size_t end = blocks(at + 2);
            if (end == std::string::npos) return unreadable("gif", in);
            const std::string_view id =
                label == 0xFF && at + 14 <= in.size() ? in.substr(at + 3, 11) : std::string_view();
            const bool kept = label == 0xF9 || label == 0x01 || id == "NETSCAPE2.0" || id == "ANIMEXTS1.0" ||
                              id.substr(0, 8) == "ICCRGBG1";
            if (kept)
                c.bytes.append(in.substr(at, end - at));
            else
                c.removed.push_back(label == 0xFE ? "comentário"
                                    : id.substr(0, 8) == "XMP Data"
                                        ? "XMP"
                                        : "bloco de aplicação " + text::printable(id.substr(0, 8)));
            at = end;
            continue;
        }
        if (kind != 0x2C || at + 10 > in.size()) return unreadable("gif", in);
        size_t i = at + 10;
        if (at8(in, at + 9) & 0x80) i += 3u * (2u << (at8(in, at + 9) & 7));
        if (i + 1 > in.size()) return unreadable("gif", in);
        const size_t end = blocks(i + 1);  // after the LZW code size
        if (end == std::string::npos) return unreadable("gif", in);
        c.bytes.append(in.substr(at, end - at));
        at = end;
    }
}

// Lower case of the ASCII letters only: the positions stay those of the original.
std::string ascii_lower(std::string_view s) {
    std::string out(s);
    for (char& ch : out)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return out;
}

// The value of the attribute that starts at `at` (the position of its name), with its quotes; npos when broken.
size_t value_end(const std::string& s, size_t quote) {
    if (quote >= s.size() || (s[quote] != '"' && s[quote] != '\'')) return std::string::npos;
    return s.find(s[quote], quote + 1);
}

std::string tag_at(const std::string& lower, size_t at) {
    const size_t open = lower.rfind('<', at);
    if (open == std::string::npos) return {};
    size_t k = open + 1;
    while (k < lower.size() &&
           (std::isalnum(static_cast<unsigned char>(lower[k])) || lower[k] == ':' || lower[k] == '-'))
        ++k;
    return lower.substr(open + 1, k - open - 1);
}

// SVG: what draws stays; the metadata, the comments and the attributes of the editors that keep file names go.
// A script, a handler, a foreign object, an entity or a resource fetched from outside is active content: said.
Cleaned svg(std::string_view in) {
    Cleaned c;
    c.format = "svg";
    std::string s(in);
    // Each kind of block is cut in one pass, from a copy whose positions are those of the text.
    const auto cut_blocks = [&](const std::string& open, const std::string& close, const std::string& what) {
        const std::string lower = ascii_lower(s);
        std::string out;
        size_t from = 0;
        for (size_t at = lower.find(open); at != std::string::npos; at = lower.find(open, from)) {
            const size_t end = lower.find(close, at + open.size());
            if (end == std::string::npos) break;
            out.append(s, from, at - from);
            from = end + close.size();
            c.removed.push_back(what);
        }
        if (from == 0) return;
        out.append(s, from, std::string::npos);
        s = std::move(out);
    };
    cut_blocks("<!--", "-->", "comentário");
    cut_blocks("<metadata", "</metadata>", "metadados SVG");
    cut_blocks("<sodipodi:namedview", "</sodipodi:namedview>", "configuração do Inkscape");
    for (const std::string attribute : {"sodipodi:docname", "sodipodi:absref", "inkscape:export-filename",
                                        "inkscape:export-xdpi", "inkscape:export-ydpi", "inkscape:version"}) {
        const std::string needle = attribute + "=";
        for (size_t at = s.find(needle); at != std::string::npos; at = s.find(needle, at)) {
            const size_t end = value_end(s, at + needle.size());
            if (end == std::string::npos) break;
            const size_t from = at > 0 && std::isspace(static_cast<unsigned char>(s[at - 1])) ? at - 1 : at;
            s.erase(from, end + 1 - from);
            at = from;
            c.removed.push_back("atributo " + attribute);
        }
    }
    const std::string lower = ascii_lower(s);
    if (lower.find("<script") != std::string::npos) c.active.push_back("script");
    if (lower.find("<foreignobject") != std::string::npos) c.active.push_back("foreignObject");
    if (lower.find("<!entity") != std::string::npos) c.active.push_back("declaração de entidade");
    if (lower.find("javascript:") != std::string::npos) c.active.push_back("endereço javascript:");
    for (size_t at = 0; (at = lower.find(" on", at)) != std::string::npos; at += 3) {
        size_t k = at + 3;
        while (k < lower.size() && lower[k] >= 'a' && lower[k] <= 'z') ++k;
        if (k > at + 3 && k < lower.size() && lower[k] == '=') {
            c.active.push_back("atributo " + lower.substr(at + 1, k - at - 1));
            break;
        }
    }
    // References: inside the file (#id) or embedded (data:) are part of it; a link is to look at; anything else is
    // fetched when the figure is opened.
    std::set<std::string> said;
    for (const std::string attribute : {"href=", "src="})
        for (size_t at = lower.find(attribute); at != std::string::npos; at = lower.find(attribute, at + 1)) {
            if (at > 0 && std::isalnum(static_cast<unsigned char>(lower[at - 1]))) continue;
            const size_t end = value_end(lower, at + attribute.size());
            if (end == std::string::npos) continue;
            const std::string value = text::trim(s.substr(at + attribute.size() + 1, end - at - attribute.size() - 1));
            if (value.empty() || value[0] == '#' || text::starts_with(ascii_lower(value), "data:")) continue;
            const std::string what = text::clip(value, 60);
            if (!said.insert(what).second) continue;
            if (tag_at(lower, at) == "a")
                c.notes.push_back("link para " + what);
            else
                c.active.push_back("busca " + what);
        }
    for (const std::string css : {"url(", "@import"})
        for (size_t at = lower.find(css); at != std::string::npos; at = lower.find(css, at + 1)) {
            size_t k = at + css.size();
            while (k < lower.size() && (lower[k] == ' ' || lower[k] == '"' || lower[k] == '\'')) ++k;
            if (k < lower.size() && (lower[k] == '#' || lower.compare(k, 5, "data:") == 0)) continue;
            const size_t end = lower.find_first_of("\"') ;", k);
            const std::string what = text::clip(s.substr(k, (end == std::string::npos ? s.size() : end) - k), 60);
            if (what.empty() || !said.insert(what).second) continue;
            c.active.push_back("busca " + what);
        }
    c.bytes = std::move(s);
    return c;
}

}  // namespace

std::string_view reader(std::string_view format) {
    if (format == "png") return "leitor de PNG do Studium";
    if (format == "jpeg") return "leitor de JPEG do Studium";
    if (format == "gif") return "leitor de GIF do Studium";
    if (format == "svg") return "leitor de SVG do Studium";
    if (format == "texto") return "texto, sem metadados";
    return {};
}

namespace {

// "comentário", "comentário", "EXIF" → "comentário (2)", "EXIF".
std::vector<std::string> tally(const std::vector<std::string>& list) {
    std::vector<std::string> order;
    std::map<std::string, int> count;
    for (const std::string& x : list)
        if (count[x]++ == 0) order.push_back(x);
    for (std::string& x : order)
        if (count[x] > 1) x += " (" + std::to_string(count[x]) + ")";
    return order;
}

Cleaned read(std::string_view name, std::string_view bytes) {
    const std::string ext = files::extension(name);
    if (ext == ".png")
        return bytes.size() >= 8 && bytes.substr(0, 8) == std::string_view("\x89PNG\r\n\x1a\n", 8)
                   ? png(bytes)
                   : unreadable("png", bytes);
    if (ext == ".jpg" || ext == ".jpeg")
        return bytes.size() >= 4 && at8(bytes, 0) == 0xFF && at8(bytes, 1) == 0xD8 ? jpeg(bytes)
                                                                                   : unreadable("jpeg", bytes);
    if (ext == ".gif")
        return bytes.substr(0, 6) == "GIF87a" || bytes.substr(0, 6) == "GIF89a" ? gif(bytes) : unreadable("gif", bytes);
    if (ext == ".svg") return svg(bytes);
    if (ext == ".csv" || ext == ".tsv" || ext == ".txt" || ext == ".md" || ext == ".org" || ext == ".tex" ||
        ext == ".bib")
        return {"texto", std::string(bytes), {}, {}, {}, true};
    return unreadable(ext.empty() ? "sem extensão" : ext.substr(1), bytes);
}

}  // namespace

Cleaned clean(std::string_view name, std::string_view bytes) {
    Cleaned c = read(name, bytes);
    c.removed = tally(c.removed);
    return c;
}

}  // namespace studium::limpeza
