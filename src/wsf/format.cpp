// SPDX-License-Identifier: MIT

// The WSF file format (see format.h and docs/wsf.md).

#include "wsf/format.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ntdlib/rvl/ax/pb.h"
#include "xsflib/bytes.h"
#include "xsflib/psf/descriptor.h"
#include "xsflib/psf/psf.h"
#include "xsflib/psf/streaming.h"
#include "xsflib/text.h"

#include "wsf/models.h"

namespace wsf
{
namespace
{

// The most sounds in one of a descriptor's lists: an effect's sounds, the sends or the silenced tracks.
constexpr uint32_t kMaxListSounds = 0x10000;

// Each of ReadEffectSetups, ReadSends and ReadTracks reads its part of the effects at `pos` (see
// ArchiveDescriptor::Serialize) and moves `pos` past it. Data that ends before the part has none of it. Each returns
// false if the part runs past the end of the data, or holds more than a descriptor can.

// The effects. An effect of an unknown type, or whose size doesn't fit its type, and an effect whose bus isn't A, B or
// C are skipped.
bool ReadEffectSetups(const std::vector<uint8_t>& data, std::size_t& pos, std::vector<nw4r::EffectSetup>& out)
{
    static constexpr uint32_t kMaxEffects = 16;
    static constexpr uint32_t kMaxPresets = 64;
    if (pos + 4 > data.size())
    {
        return true;
    }

    const uint32_t count = xsflib::LoadLe32(&data[pos]);
    pos += 4;
    if (count > kMaxEffects)
    {
        return false;
    }

    for (uint32_t e = 0; e < count; e++)
    {
        if (pos + 12 > data.size())
        {
            return false;
        }

        nw4r::EffectSetup effect;
        effect.bus = data[pos];
        effect.type = static_cast<nw4r::EffectType>(data[pos + 1]);
        const uint32_t words = data[pos + 2];
        const uint32_t presets = xsflib::LoadLe32(&data[pos + 4]);
        const uint32_t sounds = xsflib::LoadLe32(&data[pos + 8]);
        pos += 12;
        if (presets > kMaxPresets || sounds > kMaxListSounds ||
            pos + 4ull * words * std::max(presets, 1u) + 4ull * sounds > data.size())
        {
            return false;
        }

        const auto read_params = [&]()
        {
            nw4r::EffectParams params{};
            for (uint32_t i = 0; i < words; i++)
            {
                if (i < params.size())
                {
                    params[i] = xsflib::LoadLe32(&data[pos]);
                }

                pos += 4;
            }

            return params;
        };

        if (presets == 0)
        {
            effect.params = read_params();
        }

        for (uint32_t i = 0; i < presets; i++)
        {
            effect.presets.push_back(read_params());
        }

        for (uint32_t i = 0; i < sounds; i++, pos += 4)
        {
            effect.sounds.push_back(xsflib::LoadLe32(&data[pos]));
        }

        const int expected = nw4r::EffectParamWords(effect.type);
        if (expected != 0 && words == static_cast<uint32_t>(expected) && effect.bus < ax::kAuxBusCount)
        {
            out.push_back(std::move(effect));
        }
    }

    return true;
}

// The sends that the game sets on sounds. A send whose bus isn't A, B, C or the main mix is skipped.
bool ReadSends(const std::vector<uint8_t>& data, std::size_t& pos, std::vector<nw4r::SoundSend>& sends)
{
    if (pos + 4 > data.size())
    {
        return true;
    }

    const uint32_t send_count = xsflib::LoadLe32(&data[pos]);
    pos += 4;
    if (send_count > kMaxListSounds || pos + 12ull * send_count > data.size())
    {
        return false;
    }

    for (uint32_t i = 0; i < send_count; i++, pos += 12)
    {
        const uint32_t bus = xsflib::LoadLe32(&data[pos + 4]);
        if (bus < ax::kAuxBusCount || bus == nw4r::kMainSendBus)
        {
            sends.push_back({xsflib::LoadLe32(&data[pos]), static_cast<int>(bus),
                             std::bit_cast<float>(xsflib::LoadLe32(&data[pos + 8]))});
        }
    }

    return true;
}

// The tracks that the game silences on sounds. Tracks beyond track 15 are skipped.
bool ReadTracks(const std::vector<uint8_t>& data, std::size_t& pos, std::vector<nw4r::SoundTracks>& tracks)
{
    if (pos + 4 > data.size())
    {
        return true;
    }

    const uint32_t track_count = xsflib::LoadLe32(&data[pos]);
    pos += 4;
    if (track_count > kMaxListSounds || pos + 8ull * track_count > data.size())
    {
        return false;
    }

    for (uint32_t i = 0; i < track_count; i++, pos += 8)
    {
        const uint32_t played = xsflib::LoadLe32(&data[pos + 4]);
        if (played <= nw4r::kAllTracks)
        {
            tracks.push_back({xsflib::LoadLe32(&data[pos]), static_cast<uint16_t>(played)});
        }
    }

    return true;
}

// Reads the effects, the sends and the tracks from `data` at `pos`. Returns false if one of the parts is damaged.
bool ParseEffects(const std::vector<uint8_t>& data, std::size_t pos, nw4r::ArchiveEffects& effects)
{
    return ReadEffectSetups(data, pos, effects.setups) && ReadSends(data, pos, effects.sends) &&
           ReadTracks(data, pos, effects.tracks);
}

// The error for a descriptor of `kind` ("process" or "archive") with a version other than 1 to `latest`, or nothing.
// The message names the versions that the player supports: "versions 1 and 2", or "versions 1 to 3".
std::optional<std::string> CheckVersions(const char* kind, uint32_t version, uint32_t latest)
{
    if (version >= 1 && version <= latest)
    {
        return std::nullopt;
    }

    const std::string supported = latest == 2 ? "versions 1 and 2" : "versions 1 to " + std::to_string(latest);

    return std::string(kind) + " descriptor version " + std::to_string(version) + "; this player supports " + supported;
}

} // namespace

std::optional<uint16_t> ParseTracks(std::string_view text)
{
    constexpr xsflib::IntegerRules kTrackRules{.base = 10, .minus = false};

    uint32_t tracks = 0;
    for (const std::string_view part : xsflib::SplitList(text))
    {
        // A track, or a range of tracks: "8" or "8-14".
        const std::size_t dash = part.find('-');
        const std::optional<int64_t> first = xsflib::ParseInteger(part.substr(0, dash), kTrackRules);
        const std::optional<int64_t> last =
            dash == std::string_view::npos ? first : xsflib::ParseInteger(part.substr(dash + 1), kTrackRules);
        if (!first || !last || *first > *last || *last > 15)
        {
            return std::nullopt;
        }

        for (int64_t track = *first; track <= *last; track++)
        {
            tracks |= 1u << track;
        }
    }

    if (tracks == 0)
    {
        return std::nullopt;
    }

    return static_cast<uint16_t>(tracks);
}

std::string FormatTracks(uint16_t tracks)
{
    std::string text;
    const auto add = [&text](const std::string& part)
    {
        text += (text.empty() ? "" : ", ") + part;
    };

    int track = 0;
    while (track < 16)
    {
        if ((tracks >> track & 1) == 0)
        {
            track++;
            continue;
        }

        int last = track;
        while (last < 15 && (tracks >> (last + 1) & 1) != 0)
        {
            last++;
        }

        if (last - track >= 2)
        {
            add(std::to_string(track) + "-" + std::to_string(last));
        }
        else
        {
            for (int t = track; t <= last; t++)
            {
                add(std::to_string(t));
            }
        }

        track = last + 1;
    }

    return text;
}

std::optional<float> ParseTempo(std::string_view text)
{
    constexpr std::string_view kSpace = " \t\r\n";

    const std::size_t from = text.find_first_not_of(kSpace);
    if (from == std::string_view::npos)
    {
        return std::nullopt;
    }

    text = text.substr(from, text.find_last_not_of(kSpace) + 1 - from);
    const std::optional<xsflib::DecimalNumber> number = xsflib::ReadDecimal(text);
    if (!number || number->length != text.size() || !(number->value >= 0.25 && number->value <= 4.0))
    {
        return std::nullopt;
    }

    return static_cast<float>(number->value);
}

nw4r::Arrangement ArrangementFromTags(const Tags& tags, uint16_t tracks)
{
    nw4r::Arrangement arrangement;
    arrangement.tracks = tracks;
    if (const auto it = tags.find(kTracksTag); it != tags.end())
    {
        arrangement.tracks = ParseTracks(it->second).value_or(arrangement.tracks);
    }

    if (const auto it = tags.find(kTempoTag); it != tags.end())
    {
        arrangement.tempo_ratio = ParseTempo(it->second).value_or(arrangement.tempo_ratio);
    }

    if (const auto it = tags.find(kVariablesTag); it != tags.end())
    {
        arrangement.variables = xsflib::psf::ParseVariables(it->second).value_or(arrangement.variables);
    }

    return arrangement;
}

std::string FormatTempo(float tempo_ratio)
{
    // A ratio from 0.25 to 4 has its first significant digit just before the point or just after it. "%.*g" therefore
    // writes no exponent for one. Nine significant digits give back any float.
    std::array<char, 32> text{};
    for (int digits = 1; digits <= 9; digits++)
    {
        std::snprintf(text.data(), text.size(), "%.*g", digits, static_cast<double>(tempo_ratio));
        if (ParseTempo(text.data()) == tempo_ratio)
        {
            break;
        }
    }

    return text.data();
}

Tags ArrangementTags(const nw4r::Arrangement& arrangement)
{
    Tags tags;
    tags[kTracksTag] = FormatTracks(arrangement.tracks);

    if (arrangement.tempo_ratio != 1.0f)
    {
        tags[kTempoTag] = FormatTempo(arrangement.tempo_ratio);
    }

    if (!arrangement.variables.empty())
    {
        tags[kVariablesTag] = xsflib::psf::FormatVariables(arrangement.variables);
    }

    return tags;
}

std::vector<uint8_t> ProcessDescriptor::Serialize() const
{
    std::vector<uint8_t> v;
    xsflib::psf::Put32(v, kMagic);
    xsflib::psf::Put32(v, version);
    xsflib::psf::Put32(v, entry);
    xsflib::psf::Put32(v, status_address);
    xsflib::psf::Put32(v, ios_version);
    xsflib::psf::Put32(v, flags);
    if (IsTitle())
    {
        uint8_t title[8];
        xsflib::StoreLe64(title, title_id);
        v.insert(v.end(), std::begin(title), std::end(title));
    }

    return v;
}

std::optional<ProcessDescriptor> ProcessDescriptor::Parse(const std::vector<uint8_t>& data)
{
    if (data.size() < 24 || xsflib::LoadLe32(data.data()) != kMagic)
    {
        return std::nullopt;
    }

    ProcessDescriptor d;
    d.version = xsflib::LoadLe32(&data[4]);
    d.entry = xsflib::LoadLe32(&data[8]);
    d.status_address = xsflib::LoadLe32(&data[12]);
    d.ios_version = xsflib::LoadLe32(&data[16]);
    d.flags = xsflib::LoadLe32(&data[20]);

    // A title's descriptor that ends before its title ID isn't one.
    if (d.IsTitle())
    {
        if (data.size() < 32)
        {
            return std::nullopt;
        }

        d.title_id = xsflib::LoadLe64(&data[24]);
    }

    return d;
}

std::optional<std::string> ProcessDescriptor::Check() const
{
    // Version 2 has version 1's flags.
    if (auto err = CheckVersions("process", version, kTitleVersion))
    {
        return err;
    }

    return xsflib::psf::CheckDescriptorFlags("process", flags, kFlagDspRequired);
}

bool ProcessDescriptor::IsTitle() const
{
    return version == kTitleVersion;
}

std::vector<uint8_t> ArchiveDescriptor::Serialize() const
{
    std::vector<uint8_t> v;
    xsflib::psf::Put32(v, kMagic);
    xsflib::psf::Put32(v, version);
    xsflib::psf::Put32(v, flags);
    xsflib::psf::Put32(v, output_mode);
    xsflib::psf::Put32(v, microcode_address);

    xsflib::psf::PutPath(v, archive_path);
    xsflib::psf::PutPath(v, microcode_path);
    xsflib::psf::PadTo4(v);
    xsflib::psf::Put32(v, snd_build);

    // The effects: their count, then each one's bus, type, size in words, number of presets and number of sounds, then
    // its parameter words and its sounds. Then the sends: their count, then each one's sound, bus and send. Then the
    // tracks: their count, then each sound and the tracks that it plays.
    if (!effects.setups.empty() || !effects.sends.empty() || !effects.tracks.empty())
    {
        xsflib::psf::Put32(v, static_cast<uint32_t>(effects.setups.size()));
        for (const nw4r::EffectSetup& effect : effects.setups)
        {
            const int words = nw4r::EffectParamWords(effect.type);
            v.push_back(static_cast<uint8_t>(effect.bus));
            v.push_back(static_cast<uint8_t>(effect.type));
            v.push_back(static_cast<uint8_t>(words));
            v.push_back(0);
            xsflib::psf::Put32(v, static_cast<uint32_t>(effect.presets.size()));
            xsflib::psf::Put32(v, static_cast<uint32_t>(effect.sounds.size()));

            const auto put_params = [&](const nw4r::EffectParams& params)
            {
                for (int i = 0; i < words; i++)
                {
                    xsflib::psf::Put32(v, params[static_cast<std::size_t>(i)]);
                }
            };

            if (effect.presets.empty())
            {
                put_params(effect.params);
            }

            for (const nw4r::EffectParams& preset : effect.presets)
            {
                put_params(preset);
            }

            for (const uint32_t sound : effect.sounds)
            {
                xsflib::psf::Put32(v, sound);
            }
        }

        xsflib::psf::Put32(v, static_cast<uint32_t>(effects.sends.size()));
        for (const nw4r::SoundSend& send : effects.sends)
        {
            xsflib::psf::Put32(v, send.sound);
            xsflib::psf::Put32(v, static_cast<uint32_t>(send.bus));
            xsflib::psf::Put32(v, std::bit_cast<uint32_t>(send.send));
        }
    }

    if (!effects.tracks.empty())
    {
        xsflib::psf::Put32(v, static_cast<uint32_t>(effects.tracks.size()));
        for (const nw4r::SoundTracks& played : effects.tracks)
        {
            xsflib::psf::Put32(v, played.sound);
            xsflib::psf::Put32(v, played.tracks);
        }
    }

    return v;
}

std::optional<ArchiveDescriptor> ArchiveDescriptor::Parse(const std::vector<uint8_t>& data)
{
    if (data.size() < 24 || xsflib::LoadLe32(data.data()) != kMagic)
    {
        return std::nullopt;
    }

    ArchiveDescriptor d;
    d.version = xsflib::LoadLe32(&data[4]);
    d.flags = xsflib::LoadLe32(&data[8]);
    d.output_mode = xsflib::LoadLe32(&data[12]);
    d.microcode_address = xsflib::LoadLe32(&data[16]);

    std::size_t pos = 20;
    const std::optional<std::string> archive = xsflib::psf::ReadPath(data, pos);
    const std::optional<std::string> microcode = archive ? xsflib::psf::ReadPath(data, pos) : std::nullopt;
    if (!microcode)
    {
        return std::nullopt;
    }

    d.archive_path = *archive;
    d.microcode_path = *microcode;

    // The build of NW4R SND follows the paths' padding. A descriptor that ends before the build gives none.
    pos = (pos + 3) & ~std::size_t{3};
    if (pos + 4 <= data.size())
    {
        d.snd_build = xsflib::LoadLe32(&data[pos]);
        pos += 4;
    }

    if (!ParseEffects(data, pos, d.effects))
    {
        return std::nullopt;
    }

    return d;
}

std::optional<std::string> ArchiveDescriptor::Check() const
{
    // Versions 2 and 3 have version 1's flags and output modes.
    if (auto err = CheckVersions("archive", version, kMoodVersion))
    {
        return err;
    }

    if (auto err = xsflib::psf::CheckDescriptorFlags("archive", flags, kFlagDspRequired))
    {
        return err;
    }

    return xsflib::psf::CheckDescriptorOutputMode("archive", output_mode);
}

bool RequiresMoodVersion(const nw4r::ArchiveEffects& effects)
{
    const auto is_mood = [](const nw4r::EffectSetup& setup)
    {
        return setup.type == nw4r::EffectType::kPhotoMood;
    };
    const auto is_main = [](const nw4r::SoundSend& send)
    {
        return send.bus == nw4r::kMainSendBus;
    };
    return std::any_of(effects.setups.begin(), effects.setups.end(), is_mood) ||
           std::any_of(effects.sends.begin(), effects.sends.end(), is_main);
}

std::vector<uint32_t> SoundsToPlay(const LoadedSet& set)
{
    if (!set.archive || set.sounds.empty())
    {
        return {};
    }

    if (set.archive->version == ArchiveDescriptor::kVersion)
    {
        return {set.sounds.front()};
    }

    return set.sounds;
}

} // namespace wsf
