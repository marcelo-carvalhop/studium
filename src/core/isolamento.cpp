#include "core/isolamento.hpp"

#include <sys/stat.h>

#include <mutex>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"

namespace studium::isolamento {

namespace {

// prlimit (util-linux) sets the limits on the program it starts, and they pass to everything that program starts.
std::vector<std::string> limited(const Limits& l, const std::vector<std::string>& argv) {
    const std::string prlimit = process::which("prlimit");
    if (prlimit.empty()) return argv;
    std::vector<std::string> out = {prlimit,
                                    "--cpu=" + std::to_string(l.cpu_seconds),
                                    "--as=" + std::to_string(l.memory),
                                    "--fsize=" + std::to_string(l.file),
                                    "--nproc=" + std::to_string(l.processes),
                                    "--nofile=" + std::to_string(l.descriptors),
                                    "--core=0",
                                    "--"};
    out.insert(out.end(), argv.begin(), argv.end());
    return out;
}

process::Options options(const Job& job) {
    process::Options o;
    o.timeout = std::chrono::duration_cast<std::chrono::milliseconds>(job.limits.wall);
    o.cancel = job.cancel;
    o.max_output = job.max_output;
    return o;
}

}  // namespace

namespace {
std::mutex probe_guard;
std::string probed, probe_failure;  // the bwrap tried, and why it cannot isolate ("" when it can)
bool no_nested = false;             // it also keeps the code from making user namespaces of its own
}  // namespace

std::string missing() {
    const std::string bwrap = process::which("bwrap");
    if (bwrap.empty()) return "o Bubblewrap não está instalado (no Mint/Ubuntu: sudo apt install bubblewrap)";
    // Some systems turn off the user namespaces it needs: tried once for each bwrap found, with nothing but
    // `true` inside.
    const std::lock_guard<std::mutex> lock(probe_guard);
    if (bwrap != probed) {
        process::Options o;
        o.timeout = std::chrono::seconds(10);
        const process::Output probe = process::run(
            {bwrap, "--unshare-all", "--die-with-parent", "--ro-bind", "/", "/", "--dev", "/dev", "true"}, o);
        probe_failure = probe.ok()
                            ? ""
                            : "o Bubblewrap não consegue isolar neste sistema (" +
                                  text::trim(text::lines(probe.err.empty() ? probe.reason() : probe.err).front()) + ")";
        // Bubblewrap 0.8 and newer also keep the code from making user namespaces of its own, a way back to more
        // than the sandbox gives; tried, not assumed from the version.
        const process::Output nested =
            process::run({bwrap, "--unshare-all", "--unshare-user", "--disable-userns", "--die-with-parent",
                          "--ro-bind", "/", "/", "--dev", "/dev", "true"},
                         o);
        no_nested = probe_failure.empty() && nested.ok();
        probed = bwrap;
    }
    return probe_failure;
}

process::Output run(const Job& job) {
    if (const std::string why = missing(); !why.empty())
        throw Error("A execução isolada não é possível: " + why + ". Nada foi executado.");
    if (!files::is_directory(job.work))
        throw Error("A pasta da execução não existe: " + files::shorten(job.work) + ".");
    std::vector<std::string> cmd = {
        process::which("bwrap"),
        "--unshare-all",  // network, IPC, PID, UTS, cgroup and user namespaces
        "--die-with-parent",     "--new-session", "--clearenv", "--ro-bind", "/usr", "/usr"};
    {
        const std::lock_guard<std::mutex> lock(probe_guard);
        if (no_nested) cmd.insert(cmd.begin() + 2, {"--unshare-user", "--disable-userns"});
    }
    for (const char* p : {"/bin", "/sbin", "/lib", "/lib32", "/lib64", "/etc/alternatives", "/etc/fonts",
                          "/etc/ld.so.cache", "/etc/localtime", "/etc/matplotlibrc", "/etc/ssl/certs"}) {
        struct ::stat st {};
        if (::lstat(p, &st) != 0) continue;
        if (S_ISLNK(st.st_mode)) {
            char target[4096];
            const ssize_t n = ::readlink(p, target, sizeof target - 1);
            if (n > 0) cmd.insert(cmd.end(), {"--symlink", std::string(target, static_cast<std::size_t>(n)), p});
        } else {
            cmd.insert(cmd.end(), {"--ro-bind", p, p});
        }
    }
    cmd.insert(cmd.end(),
               {"--proc", "/proc", "--dev", "/dev", "--size", std::to_string(512u << 20), "--tmpfs", "/tmp"});
    for (const std::string& p : job.empty_dirs) cmd.insert(cmd.end(), {"--dir", p});
    cmd.insert(cmd.end(), {job.work_read_only ? "--ro-bind" : "--bind", job.work, job.work});
    for (const std::string& p : job.read_only)
        if (files::exists(p)) cmd.insert(cmd.end(), {"--ro-bind", p, p});
    cmd.insert(cmd.end(), {"--chdir", job.work, "--setenv", "PATH", "/usr/local/bin:/usr/bin:/bin", "--setenv", "HOME",
                           "/tmp", "--setenv", "TMPDIR", "/tmp", "--setenv", "LANG", "C.UTF-8"});
    for (const auto& [name, value] : job.env) cmd.insert(cmd.end(), {"--setenv", name, value});
    cmd.emplace_back("--");
    const std::vector<std::string> inside = limited(job.limits, job.argv);
    cmd.insert(cmd.end(), inside.begin(), inside.end());
    return process::run(cmd, options(job));
}

process::Output run_local(const Job& job) {
    process::Options o = options(job);
    o.extra = job.env;
    o.directory = job.work;
    return process::run(limited(job.limits, job.argv), o);
}

namespace {

void add(const std::string& folder, Usage& u, int depth) {
    if (depth > 64) {
        u.strange = true;
        return;
    }
    for (const files::Entry& e : files::list(folder)) {
        if (e.link) {
            u.strange = true;
        } else if (e.directory) {
            add(files::join(folder, e.name), u, depth + 1);
        } else if (e.regular) {
            u.bytes += e.size;
            ++u.files;
        } else {
            u.strange = true;
        }
    }
}

}  // namespace

Usage measure(const std::string& folder) {
    Usage u;
    if (files::is_directory(folder)) add(folder, u, 0);
    return u;
}

}  // namespace studium::isolamento
