// The packing of the histories, away from the keys (ORD-011). The interface hands each project whose history
// changed to one worker thread of its own: at most one job per repository and four waiting, each at a low priority
// of processor and disk, the same repository not again within a minute of its last packing, so that nothing
// repeats in a loop. Closing the interface cancels the job in course (Git keeps what it had) and waits for it.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace studium {

class Maintenance {
public:
    // `job` packs one repository and says whether Git succeeded; the default is History(root).pack().
    using Job = std::function<bool(const std::string& root, const std::atomic<bool>& cancel)>;
    explicit Maintenance(Job job = {});
    ~Maintenance();
    Maintenance(const Maintenance&) = delete;
    Maintenance& operator=(const Maintenance&) = delete;

    // Returns at once. False when the request was set aside: already waiting or running, packed less than
    // `kPause` ago, or four already waiting.
    bool request(const std::string& root);
    bool busy() const;                         // a job waiting or running
    int done() const { return done_.load(); }  // jobs finished since the start
    void wait() const;                         // until nothing waits nor runs (tests)

    static constexpr int kPause = 60;  // seconds
    static constexpr size_t kQueue = 4;

private:
    void work();
    Job job_;
    mutable std::mutex mutex_;
    mutable std::condition_variable changed_;
    std::deque<std::string> queue_;
    std::set<std::string> pending_;          // waiting or running
    std::map<std::string, long long> last_;  // steady clock, in seconds, of the last packing of each
    std::atomic<bool> stop_{false};
    std::atomic<int> done_{0};
    std::thread thread_;
};

}  // namespace studium
