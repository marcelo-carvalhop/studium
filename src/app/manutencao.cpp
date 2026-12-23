#include "app/manutencao.hpp"

#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <chrono>

#include "base/files.hpp"
#include "base/log.hpp"
#include "core/history.hpp"

namespace studium {

namespace {

long long now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// This thread, and the Git it starts, at the lowest priority of the processor and the disk (idle I/O class).
void lower_priority() {
    const auto tid = static_cast<id_t>(::syscall(SYS_gettid));
    (void)::setpriority(PRIO_PROCESS, tid, 19);
#ifdef SYS_ioprio_set
    constexpr int kWhoProcess = 1, kClassIdle = 3, kClassShift = 13;
    (void)::syscall(SYS_ioprio_set, kWhoProcess, static_cast<int>(tid), kClassIdle << kClassShift);
#endif
}

}  // namespace

Maintenance::Maintenance(Job job) : job_(std::move(job)) {
    if (!job_)
        job_ = [](const std::string& root, const std::atomic<bool>& cancel) {
            return History(root).pack(false, &cancel);
        };
}

Maintenance::~Maintenance() {
    stop_ = true;
    changed_.notify_all();
    if (thread_.joinable()) thread_.join();
}

bool Maintenance::request(const std::string& root) {
    const std::lock_guard lock(mutex_);
    if (stop_ || pending_.count(root) || queue_.size() >= kQueue) return false;
    if (const auto it = last_.find(root); it != last_.end() && now() - it->second < kPause) return false;
    pending_.insert(root);
    queue_.push_back(root);
    if (!thread_.joinable()) thread_ = std::thread([this] { work(); });
    changed_.notify_all();
    return true;
}

bool Maintenance::busy() const {
    const std::lock_guard lock(mutex_);
    return !pending_.empty();
}

void Maintenance::wait() const {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return pending_.empty() || stop_; });
}

void Maintenance::work() {
    lower_priority();
    while (true) {
        std::string root;
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (stop_) break;
            root = queue_.front();
            queue_.pop_front();
        }
        bool ok = false;
        try {
            ok = job_(root, stop_);
        } catch (const std::exception&) {
            ok = false;
        }
        // Said in the record of the workspace, never with the path: the project's folder name is enough.
        log::write(ok ? log::Level::info : log::Level::warn, ok ? "historico.compactado" : "historico.nao_compactado",
                   "historico", files::name(root));
        {
            const std::lock_guard lock(mutex_);
            last_[root] = now();
            pending_.erase(root);
        }
        ++done_;
        changed_.notify_all();
    }
    // What was still waiting goes: the next session asks again after its first version.
    const std::lock_guard lock(mutex_);
    queue_.clear();
    pending_.clear();
    changed_.notify_all();
}

}  // namespace studium
