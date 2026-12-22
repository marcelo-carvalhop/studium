// What every fuzz target shares. A target receives arbitrary bytes and must neither crash nor leak nor read out of
// bounds (AddressSanitizer), nor reach undefined behaviour (UndefinedBehaviorSanitizer). The only exception it may
// let through is none: the readers of Studium refuse bad input with studium::Error, and anything else is a bug.
// A property that must hold is checked with require(), which stops the run with the input that broke it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "base/error.hpp"

namespace fuzz {

inline std::string_view bytes(const std::uint8_t* data, std::size_t size) {
    return {reinterpret_cast<const char*>(data), size};
}

inline void require(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "propriedade violada: %s\n", what);
    std::abort();
}

}  // namespace fuzz
