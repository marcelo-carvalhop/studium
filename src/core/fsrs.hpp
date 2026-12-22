// FSRS-6, the memory model of the Memoria, and the fitting of its 21 parameters to the reviews of one person.
// The formulas, the bounds of each parameter and the training follow the reference implementation
// (open-spaced-repetition/fsrs-rs): BCE loss, Adam with a learning rate of 0.04 annealed by a cosine over
// 5 epochs of 512 reviews, and an L2 penalty that keeps each parameter near its start, weighed by the spread
// that parameter has across people. Plain numbers only: no file and no clock here.
#pragma once
#include <array>
#include <string>
#include <vector>

namespace studium::fsrs {

inline constexpr int kCount = 21;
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
    double loss = 0;  // mean binary cross-entropy of the predicted recall
    double rmse = 0;  // calibration: predicted against observed recall, in 20 bins of prediction
    int reviews = 0;
};
Score evaluate(const std::vector<History>& histories, const Weights& w);

struct Report {
    std::string mode;  // "insuficiente", "iniciais" or "completo"
    int reviews = 0, cards = 0;
    Weights weights = defaults();  // what to use: the fitted ones only when they predict better
    Score before, after;           // of the defaults, and of the fitted parameters
    bool improved = false;
};
Report fit(const std::vector<History>& histories);

}  // namespace studium::fsrs
