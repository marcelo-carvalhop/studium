#include "base/diff.hpp"

#include <algorithm>

#include "base/text.hpp"

namespace studium::diff {

namespace {

std::vector<std::string> split(std::string_view t) {
    std::vector<std::string> out = text::split(t, '\n');
    if (!out.empty() && out.back().empty()) out.pop_back();  // the last line break ends a line, opens none
    for (std::string& l : out)
        if (!l.empty() && l.back() == '\r') l.pop_back();
    return out;
}

}  // namespace

std::vector<Line> lines(std::string_view first, std::string_view second, int limit) {
    const std::vector<std::string> a = split(first), b = split(second);
    std::vector<Line> out;
    // What both begin and end with needs no search.
    size_t head = 0;
    while (head < a.size() && head < b.size() && a[head] == b[head]) ++head;
    size_t tail = 0;
    while (tail < a.size() - head && tail < b.size() - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) ++tail;
    for (size_t i = 0; i < head; ++i) out.push_back({' ', int(i + 1), int(i + 1), a[i]});
    const int n = int(a.size() - head - tail), m = int(b.size() - head - tail);
    const auto A = [&](int i) -> const std::string& { return a[head + size_t(i)]; };
    const auto B = [&](int j) -> const std::string& { return b[head + size_t(j)]; };
    std::vector<Line> middle;
    if (n || m) {
        // Myers: for each number of changes d, the furthest point reached on each diagonal k = x - y.
        const int max = n + m;
        std::vector<std::vector<int>> trace;
        std::vector<int> v(size_t(2 * max + 3), 0);
        const auto at = [&](int k) -> int& { return v[size_t(k + max + 1)]; };
        int found = -1;
        for (int d = 0; d <= std::min(max, limit) && found < 0; ++d) {
            for (int k = -d; k <= d; k += 2) {
                int x = (k == -d || (k != d && at(k - 1) < at(k + 1))) ? at(k + 1) : at(k - 1) + 1;
                int y = x - k;
                while (x < n && y < m && A(x) == B(y)) ++x, ++y;
                at(k) = x;
                if (x >= n && y >= m) {
                    found = d;
                    break;
                }
            }
            // Only the diagonals this step could reach: memory grows with the square of the changes, not with
            // the length of the texts.
            trace.emplace_back(v.begin() + (max + 1 - d), v.begin() + (max + 1 + d) + 1);
        }
        if (found < 0) {  // too different: whole
            for (int i = 0; i < n; ++i) middle.push_back({'-', int(head) + i + 1, 0, A(i)});
            for (int j = 0; j < m; ++j) middle.push_back({'+', 0, int(head) + j + 1, B(j)});
        } else {
            // Back from the end, through the trace.
            int x = n, y = m;
            std::vector<Line> back;
            for (int d = found; d > 0; --d) {
                const std::vector<int>& prev = trace[size_t(d - 1)];
                const auto was = [&](int k) { return prev[size_t(k + (d - 1))]; };  // window [-(d-1), d-1]
                const int k = x - y;
                const int pk = (k == -d || (k != d && was(k - 1) < was(k + 1))) ? k + 1 : k - 1;
                const int px = was(pk), py = px - pk;
                while (x > px && y > py) {
                    --x, --y;
                    back.push_back({' ', int(head) + x + 1, int(head) + y + 1, A(x)});
                }
                if (x == px) {
                    --y;
                    back.push_back({'+', 0, int(head) + y + 1, B(y)});
                } else {
                    --x;
                    back.push_back({'-', int(head) + x + 1, 0, A(x)});
                }
            }
            while (x > 0 && y > 0) {
                --x, --y;
                back.push_back({' ', int(head) + x + 1, int(head) + y + 1, A(x)});
            }
            middle.assign(back.rbegin(), back.rend());
        }
    }
    out.insert(out.end(), middle.begin(), middle.end());
    for (size_t i = 0; i < tail; ++i) {
        const size_t ai = a.size() - tail + i, bi = b.size() - tail + i;
        out.push_back({' ', int(ai + 1), int(bi + 1), a[ai]});
    }
    return out;
}

std::string unified(const std::vector<Line>& all, int context) {
    std::string out;
    const int count = int(all.size());
    int i = 0;
    while (i < count) {
        while (i < count && all[size_t(i)].op == ' ') ++i;
        if (i >= count) break;
        int start = std::max(0, i - context), end = i;
        // The group lasts while changes come within twice the context of each other.
        for (int j = i; j < count; ++j)
            if (all[size_t(j)].op != ' ')
                end = j;
            else if (j - end > 2 * context)
                break;
        const int stop = std::min(count, end + context + 1);
        int before_from = 0, before_n = 0, after_from = 0, after_n = 0;
        for (int j = start; j < stop; ++j) {
            const Line& l = all[size_t(j)];
            if (l.op != '+') {
                if (!before_from) before_from = l.before;
                ++before_n;
            }
            if (l.op != '-') {
                if (!after_from) after_from = l.after;
                ++after_n;
            }
        }
        out += "@@ -" + std::to_string(before_from) + "," + std::to_string(before_n) + " +" +
               std::to_string(after_from) + "," + std::to_string(after_n) + " @@\n";
        for (int j = start; j < stop; ++j) out += std::string(1, all[size_t(j)].op) + all[size_t(j)].text + "\n";
        i = stop;
    }
    return out;
}

}  // namespace studium::diff
