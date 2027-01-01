// SPDX-License-Identifier: MIT

// The progress lines of wsfrip's stages that have nothing to count, such as reading a game or compressing a library.

#pragma once

#include <chrono>
#include <cstdio>
#include <string>

#include "xsflib/cli/progress_ticker.h"
#include "xsflib/elapsed.h"

namespace wsf::cli
{

// A ticker for a stage whose first line is already out. `stage` says what the stage does, such as "reading
// game.rvz". Whenever no line has come for `interval`, the ticker prints one with the seconds since the start: "  still
// reading game.rvz after 5 s". The stage lasts as long as the ticker.
[[nodiscard]] inline xsflib::cli::ProgressTicker KeepStage(
    const std::string& stage, std::FILE* stream = stderr,
    std::chrono::steady_clock::duration interval = xsflib::cli::kProgressInterval)
{
    const auto line_by_time = [stage, start = std::chrono::steady_clock::now()]
    {
        return "  still " + stage + " after " + std::to_string(static_cast<int>(xsflib::SecondsSince(start))) + " s";
    };
    return xsflib::cli::ProgressTicker(stream, interval, line_by_time);
}

// Prints `stage` to `stream` as the stage starts. Returns the ticker of the stage (KeepStage).
[[nodiscard]] inline xsflib::cli::ProgressTicker StartStage(
    const std::string& stage, std::FILE* stream = stderr,
    std::chrono::steady_clock::duration interval = xsflib::cli::kProgressInterval)
{
    std::fprintf(stream, "%s\n", stage.c_str());

    return KeepStage(stage, stream, interval);
}

} // namespace wsf::cli
