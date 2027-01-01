// SPDX-License-Identifier: MIT

// Tests the progress lines of a ripper's stage: the line at its start, the lines by time, and none of those when the
// stage ends within the interval or the interval is zero.

#include "cli/stage.h"

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "xsflib/testing/check.h"
#include "xsflib/testing/lines_of.h"

using xsflib::testing::Check;

namespace
{

using std::chrono::milliseconds;

// The lines of a stage that lasts for `length`, with a line by time after each `interval`.
std::vector<std::string> StageLines(milliseconds length, milliseconds interval)
{
    const auto run = [length, interval](std::FILE* file)
    {
        const xsflib::cli::ProgressTicker stage = wsf::cli::StartStage("reading the game", file, interval);
        std::this_thread::sleep_for(length);
    };
    return xsflib::testing::LinesOf(run);
}

// No upper count is checked: a busy computer can stretch the sleep.
void TestLinesByTime()
{
    const std::vector<std::string> lines = StageLines(milliseconds(1300), milliseconds(100));

    Check(lines.size() >= 2 && lines.front() == "reading the game", "a stage prints its line, then lines by time");
    Check(lines.size() >= 2 && lines[1].starts_with("  still reading the game after "), "the first line by time");
    Check(lines.size() >= 2 && lines.back().ends_with(" s") && lines.back() != "  still reading the game after 0 s",
          "a line by time gives the seconds since the start");
}

void TestNoLinesByTime()
{
    const std::vector<std::string> only = {"reading the game"};

    Check(StageLines(milliseconds(0), milliseconds(60000)) == only, "a short stage prints only its line");
    Check(StageLines(milliseconds(50), milliseconds(0)) == only, "an interval of zero turns the lines by time off");
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestLinesByTime();
        TestNoLinesByTime();
    };
    return xsflib::testing::RunTest("stage", tests);
}
