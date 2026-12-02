// SPDX-License-Identifier: MIT

// wsfrip's rips of the titles whose sound library is SSD: Line Attack Heroes and the three Pokémon Fushigi no Dungeon
// WiiWare games. Such a title rips in game mode only, with a driver profile (rip/ssd.h).

#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "ntdlib/disc/game.h"
#include "xsflib/cli/rip.h"

#include "cli/wsfrip.h"

namespace wsf::cli
{

// Rips `title` from `input` into `out_dir` if its music plays on SSD: each song of its DSE files (smdb), with the wave
// banks that SSD loads, into one set. The model of DSE and the player give the lengths (rip/ssd_analysis.h), and the
// songs that never sound are listed and skipped. A title with SSD's songs and without a driver profile stops with an
// error. Returns the exit code, or nothing for a title whose files contain no song of SSD.
std::optional<int> RipSsdTitle(const std::string& input, const std::filesystem::path& out_dir,
                               const ntdlib::disc::GameFiles& title, const Options& o,
                               xsflib::cli::FileNameRegistries& registries);

} // namespace wsf::cli
