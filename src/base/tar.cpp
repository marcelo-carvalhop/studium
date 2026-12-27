#include "base/tar.hpp"

#include "base/text.hpp"

#include <algorithm>
#include <cstring>

#include "base/error.hpp"

namespace studium::tar {

namespace {

constexpr std::size_t kBlock = 512;
constexpr std::uint64_t kOctalMax = 077777777777ull;  // eleven octal digits: the ustar size field
constexpr std::size_t kPaxMax = 1 << 20;              // the records of one entry
constexpr std::size_t kNamesMax = 64u << 20;          // the bytes of all names together

[[noreturn]] void bad(const std::string& why) { throw Error("Cópia danificada ou fora do formato: " + why + "."); }

void put_octal(char* field, std::size_t width, std::uint64_t value) {
    // width - 1 digits and a NUL, as the readers expect
    std::memset(field, '0', width - 1);
    field[width - 1] = '\0';
    for (std::size_t i = width - 1; i-- > 0 && value;) {
        field[i] = static_cast<char>('0' + (value & 7));
        value >>= 3;
    }
}

std::string pax_record(std::string_view key, std::string_view value) {
    const std::size_t base = key.size() + value.size() + 3;  // " ", "=", "\n"
    std::size_t length = base + 1;
    while (std::to_string(length).size() + base != length) length = std::to_string(length).size() + base;
    return std::to_string(length) + " " + std::string(key) + "=" + std::string(value) + "\n";
}

std::string block_of(std::string_view name, std::uint64_t size, char type, long long modified, unsigned mode) {
    std::string b(kBlock, '\0');
    std::memcpy(b.data(), name.data(), std::min<std::size_t>(name.size(), 100));
    put_octal(b.data() + 100, 8, mode);
    put_octal(b.data() + 108, 8, 0);  // uid
    put_octal(b.data() + 116, 8, 0);  // gid
    put_octal(b.data() + 124, 12, size);
    put_octal(b.data() + 136, 12,
              modified > 0 && static_cast<std::uint64_t>(modified) <= kOctalMax ? static_cast<std::uint64_t>(modified)
                                                                                : 0);
    std::memset(b.data() + 148, ' ', 8);
    b[156] = type;
    std::memcpy(b.data() + 257, "ustar", 6);  // with its NUL
    std::memcpy(b.data() + 263, "00", 2);
    put_octal(b.data() + 329, 8, 0);
    put_octal(b.data() + 337, 8, 0);
    unsigned sum = 0;
    for (const char c : b) sum += static_cast<unsigned char>(c);
    put_octal(b.data() + 148, 7, sum);  // six digits and a NUL; the eighth byte stays a space
    b[155] = ' ';
    return b;
}

bool ascii_short(std::string_view name) {
    if (name.size() > 99) return false;
    return std::all_of(name.begin(), name.end(), [](char c) { return c > 0x20 && c < 0x7f; });
}

std::uint64_t octal(const char* field, std::size_t width, const char* what) {
    if (static_cast<unsigned char>(field[0]) & 0x80) bad(std::string(what) + " em notação binária");
    std::size_t i = 0;
    while (i < width && field[i] == ' ') ++i;
    std::uint64_t value = 0;
    std::size_t digits = 0;
    for (; i < width && field[i] >= '0' && field[i] <= '7'; ++i) {
        if (++digits > 12) bad(std::string(what) + " longo demais");
        value = value * 8 + static_cast<std::uint64_t>(field[i] - '0');
    }
    for (; i < width; ++i)
        if (field[i] != '\0' && field[i] != ' ') bad(std::string(what) + " ilegível");
    return value;
}

std::string field(const char* p, std::size_t width) {
    std::size_t n = 0;
    while (n < width && p[n] != '\0') ++n;
    return std::string(p, n);
}

}  // namespace

std::string header(std::string_view path, std::uint64_t size, bool folder, long long modified) {
    const std::string name = std::string(path) + (folder ? "/" : "");
    std::string out;
    std::string records;
    if (!ascii_short(name)) records += pax_record("path", name);
    if (size > kOctalMax) records += pax_record("size", std::to_string(size));
    if (!records.empty()) {
        out += block_of("PaxHeader", records.size(), 'x', modified, 0600);
        out += records;
        out += padding(records.size());
    }
    // Readers that know pax take the name above; the others still get a harmless short one.
    std::string fallback = ascii_short(name) ? name : "PaxName";
    out += block_of(fallback, size > kOctalMax ? 0 : size, folder ? '5' : '0', modified, folder ? 0700 : 0600);
    return out;
}

std::string padding(std::uint64_t size) { return std::string((kBlock - size % kBlock) % kBlock, '\0'); }

std::string end() { return std::string(2 * kBlock, '\0'); }

std::string checked_name(std::string_view raw, const Limits& limits) {
    std::string name(raw);
    if (!name.empty() && name.back() == '/') name.pop_back();
    if (name.empty()) bad("nome vazio");
    if (name.size() > limits.name) bad("nome longo demais");
    if (name.front() == '/') bad("caminho absoluto: " + name);
    if (!text::valid_utf8(name)) bad("nome fora do UTF-8");
    for (const char c : name)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) bad("caractere de controle num nome");
    std::size_t parts = 0;
    for (std::size_t start = 0; start <= name.size();) {
        std::size_t slash = name.find('/', start);
        if (slash == std::string::npos) slash = name.size();
        const std::string_view part(name.data() + start, slash - start);
        if (part.empty() || part == "." || part == "..") bad("caminho que sai da cópia: " + name);
        if (++parts > limits.depth) bad("pastas demais num nome");
        start = slash + 1;
    }
    return name;
}

