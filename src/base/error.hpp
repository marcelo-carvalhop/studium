// The two exceptions of Studium: Error, a failure said to the person, and UsageError, a command typed wrong. Both
// carry a sentence in Portuguese that can be shown as it is; nothing else is thrown on purpose.
#pragma once
#include <stdexcept>
#include <string>

namespace studium {

// Expected failure, phrased for the person using the program: what happened and what to do. In the shell, exit
// status 1.
class Error : public std::runtime_error {
public:
    explicit Error(const std::string& message) : std::runtime_error(message) {}
};

// A command line that was not understood (an unknown command or option, a value or an argument missing): nothing
// was done. In the shell, exit status 2, as the shells and the coreutils use it.
class UsageError : public Error {
public:
    using Error::Error;
};

}  // namespace studium
