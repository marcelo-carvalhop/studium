#pragma once
#include <stdexcept>
#include <string>

namespace studium {

// Expected failure, phrased for the person using the program: what happened and what to do.
class Error : public std::runtime_error {
public:
    explicit Error(const std::string& message) : std::runtime_error(message) {}
};

}  // namespace studium
