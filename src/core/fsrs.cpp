#include "core/fsrs.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

#include "base/error.hpp"

namespace studium::fsrs {

namespace {

// A number with its derivatives by the 21 parameters: the gradient of the loss in one pass (forward mode).
struct Dual {
    double v = 0;
    std::array<double, kCount> d{};
    Dual() = default;
    Dual(double x) : v(x) {}  // NOLINT: a constant converts implicitly, as in the formulas
};
Dual operator+(const Dual& a, const Dual& b) {
    Dual r(a.v + b.v);
    for (int i = 0; i < kCount; ++i) r.d[size_t(i)] = a.d[size_t(i)] + b.d[size_t(i)];
    return r;
}
Dual operator-(const Dual& a, const Dual& b) {
    Dual r(a.v - b.v);
    for (int i = 0; i < kCount; ++i) r.d[size_t(i)] = a.d[size_t(i)] - b.d[size_t(i)];
    return r;
}
Dual operator-(const Dual& a) { return Dual(0.0) - a; }
Dual operator*(const Dual& a, const Dual& b) {
    Dual r(a.v * b.v);
    for (int i = 0; i < kCount; ++i) r.d[size_t(i)] = a.d[size_t(i)] * b.v + b.d[size_t(i)] * a.v;
    return r;
}
Dual operator/(const Dual& a, const Dual& b) {
    Dual r(a.v / b.v);
    for (int i = 0; i < kCount; ++i) r.d[size_t(i)] = (a.d[size_t(i)] * b.v - b.d[size_t(i)] * a.v) / (b.v * b.v);
    return r;
}
Dual exp(const Dual& a) {
    const double e = std::exp(a.v);
    Dual r(e);
    for (int i = 0; i < kCount; ++i) r.d[size_t(i)] = a.d[size_t(i)] * e;
    return r;
}
Dual log(const Dual& a) {
    Dual r(std::log(a.v));
    for (int i = 0; i < kCount; ++i) r.d[size_t(i)] = a.d[size_t(i)] / a.v;
    return r;
}
Dual pow(const Dual& a, const Dual& b) { return exp(b * log(a)); }  // a > 0 in every formula

double value(double x) { return x; }
double value(const Dual& x) { return x.v; }
// Comparisons choose a branch, as the reference implementation does: the gradient follows the chosen side.
template <class T> T lesser(const T& a, const T& b) { return value(a) <= value(b) ? a : b; }
template <class T> T greater(const T& a, const T& b) { return value(a) >= value(b) ? a : b; }
template <class T> T bound(const T& x, double low, double high) {
    if (value(x) < low) return T(low);
    if (value(x) > high) return T(high);
    return x;
}

template <class T> using W = std::array<T, kCount>;

using std::exp;
using std::log;
using std::pow;

template <class T> T init_d(const W<T>& w, int g) { return w[4] - exp(w[5] * T(double(g - 1))) + T(1.0); }
template <class T> T next_d(const W<T>& w, const T& d, int g) {
    const T delta = -w[6] * T(double(g - 3));
    const T damped = d + delta * (T(10.0) - d) / T(9.0);                      // linear damping
    return bound(w[7] * init_d(w, 4) + (T(1.0) - w[7]) * damped, 1.0, 10.0);  // mean reversion to "fácil"
}
template <class T> T recall_s(const W<T>& w, const T& d, const T& s, const T& r, int g) {
    const T hard = g == 2 ? w[15] : T(1.0), easy = g == 4 ? w[16] : T(1.0);
    return s *
           (exp(w[8]) * (T(11.0) - d) * pow(s, -w[9]) * (exp(w[10] * (T(1.0) - r)) - T(1.0)) * hard * easy + T(1.0));
}
template <class T> T forget_s(const W<T>& w, const T& d, const T& s, const T& r) {
    const T after = w[11] * pow(d, -w[12]) * (pow(s + T(1.0), w[13]) - T(1.0)) * exp(w[14] * (T(1.0) - r));
    return lesser(after, s / exp(w[17] * w[18]));  // a lapse never leaves the memory more stable than it was
}
template <class T> T same_day_s(const W<T>& w, const T& s, int g) {
    T increase = exp(w[17] * (T(double(g - 3)) + w[18])) * pow(s, -w[19]);
    if (g >= 3) increase = greater(increase, T(1.0));
    return s * increase;
}
template <class T> T retention_at(const W<T>& w, double t, const T& s) {
    const T factor = pow(T(0.9), T(-1.0) / w[20]) - T(1.0);
    return pow(T(1.0) + factor * T(t) / s, -w[20]);
}

// Loss of one card: the sum of the cross-entropies of its predicted reviews. `seen` receives each prediction.
template <class T>
T replay(const W<T>& w, const History& h, int& counted, std::vector<std::pair<double, bool>>* seen = nullptr,
         int from = INT_MIN) {
    T loss(0.0);
    if (h.empty() || h[0].grade < 1 || h[0].grade > 4) return loss;
    T s = w[size_t(h[0].grade - 1)];
    T d = bound(init_d(w, h[0].grade), 1.0, 10.0);
    for (size_t i = 1; i < h.size(); ++i) {
        const int g = h[i].grade;
        if (g < 1 || g > 4) continue;
        const int t = h[i].day - h[i - 1].day;
        if (t <= 0) {  // the same day: short-term memory
            s = greater(same_day_s(w, s, g), T(kStabilityMin));
            d = next_d(w, d, g);
            continue;
        }
        const T r = retention_at(w, double(t), s);
        if (h[i].day >= from) {  // scored; before `from`, the review only moves the state forward
            const T p = bound(r, 1e-6, 1.0 - 1e-6);
            loss = loss - (g > 1 ? log(p) : log(T(1.0) - p));
            ++counted;
            if (seen) seen->push_back({value(p), g > 1});
        }
        s = greater(g == 1 ? forget_s(w, d, s, r) : recall_s(w, d, s, r, g), T(kStabilityMin));
        d = next_d(w, d, g);
    }
    return loss;
}

int countable(const History& h) {
    int n = 0;
    for (size_t i = 1; i < h.size(); ++i) n += h[i].day > h[i - 1].day;
    return n;
}

// The four initial stabilities, from the first review that came on a later day. Each one is the stability
// whose forgetting curve best predicts those reviews, pulled gently towards its default when the data are few;
// then the four are kept in order: an easier first answer never means a weaker memory.
Weights pretrain(const std::vector<History>& histories, Weights w) {
    std::array<std::vector<std::pair<int, bool>>, 4> first;  // by the first grade: (days, recalled)
    for (const History& h : histories) {
        if (h.size() < 2 || h[0].grade < 1 || h[0].grade > 4) continue;
        for (size_t i = 1; i < h.size(); ++i)
            if (h[i].day > h[0].day) {
                first[size_t(h[0].grade - 1)].push_back({h[i].day - h[0].day, h[i].grade > 1});
                break;
            }
    }
    const double decay = w[20], factor = std::pow(0.9, -1.0 / decay) - 1.0;
    for (int g = 0; g < 4; ++g) {
        const auto& data = first[size_t(g)];
        if (data.empty()) continue;
        const double prior = std::log(w[size_t(g)]);
        const auto cost = [&](double ln_s) {
            const double s = std::exp(ln_s);
            double c = (ln_s - prior) * (ln_s - prior);
            for (const auto& [t, recalled] : data) {
                const double r = std::clamp(std::pow(1.0 + factor * t / s, -decay), 1e-6, 1.0 - 1e-6);
                c -= recalled ? std::log(r) : std::log(1.0 - r);
            }
            return c;
        };
        // Golden-section search on the logarithm of the stability, between the bounds of the parameter.
        double a = std::log(bounds()[size_t(g)].low), b = std::log(bounds()[size_t(g)].high);
        const double ratio = (std::sqrt(5.0) - 1.0) / 2.0;
        double x1 = b - ratio * (b - a), x2 = a + ratio * (b - a), f1 = cost(x1), f2 = cost(x2);
        for (int i = 0; i < 80; ++i) {
            if (f1 < f2) {
                b = x2;
                x2 = x1;
                f2 = f1;
                x1 = b - ratio * (b - a);
                f1 = cost(x1);
            } else {
                a = x1;
                x1 = x2;
                f1 = f2;
                x2 = a + ratio * (b - a);
                f2 = cost(x2);
            }
        }
        w[size_t(g)] = std::exp((a + b) / 2);
    }
    for (int g = 1; g < 4; ++g) w[size_t(g)] = std::max(w[size_t(g)], w[size_t(g - 1)]);
    return clip(w);
}

// Spread of each parameter across people, from the reference implementation: the scale of the L2 penalty.
constexpr std::array<double, kCount> kSpread = {6.43, 9.66, 17.58, 27.85, 0.57, 0.28, 0.6,  0.12, 0.39, 0.18, 0.33,
                                                0.3,  0.09, 0.16,  0.57,  0.25, 1.03, 0.31, 0.32, 0.14, 0.27};

Weights optimize(const std::vector<History>& histories, const Weights& start, int total,
                 const std::function<bool()>& stop, const std::function<void(int, int)>& progress) {
    constexpr int kEpochs = 5, kBatch = 512;
    constexpr double kRate = 0.04, kBeta1 = 0.9, kBeta2 = 0.999, kEpsilon = 1e-8, kGamma = 1.0;
    std::vector<size_t> order;
    for (size_t i = 0; i < histories.size(); ++i)
        if (countable(histories[i])) order.push_back(i);
    Weights w = start;
    std::array<double, kCount> m{}, v{};
    std::mt19937 random(20260622);  // the same reviews give the same parameters
    const int steps = (total / kBatch + 1) * kEpochs;
    int step = 0;
    for (int epoch = 0; epoch < kEpochs; ++epoch) {
        std::shuffle(order.begin(), order.end(), random);
        for (size_t at = 0; at < order.size();) {
            if (stop && stop()) throw Error("Ajuste cancelado: os parâmetros não mudaram.");
            W<Dual> x;
            for (int i = 0; i < kCount; ++i) {
                x[size_t(i)] = Dual(w[size_t(i)]);
                x[size_t(i)].d[size_t(i)] = 1.0;
            }
            Dual loss(0.0);
            int counted = 0;
            while (at < order.size() && counted < kBatch) loss = loss + replay(x, histories[order[at++]], counted);
            if (!counted) continue;
            const double share = double(counted) / total;
            const double rate = 0.5 * kRate * (1.0 + std::cos(std::numbers::pi * std::min(step, steps) / steps));
            ++step;
            if (progress) progress(std::min(step, steps), steps);
            for (int i = 0; i < kCount; ++i) {
                const size_t k = size_t(i);
                const double penalty = kGamma * share * 2.0 * (w[k] - start[k]) / (kSpread[k] * kSpread[k]);
                const double g = loss.d[k] + penalty;
                if (!std::isfinite(g)) continue;
                m[k] = kBeta1 * m[k] + (1 - kBeta1) * g;
                v[k] = kBeta2 * v[k] + (1 - kBeta2) * g * g;
                const double mh = m[k] / (1 - std::pow(kBeta1, step)), vh = v[k] / (1 - std::pow(kBeta2, step));
                w[k] -= rate * mh / (std::sqrt(vh) + kEpsilon);
            }
            w = clip(w);
        }
    }
    return w;
}

}  // namespace

const Weights& defaults() {
    // Published by the FSRS project (awesome-fsrs wiki, "The Algorithm", FSRS-6).
    static const Weights w = {0.212,  1.2931, 2.3065, 8.2956, 6.4133, 0.8334, 3.0194, 0.001,  1.8722, 0.1666, 0.796,
                              1.4835, 0.0614, 0.2629, 1.6483, 0.6014, 1.8729, 0.5425, 0.0912, 0.0658, 0.1542};
    return w;
}

const std::array<Bounds, kCount>& bounds() {
    static const std::array<Bounds, kCount> b = {
        {{0.001, 100},  {0.001, 100}, {0.001, 100}, {0.001, 100}, {1, 10},    {0.001, 4},    {0.001, 4},
         {0.001, 0.75}, {0, 4.5},     {0, 0.8},     {0.001, 3.5}, {0.001, 5}, {0.001, 0.25}, {0.001, 0.9},
         {0, 4},        {0, 1},       {1, 6},       {0, 2},       {0, 2},     {0.01, 0.8},   {0.1, 0.8}}};
    return b;
}

Weights clip(Weights w) {
    for (int i = 0; i < kCount; ++i)
        w[size_t(i)] = std::clamp(std::isfinite(w[size_t(i)]) ? w[size_t(i)] : defaults()[size_t(i)],
                                  bounds()[size_t(i)].low, bounds()[size_t(i)].high);
    return w;
}

double initial_stability(const Weights& w, int g) { return w[size_t(std::clamp(g, 1, 4) - 1)]; }
double initial_difficulty(const Weights& w, int g) { return std::clamp(init_d(w, g), 1.0, 10.0); }
double next_difficulty(const Weights& w, double d, int g) { return next_d(w, d, g); }
double recall_stability(const Weights& w, double d, double s, double r, int g) { return recall_s(w, d, s, r, g); }
double forget_stability(const Weights& w, double d, double s, double r) { return forget_s(w, d, s, r); }
double same_day_stability(const Weights& w, double s, int g) { return same_day_s(w, s, g); }
double retrievability(const Weights& w, double elapsed, double s) { return retention_at(w, elapsed, s); }

int interval(const Weights& w, double s, double retention) {
    const double factor = std::pow(0.9, -1.0 / w[20]) - 1.0;
    const double days = s / factor * (std::pow(retention, -1.0 / w[20]) - 1.0);
    return std::clamp(static_cast<int>(std::lround(days)), 1, 36500);
}

Score evaluate(const std::vector<History>& histories, const Weights& w, int from) {
    Score out;
    std::vector<std::pair<double, bool>> seen;
    double loss = 0;
    for (const History& h : histories) loss += replay(w, h, out.reviews, &seen, from);
    if (!out.reviews) return out;
    out.loss = loss / out.reviews;
    for (const auto& [p, recalled] : seen) out.brier += (p - (recalled ? 1.0 : 0.0)) * (p - (recalled ? 1.0 : 0.0));
    out.brier /= out.reviews;
    std::array<double, 20> predicted{}, observed{};
    std::array<int, 20> n{};
    for (const auto& [p, recalled] : seen) {
        const size_t bin = size_t(std::min(19, int(p * 20)));
        predicted[bin] += p;
        observed[bin] += recalled;
        ++n[bin];
    }
    double squares = 0;
    for (size_t b = 0; b < 20; ++b)
        if (n[b]) {
            const double gap = (predicted[b] - observed[b]) / n[b];
            squares += n[b] * gap * gap;
        }
    out.rmse = std::sqrt(squares / out.reviews);
    return out;
}

Report fit(const std::vector<History>& given, const Weights& baseline, int today, const std::function<bool()>& stop,
           const std::function<void(int, int)>& progress) {
    Report r;
    r.weights = baseline;
    // What happened up to today, nothing after.
    std::vector<History> histories;
    for (const History& h : given) {
        History kept;
        for (const Review& x : h) {
            if (x.day > today) {
                ++r.future;
                continue;
            }
            kept.push_back(x);
        }
        if (!kept.empty()) histories.push_back(std::move(kept));
    }
    std::vector<int> days;  // of the countable reviews
    for (const History& h : histories) {
        const int n = countable(h);
        r.reviews += n;
        r.cards += n > 0;
        for (size_t i = 1; i < h.size(); ++i)
            if (h[i].day > h[i - 1].day) days.push_back(h[i].day);
    }
    r.mode = "insuficiente";
    if (r.reviews < kValidate) {
        r.decision = "menos de " + std::to_string(kValidate) + " revisões em dias seguintes: nada a validar";
        return r;
    }
    // The last fifth, by date: the reviews of the cutoff day all go to the same side.
    std::sort(days.begin(), days.end());
    r.cutoff = days[days.size() * 4 / 5];
    std::vector<History> training;
    for (const History& h : histories) {
        History part;
        for (const Review& x : h)
            if (x.day < r.cutoff) part.push_back(x);
        if (!part.empty()) training.push_back(std::move(part));
    }
    for (const History& h : training) r.train += countable(h);
    r.validation = r.reviews - r.train;
    if (r.train < kPretrain || r.validation < 4) {
        r.decision = "revisões de menos de um lado da data de corte: nada a validar";
        return r;
    }
    Weights w = pretrain(training, defaults());
    r.mode = "iniciais";
    if (r.train >= kFull) {
        w = optimize(training, w, r.train, stop, progress);
        r.mode = "completo";
    }
    r.train_before = evaluate(training, baseline);
    r.train_after = evaluate(training, w);
    r.before = evaluate(histories, baseline, r.cutoff);
    r.after = evaluate(histories, w, r.cutoff);
    r.improved = r.after.loss < r.before.loss - 1e-9;
    r.weights = r.improved ? w : baseline;
    if (r.improved)
        r.decision = "a validação melhorou";
    else if (r.train_after.loss < r.train_before.loss - 1e-9)
        r.decision = "o ajuste melhorou o treino e piorou a validação: sinal de sobreajuste";
    else
        r.decision = "o ajuste não melhorou a previsão";
    return r;
}

}  // namespace studium::fsrs
