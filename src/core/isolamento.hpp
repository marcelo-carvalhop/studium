// The isolated executor (TUT-002, TUT-003): code that the person asked to run, inside Bubblewrap, with the network
// cut, an environment of its own, the system read-only, no home folder, no SSH agent, no other project; only the
// folder of the run can be written, and the inputs inside it cannot. Without Bubblewrap working here nothing runs
// isolated, and nothing falls back to running without it: the local profile is a separate choice, said each time.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "base/process.hpp"

namespace studium::isolamento {

struct Limits {
    std::chrono::seconds wall{2 * 60 * 60};  // the whole run, whatever it does
    long cpu_seconds = 2 * 60 * 60;
    std::uint64_t memory = 16ull << 30;  // address space of each process
    std::uint64_t file = 2ull << 30;     // the largest file a process may write
    long processes = 4096;
    long descriptors = 1024;
    std::uint64_t outputs = 4ull << 30;  // everything the run leaves in its folder
    std::size_t output_files = 20000;
};

struct Job {
    std::vector<std::string> argv;
    std::string work;                     // the folder of the run: read-write, at the same path inside
    std::vector<std::string> read_only;   // files or folders, at the same path inside
    std::vector<std::string> empty_dirs;  // directory names only, created in the sandbox, without host contents
    process::Environment env;             // the only variables inside, besides PATH, HOME, LANG and TMPDIR
    Limits limits;
    const std::atomic<bool>* cancel = nullptr;
    std::size_t max_output = 1u << 20;
    bool work_read_only = false;  // untrusted publication writes only to the bounded /tmp
};

// "" when Bubblewrap can isolate here; otherwise why not, with what to do.
std::string missing();
// Inside Bubblewrap. Throws when it cannot isolate (see missing()).
process::Output run(const Job& job);
// The local profile: the code runs with the person's permissions, devices and network, in the folder of the run,
// with the same limits of time and resources. Only when the person asks for it.
process::Output run_local(const Job& job);

// What a run left in its folder: bytes, files, and whether there is something that is not a file or a folder.
struct Usage {
    std::uint64_t bytes = 0;
    std::size_t files = 0;
    bool strange = false;  // a link, a fifo, a device
};
Usage measure(const std::string& folder);

}  // namespace studium::isolamento
