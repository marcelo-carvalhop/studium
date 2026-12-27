// FSRS-6, the memory model of the Memoria, and the fitting of its 21 parameters to the reviews of one person.
// The formulas, the bounds of each parameter and the training follow the reference implementation
// (open-spaced-repetition/fsrs-rs): BCE loss, Adam with a learning rate of 0.04 annealed by a cosine over
// 5 epochs of 512 reviews, and an L2 penalty that keeps each parameter near its start, weighed by the spread
// that parameter has across people. Plain numbers only: no file and no clock here.
#pragma once
#include <array>
#include <climits>
#include <functional>
#include <string>
#include <vector>

namespace studium::fsrs {

inline constexpr int kCount = 21;
// The smallest stability, in days: the floor of the reference implementations (fsrs-rs, py-fsrs). Until 0.17 it
// was 0.01, which only a card forgotten four times in one day reaches (MEM-001).
inline constexpr double kStabilityMin = 0.001;
using Weights = std::array<double, kCount>;

const Weights& defaults();  // published FSRS-6 defaults
struct Bounds {
    double low, high;
};
const std::array<Bounds, kCount>& bounds();
Weights clip(Weights w);

// One step of the model.
double initial_stability(const Weights& w, int grade);
double initial_difficulty(const Weights& w, int grade);  // between 1 and 10
double next_difficulty(const Weights& w, double d, int grade);
double recall_stability(const Weights& w, double d, double s, double r, int grade);
double forget_stability(const Weights& w, double d, double s, double r);
double same_day_stability(const Weights& w, double s, int grade);
double retrievability(const Weights& w, double elapsed_days, double s);
int interval(const Weights& w, double s, double retention);  // days, from 1 to 36500

// The grades of one card, in the order they were given. `day` counts days (Date::days).
struct Review {
    int day;
    int grade;
};
using History = std::vector<Review>;

// A review counts for fitting when it comes a day or more after the one before it: then the model predicted it.
inline constexpr int kPretrain = 8;  // from here, the four initial stabilities are fitted
inline constexpr int kFull = 64;     // from here, all 21 parameters

struct Score {
    double loss = 0;   // mean binary cross-entropy of the predicted recall (log-loss)
    double rmse = 0;   // calibration: predicted against observed recall, in 20 bins of prediction
    double brier = 0;  // mean squared difference between the predicted recall and what happened
    int reviews = 0;
};
// The reviews from day `from` on are scored; the earlier ones only carry the memory state to them.
Score evaluate(const std::vector<History>& histories, const Weights& w, int from = INT_MIN);

// The fitting is validated in time (MEM-007): the parameters are fitted to the reviews before a day, and judged on
// the reviews from that day on, which they never saw; the last fifth of the reviews, by date. They replace the
// baseline (the parameters in use) only when they predict those reviews better. Reviews dated after `today` are
// left out: a clock that was ahead cannot teach the future.
inline constexpr int kValidate = 16;  // fewer countable reviews than this: nothing to validate, the baseline stays
struct Report {
    std::string mode;  // "insuficiente", "iniciais" or "completo"
    int reviews = 0, cards = 0;
    Weights weights = defaults();     // what to use: the fitted ones only when they predict the validation better
    Score before, after;              // on the validation reviews: of the baseline, and of the fitted parameters
    Score train_before, train_after;  // the same on the training reviews
    int train = 0, validation = 0;    // countable reviews on each side
    int cutoff = 0;                   // the first day of the validation
    int future = 0;                   // reviews left out for being after today
    bool improved = false;
    std::string decision;  // in words, for the message and the file
};
// `stop`, when given, is asked between the batches of the fitting; when it says yes, fit() throws Error and
// nothing is returned.
// `progress` hears each step of the optimizer and how many there are, for the interface (UI-CMD-011).
Report fit(const std::vector<History>& histories, const Weights& baseline = defaults(), int today = INT_MAX,
           const std::function<bool()>& stop = {}, const std::function<void(int, int)>& progress = {});

}  // namespace studium::fsrs
