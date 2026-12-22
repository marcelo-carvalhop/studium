// A test framework in one file: no dependency to install.
#pragma once
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace check {

struct Test {
    const char* name;
    void (*run)();
};
inline std::vector<Test>& tests() {
    static std::vector<Test> all;
    return all;
}
inline int& failures() {
    static int n = 0;
    return n;
}
struct Register {
    Register(const char* name, void (*run)()) { tests().push_back({name, run}); }
};

template <class T> std::string show(const T& v) {
    std::ostringstream s;
    s << v;
    return s.str();
}
inline std::string show(bool v) { return v ? "true" : "false"; }

inline void fail(const char* file, int line, const std::string& what) {
    ++failures();
    std::printf("    %s:%d  %s\n", file, line, what.c_str());
}

inline int run(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // a crash must not hide which test was running
    int bad = 0;
    for (const Test& t : tests()) {
        if (argc > 1 && std::string(t.name).find(argv[1]) == std::string::npos) continue;
        const int before = failures();
        try {
            t.run();
        } catch (const std::exception& e) {
            fail(t.name, 0, std::string("exceção: ") + e.what());
        }
        const bool ok = failures() == before;
        bad += !ok;
        std::printf("%s  %s\n", ok ? "ok    " : "FALHOU", t.name);
    }
    std::printf("\n%zu testes, %d com falha\n", tests().size(), bad);
    return bad != 0;
}

}  // namespace check

#define TEST(name)                                                                                                     \
    static void test_##name();                                                                                         \
    static check::Register register_##name(#name, test_##name);                                                        \
    static void test_##name()
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) check::fail(__FILE__, __LINE__, #condition);                                                 \
    } while (0)
#define EQUAL(actual, expected)                                                                                        \
    do {                                                                                                               \
        const auto a_ = (actual);                                                                                      \
        const auto e_ = (expected);                                                                                    \
        if (!(a_ == e_))                                                                                               \
            check::fail(__FILE__, __LINE__,                                                                            \
                        std::string(#actual) + "\n        esperado: " + check::show(e_) +                              \
                            "\n        obtido:   " + check::show(a_));                                                 \
    } while (0)
#define THROWS(expression)                                                                                             \
    do {                                                                                                               \
        bool threw_ = false;                                                                                           \
        try {                                                                                                          \
            (void)(expression);                                                                                        \
        } catch (const std::exception&) {                                                                              \
            threw_ = true;                                                                                             \
        }                                                                                                              \
        if (!threw_) check::fail(__FILE__, __LINE__, "deveria recusar: " #expression);                                 \
    } while (0)
