// SPDX-License-Identifier: MIT

// The set that a length analysis in game mode plays: a library and one mini. The player reads them from memory.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "wsf/format.h"

namespace wsf::rip
{

// The names of the set's files. The analysis builds its mini with kAnalysisLibName as the library.
inline constexpr char kAnalysisLibName[] = "analysis.wsflib";
inline constexpr char kAnalysisMiniName[] = "analysis.miniwsf";

// A reader that gives the player `library` as kAnalysisLibName and `mini` as kAnalysisMiniName. It copies the library
// straight into the player's set. A copy in a map of files first would keep a second copy of the library for each
// analysis that runs. `library` and `mini` must outlive the reader.
inline FileReader AnalysisSetReader(const std::vector<uint8_t>& library, const std::vector<uint8_t>& mini)
{
    return [&library, &mini](const std::string& path, std::vector<uint8_t>& data)
    {
        if (path != kAnalysisLibName && path != kAnalysisMiniName)
        {
            return false;
        }

        data = path == kAnalysisLibName ? library : mini;

        return true;
    };
}

} // namespace wsf::rip
