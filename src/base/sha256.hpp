// SHA-256 (FIPS 180-4), for the manifests of published packages: no external program is needed.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace studium {

std::string sha256(std::string_view data);  // 64 lower-case hexadecimal digits

// The same digest, fed in pieces: for files and streams that do not fit in memory.
class Sha256 {
public:
    Sha256();
    void update(std::string_view piece);  // throws once the digest was read, or past 2^61 bytes
    std::string hex();                    // ends the digest; the object is then spent, and a second call throws
    unsigned long long bytes() const { return bytes_; }

private:
    std::uint32_t state_[8];
    unsigned char buffer_[64];
    size_t used_ = 0;
    unsigned long long bytes_ = 0;
    bool done_ = false;
};

}  // namespace studium