Reader::Reader(Events events, Limits limits) : events_(std::move(events)), limits_(limits) {}

// A name once, and never a file where a folder is, or the other way round. What the names hold is bounded, so a
// crafted copy cannot fill the memory with them.
void Reader::check_place(const std::string& path, bool folder) {
    if (files_.count(path)) bad("nome repetido: " + path);
    if (!folder && folders_.count(path)) bad("pasta usada como arquivo: " + path);
    for (std::size_t slash = path.find('/'); slash != std::string::npos; slash = path.find('/', slash + 1))
        if (files_.count(path.substr(0, slash))) bad("arquivo usado como pasta: " + path);
    if (++entries_ > limits_.entries) bad("entradas demais");
    names_ += path.size();
    if (names_ > kNamesMax) bad("nomes demais");
}

void Reader::header() {
    const char* b = block_.data();
    if (std::all_of(block_.begin(), block_.end(), [](char c) { return c == '\0'; })) {
        if (++zero_blocks_ == 2) ended_ = true;
        return;
    }
    if (zero_blocks_) bad("bloco vazio no meio da cópia");
    if (std::memcmp(b + 257, "ustar", 5) != 0) bad("cabeçalho que não é ustar");
    unsigned sum = 0;
    for (std::size_t i = 0; i < kBlock; ++i) sum += i >= 148 && i < 156 ? ' ' : static_cast<unsigned char>(b[i]);
    if (octal(b + 148, 8, "soma de conferência") != sum) bad("soma de conferência errada");
    const char type = b[156];
    std::uint64_t size = octal(b + 124, 12, "tamanho");
    const long long mtime = static_cast<long long>(std::min<std::uint64_t>(octal(b + 136, 12, "data"), kOctalMax));
    if (type == 'x' || type == 'g') {
        if (size > kPaxMax) bad("registro pax grande demais");
        global_ = type == 'g';
        pax_.clear();
        remaining_ = size;
        padding_ = (kBlock - size % kBlock) % kBlock;
        state_ = size ? State::Pax : State::Header;
        if (!size) pax_records();
        return;
    }
    std::string name = pax_path_;
    if (name.empty()) {
        const std::string prefix = field(b + 345, 155);
        name = (prefix.empty() ? "" : prefix + "/") + field(b, 100);
    }
    if (pax_size_ >= 0) size = static_cast<std::uint64_t>(pax_size_);
    const long long modified = pax_mtime_ >= 0 ? pax_mtime_ : mtime;
    pax_path_.clear();
    pax_size_ = -1;
    pax_mtime_ = -1;
    if (type == '5') {
        const std::string path = checked_name(name, limits_);
        if (size) bad("pasta com conteúdo: " + path);
        check_place(path, true);
        folders_.insert(path);
        if (events_.folder) events_.folder(path);
        return;
    }
    if (type != '0' && type != '\0') {
        const char* what = type == '1'                  ? "vínculo físico"
                           : type == '2'                ? "vínculo simbólico"
                           : type == '3' || type == '4' ? "dispositivo"
                           : type == '6'                ? "fila de comunicação"
                                                        : "entrada de tipo desconhecido";
        bad(std::string(what) + " em " + name);
    }
    const std::string path = checked_name(name, limits_);
    if (size > limits_.file) bad("arquivo grande demais: " + path);
    if (size > limits_.total - std::min(limits_.total, total_)) bad("conteúdo total grande demais");
    check_place(path, false);
    files_.insert(path);
    total_ += size;
    if (events_.file) events_.file(path, size, modified);
    remaining_ = size;
    padding_ = (kBlock - size % kBlock) % kBlock;
    if (!size) {
        if (events_.done) events_.done();
        state_ = State::Header;
    } else {
        state_ = State::Data;
    }
}

