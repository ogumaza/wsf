// SPDX-License-Identifier: MIT

// The length analysis of a song of a title with SSD (docs/wsf.md, "Game mode for SSD titles"). ntdlib's DSE model
// decides whether the song loops, ends or never sounds, and gives a loop's pass (MeasureSsdSong). WSF's player plays
// the song's set, and its output gives the first sound and the end of a song that ends.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "xsflib/rip/length.h"

#include "rip/ssd.h"

namespace wsf::rip
{

// Plays the song at `song` in the set of `library`, a .wsflib from BuildSsdLibrary, from the song's start `start`, and
// adds the player's first and last sounds to the model's timing `model` (MeasureSsdSong). A loop keeps the model's
// length and pass from the model's first sample on, counted from the player's first sample instead. A song that ends
// gets its length from the player's last sound. The player plays it until 1 s past the model's end and 1 s past its
// last sound. A silent song stays silent. Returns nothing, with the player's message in `error` if it isn't null, when
// the set can't start or the player never sounds a song that the model hears.
std::optional<xsflib::rip::Timing> HearSsdSong(const std::vector<uint8_t>& library, const std::string& song,
                                               const SsdStart& start, const xsflib::rip::Timing& model,
                                               std::string* error = nullptr);

} // namespace wsf::rip
