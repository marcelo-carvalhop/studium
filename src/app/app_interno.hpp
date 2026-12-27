// What the files of App share (app/app.cpp, app_frame.cpp, app_execution.cpp): the measures of the frame
// (DESIGN 5.1 and 5.5) and two small helpers. Not for the panels: a panel never knows the frame.
#pragma once
#include <chrono>
#include <cstdio>
#include <string>

namespace studium {

inline constexpr int kMinimumWidth = 72;
inline constexpr int kMinimumHeight = 20;
inline constexpr int kHeaderHeight = 2;
inline constexpr int kFooterHeight = 4;  // message, command, keys, status
inline constexpr int kAiryHeight = 32;   // from this height on, a blank line separates the body from the frame

inline std::string panel_code(int code) {
    char out[8];
    std::snprintf(out, sizeof out, "STU%03d", code);
    return out;
}

inline long long milliseconds() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

}  // namespace studium