void Reader::pax_records() {
    const std::string records = std::move(pax_);
    pax_.clear();
    if (global_) return;  // global records describe nothing a copy needs
    for (std::size_t at = 0; at < records.size();) {
        std::size_t space = at;
        std::size_t length = 0;
        while (space < records.size() && records[space] >= '0' && records[space] <= '9' && space - at < 8)
            length = length * 10 + static_cast<std::size_t>(records[space++] - '0');
        if (space == at || space >= records.size() || records[space] != ' ' || length <= space - at + 1 ||
            length > records.size() - at || records[at + length - 1] != '\n')
            bad("registro pax malformado");
        const std::string_view record(records.data() + space + 1, length - (space - at) - 2);
        const std::size_t equals = record.find('=');
        if (equals == std::string_view::npos || equals == 0) bad("registro pax sem chave");
        const std::string_view key = record.substr(0, equals), value = record.substr(equals + 1);
        const auto number = [&](std::string_view v, bool fraction) {
            std::int64_t n = 0;
            std::size_t i = 0;
            for (; i < v.size() && v[i] >= '0' && v[i] <= '9'; ++i) {
                if (n > (INT64_MAX - 9) / 10) bad("número pax grande demais");
                n = n * 10 + (v[i] - '0');
            }
            if (i == 0 || (i < v.size() && !(fraction && v[i] == '.'))) bad("número pax ilegível");
            return n;
        };
        if (key == "path") {
            if (value.empty()) bad("nome pax vazio");
            pax_path_ = std::string(value);
        } else if (key == "size") {
            pax_size_ = number(value, false);
        } else if (key == "mtime") {
            pax_mtime_ = number(value, true);
        } else if (text::starts_with(key, "GNU.sparse")) {
            // A sparse file says its bytes in a map this reader does not follow: read as a plain file, it would
            // come out different from what was archived.
            bad("arquivo esparso (GNU.sparse), que esta versão não lê");
        } else if (key == "hdrcharset") {
            bad("nomes em outra codificação (hdrcharset), que esta versão não lê");
        }  // the other keys (atime, uid, uname, comment, linkpath, xattrs…) change nothing of what is read
        at += length;
    }
}

