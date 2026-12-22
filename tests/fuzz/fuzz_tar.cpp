// The reader of the copies (.studium): a tar stream from anyone, read in pieces of any size.
#include <string>

#include "base/tar.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size < 1) return 0;
    // The first byte decides where the stream is cut: the reader must not depend on where the pieces end.
    const std::size_t step = 1 + static_cast<std::size_t>(data[0]) * 13;
    const std::string_view in = fuzz::bytes(data + 1, size - 1);
    studium::tar::Limits limits;
    limits.total = 1u << 24;
    limits.file = 1u << 22;
    limits.entries = 2000;
    bool open = false;
    std::uint64_t declared = 0, seen = 0;
    studium::tar::Reader::Events events;
    events.folder = [&](const std::string& path) {
        fuzz::require(!open, "pasta dentro de um arquivo");
        fuzz::require(!path.empty() && path.find("..") == std::string::npos && path[0] != '/', "nome de pasta");
    };
    events.file = [&](const std::string& path, std::uint64_t bytes, long long) {
        fuzz::require(!open, "arquivo dentro de arquivo");
        fuzz::require(!path.empty() && path[0] != '/', "nome de arquivo");
        fuzz::require(bytes <= limits.file, "limite de um arquivo");
        open = true;
        declared = bytes;
        seen = 0;
    };
    events.data = [&](std::string_view piece) {
        fuzz::require(open, "dados fora de um arquivo");
        seen += piece.size();
        fuzz::require(seen <= declared, "mais dados que o tamanho declarado");
    };
    events.done = [&] {
        fuzz::require(open && seen == declared, "arquivo terminou com o tamanho declarado");
        open = false;
    };
    try {
        studium::tar::Reader reader(events, limits);
        for (std::size_t i = 0; i < in.size(); i += step) reader.feed(in.substr(i, step));
        reader.finish();
        fuzz::require(reader.ended() && !open, "fim da cópia");
        fuzz::require(reader.total() <= limits.total, "limite total");
    } catch (const studium::Error&) {}
    return 0;
}
