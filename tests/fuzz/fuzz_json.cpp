// Json::parse reads what comes from outside: project.json, manifests of copies, CSL JSON from imports.
#include "base/json.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    try {
        const studium::Json j = studium::Json::parse(fuzz::bytes(data, size));
        const std::string once = j.dump();
        // What is written reads back as the same value, in compact and in indented form.
        fuzz::require(studium::Json::parse(once).dump() == once, "parse(dump(x)) == x");
        fuzz::require(studium::Json::parse(j.dump(2)).dump() == once, "parse(dump(x, 2)) == x");
    } catch (const studium::Error&) {}
    return 0;
}