void Reader::feed(std::string_view piece) {
    while (!piece.empty()) {
        if (ended_) {
            if (std::any_of(piece.begin(), piece.end(), [](char c) { return c != '\0'; }))
                bad("conteúdo depois do fim");
            return;
        }
        switch (state_) {
            case State::Header: {
                const std::size_t take = std::min(piece.size(), kBlock - block_.size());
                block_.append(piece.substr(0, take));
                piece.remove_prefix(take);
                if (block_.size() == kBlock) {
                    header();
                    block_.clear();
                }
                break;
            }
            case State::Data: {
                const auto take = static_cast<std::size_t>(std::min<std::uint64_t>(piece.size(), remaining_));
                if (events_.data) events_.data(piece.substr(0, take));
                piece.remove_prefix(take);
                remaining_ -= take;
                if (!remaining_) {
                    if (events_.done) events_.done();
                    state_ = padding_ ? State::Padding : State::Header;
                }
                break;
            }
            case State::Pax: {
                const auto take = static_cast<std::size_t>(std::min<std::uint64_t>(piece.size(), remaining_));
                pax_.append(piece.substr(0, take));
                piece.remove_prefix(take);
                remaining_ -= take;
                if (!remaining_) {
                    pax_records();
                    state_ = padding_ ? State::Padding : State::Header;
                }
                break;
            }
            case State::Skip:
            case State::Padding: {
                const auto take = static_cast<std::size_t>(std::min<std::uint64_t>(piece.size(), padding_));
                piece.remove_prefix(take);
                padding_ -= take;
                if (!padding_) state_ = State::Header;
                break;
            }
        }
    }
}

void Reader::finish() {
    if (!ended_) bad(state_ == State::Header && block_.empty() ? "fim da cópia sem o marcador" : "cópia interrompida");
}

Stream::Stream(std::vector<Entry> entries, std::function<void(const Entry&)> changed,
               std::function<void(long, long)> progress)
    : entries_(std::move(entries)), changed_(std::move(changed)), progress_(std::move(progress)) {
    for (const Entry& e : entries_) files_ += !e.folder && !e.source.empty();
}

std::size_t Stream::operator()(char* buffer, std::size_t capacity) {
    while (pending_.size() == offset_) {
        pending_.clear();
        offset_ = 0;
        if (!next()) return 0;
    }
    const std::size_t n = std::min(capacity, pending_.size() - offset_);
    std::memcpy(buffer, pending_.data() + offset_, n);
    offset_ += n;
    return n;
}

bool Stream::next() {
    if (input_) {
        const Entry& e = entries_[index_];
        std::string piece(1 << 16, '\0');
        const std::size_t n = input_->read(piece.data(), piece.size(), files::shorten(e.source));
        if (n > 0) {
            read_ += n;
            if (read_ > e.size) changed_(e);
            // Also inside a large file: a cancellation is heard within a few megabytes.
            if (progress_ && read_ % (4u << 20) < n) progress_(done_, files_);
            hash_.update(std::string_view(piece.data(), n));
            piece.resize(n);
            pending_ = std::move(piece);
            return true;
        }
        if (read_ != e.size || hash_.hex() != e.sha256) changed_(e);
        input_.reset();
        pending_ = padding(e.size);
        ++index_;
        ++done_;
        if (progress_) progress_(done_, files_);
        if (!pending_.empty()) return true;
    }
    if (index_ < entries_.size()) {
        const Entry& e = entries_[index_];
        if (e.folder) {
            pending_ = header(e.name, 0, true, e.modified);
            ++index_;
        } else if (e.source.empty()) {
            pending_ = header(e.name, e.bytes.size(), false, e.modified) + e.bytes + padding(e.bytes.size());
            ++index_;
        } else {
            input_.emplace(e.source);
            if (input_->fd < 0) changed_(e);  // gone or replaced since its fingerprint was taken
            hash_ = Sha256();
            read_ = 0;
            pending_ = header(e.name, e.size, false, e.modified);
        }
        return true;
    }
    if (ended_) return false;
    ended_ = true;
    pending_ = end();
    return true;
}

}  // namespace studium::tar
