// SPDX-License-Identifier: MIT

// The length analysis of a song of a title with SSD (see ssd_analysis.h).

#include "rip/ssd_analysis.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ntdlib/jaudio/game_lengths.h"
#include "ntdlib/jaudio/loop_finder.h"
#include "ntdlib/rvl/ax/pb.h"
#include "xsflib/rip/length.h"

#include "rip/analysis_set.h"
#include "rip/ssd.h"
#include "wsf/format.h"
#include "wsf/player.h"

namespace wsf::rip
{
namespace
{

// How long the player plays a song that ends past the model's end, and the silence after its last sound that ends it
// there. The model plays a one-shot wave until its envelope ends. The model's end therefore comes at or after the
// song's.
constexpr long long kPastModelMs = 1'000;

// The most that the title's boot and the driver's loads take before the song starts: the player plays this long past
// the model's first sample before it gives up on a song that never sounds.
constexpr long long kBootMs = 20'000;

// The frames that the player renders at a time: one AX frame.
constexpr std::size_t kBlockFrames = ntdlib::rvl::ax::kSamplesPerFrame;

// The time from the player's first sample to the model's `ms`, a time from the model's first sample.
long long FromFirstSample(const xsflib::rip::Timing& heard, const xsflib::rip::Timing& model, long long ms)
{
    return ms - model.first_sample_ms.value_or(0) + heard.first_sample_ms.value_or(0);
}

} // namespace

std::optional<xsflib::rip::Timing> HearSsdSong(const std::vector<uint8_t>& library, const std::string& song,
                                               const SsdStart& start, const xsflib::rip::Timing& model,
                                               std::string* error)
{
    if (model.silent)
    {
        return model;
    }

    const std::optional<std::vector<uint8_t>> mini = BuildSsdMini(song, start, kAnalysisLibName, {});
    if (!mini)
    {
        if (error)
        {
            *error = "the song's path is too long for the driver";
        }

        return std::nullopt;
    }

    Player player;
    if (!player.Load(kAnalysisMiniName, AnalysisSetReader(library, *mini)) || !player.Start())
    {
        if (error)
        {
            *error = player.Error();
        }

        return std::nullopt;
    }

    // The player plays until its first sound over -72 dB and, for a song that ends, until it has stayed silent for
    // kPastModelMs past the model's end.
    ntdlib::jaudio::GameLengthRules rules;
    rules.sample_rate = Player::kSampleRate;
    rules.block_frames = kBlockFrames;
    ntdlib::jaudio::SoundLength length(rules);
    const bool ends = !model.loop && !model.at_limit && model.fade_ms == 0;
    std::vector<int16_t> block(kBlockFrames * 2);
    while (length.Running())
    {
        if (player.Render(block.data(), kBlockFrames) != kBlockFrames)
        {
            if (error)
            {
                *error = player.Error();
            }

            return std::nullopt;
        }

        length.Hear(block);
        length.EndBlock(true, {});

        const xsflib::rip::Timing heard = length.Ended();
        const long long now = ntdlib::jaudio::FramesToMs(length.Frames(), Player::kSampleRate);
        if (heard.silent)
        {
            if (now > model.first_sample_ms.value_or(0) + kBootMs)
            {
                break;
            }

            continue;
        }

        // A loop's first sound is all that the player adds. A song that ends plays past the model's end and its last
        // sound.
        const bool past_end = now >= FromFirstSample(heard, model, model.length_ms) + kPastModelMs &&
                              now >= heard.length_ms + kPastModelMs;
        if (!ends || past_end)
        {
            break;
        }
    }

    const xsflib::rip::Timing heard = length.Ended();
    if (heard.silent)
    {
        if (error)
        {
            *error = "the player never sounds the song";
        }

        return std::nullopt;
    }

    if (ends)
    {
        return heard;
    }

    // A loop: the model's length and pass, from the player's first sample.
    xsflib::rip::Timing timing = model;
    timing.length_ms = FromFirstSample(heard, model, model.length_ms);
    if (timing.loop)
    {
        timing.loop->start_ms = FromFirstSample(heard, model, model.loop->start_ms);
    }

    return length.Heard(timing);
}

} // namespace wsf::rip
