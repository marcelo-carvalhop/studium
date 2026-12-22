// The bytes of the terminal: escape sequences, mouse, pastes. A paste comes from anywhere.
#include <string>
#include <vector>

#include "fuzz.hpp"
#include "term/key.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    if (size < 1) return 0;
    const std::size_t step = 1 + data[0] % 17;
    const std::string_view in = fuzz::bytes(data + 1, size - 1);
    KeyDecoder decoder;
    std::vector<Key> keys;
    for (std::size_t i = 0; i < in.size(); i += step) decoder.feed(in.substr(i, step), keys, false);
    decoder.feed({}, keys, true);
    for (const Key& k : keys) fuzz::require(k.text.size() <= KeyDecoder::kLongestPaste, "colagem limitada");
    (void)Key::parse(std::string(in.substr(0, 64)));
    return 0;
}
