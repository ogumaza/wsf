// SPDX-License-Identifier: MIT

// Game mode for the titles with SSD: driver/ssd.c's block and the sets that play the titles' songs (see ssd.h).

#include "rip/ssd.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <regex>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "ntdlib/disc/game.h"
#include "ntdlib/dol.h"
#include "ntdlib/dse/driver.h"
#include "ntdlib/dse/files.h"
#include "ntdlib/dse/formats.h"
#include "ntdlib/dse/length_model.h"
#include "ntdlib/dse/rip.h"
#include "ntdlib/dse/sets.h"
#include "ntdlib/file_paths.h"
#include "ntdlib/rvl/snd/ssd_setups.h"
#include "xsflib/binary.h"
#include "xsflib/bytes.h"
#include "xsflib/psf/psf.h"
#include "xsflib/sha1.h"

#include "rip/dol_search.h"
#include "rip/profiles.h"
#include "rip/sound_libraries.h"
#include "rip/ssd_driver_blob.h"
#include "wsf/format.h"

namespace wsf::rip
{
namespace
{

using ntdlib::FileNameOf;

static_assert(ssd::kDriverParams == DriverBlock::kAddress);

// The block's version, and its layout after the header of three words (driver/ssd.c's Params): the song and its start,
// the banks, then the profile's words from the content on.
constexpr uint32_t kSsdVersion = DriverBlock::kSsdVersion;
constexpr std::size_t kSongOffset = kSsdSongAddress - DriverBlock::kAddress;
constexpr std::size_t kBankCountOffset = kSongOffset + kSsdPathSize + 4 * kSsdStartWords;
constexpr std::size_t kBanksOffset = kBankCountOffset + 4;
constexpr std::size_t kProfileOffset = kBanksOffset + kSsdMaxBanks * kSsdPathSize;
constexpr std::size_t kCallWords = 5;
constexpr std::size_t kBlockSize = kProfileOffset + 4 * (24 + kCallWords * kSsdMaxCalls + 6);

// SSD's function that starts an aux effect reads its level, its third argument, through a pointer to a byte. A call's
// bit n passes argument n so (driver/ssd.c's Call::pointers).
constexpr uint32_t kEffectLevelPointer = 1u << 2;

// The profile's fields with functions, in the order of SsdFunctions.
constexpr std::array kFunctionFields = {
    &SsdProfile::ai_init,      &SsdProfile::ax_init,         &SsdProfile::axfx_set_hooks,
    &SsdProfile::alloc,        &SsdProfile::suspend_thread,  &SsdProfile::ax_register_callback,
    &SsdProfile::cnt_init,     &SsdProfile::cnt_init_handle, &SsdProfile::cnt_open,
    &SsdProfile::cnt_read,     &SsdProfile::cnt_get_length,  &SsdProfile::clear_settings,
    &SsdProfile::set_heap,     &SsdProfile::set_thread,      &SsdProfile::set_voices,
    &SsdProfile::start_ssd,    &SsdProfile::add_bank,        &SsdProfile::add_song,
    &SsdProfile::prepare_song, &SsdProfile::start_song,      &SsdProfile::song_playing,
};

// Writes `text` with its NUL into a path of the block at `at`. Returns false for a path that the block can't contain.
bool PutPath(uint8_t* at, const std::string& text)
{
    if (text.size() + 1 > kSsdPathSize)
    {
        return false;
    }

    std::fill(at, at + kSsdPathSize, uint8_t{0});
    std::copy(text.begin(), text.end(), at);

    return true;
}

// The title's function of the calls of `kind`, or 0 if the profile has none.
uint32_t CallFunction(const SsdProfile& profile, ntdlib::rvl::snd::SsdCallKind kind)
{
    const auto found = std::ranges::find(profile.call_functions, kind, &SsdCallFunction::kind);

    return found == profile.call_functions.end() ? 0 : found->function;
}

// The profile's words in the block, from the content to song_playing, with the values of `setup`. DriverImage checks
// that the block can contain the setup's calls and that the profile has a function for each.
std::vector<uint32_t> ProfileWords(const SsdProfile& p, const ntdlib::rvl::snd::SsdSetup& setup)
{
    // The start-up, the CNT library, SSD's start-up and the values of the setup, in driver/ssd.c's order.
    std::vector<uint32_t> words = {p.content,        p.ai_init, p.ax_init,        setup.ax_init_mode,
                                   p.axfx_set_hooks, p.alloc,   p.suspend_thread, p.ax_register_callback};
    words.insert(words.end(), {p.cnt_init, p.cnt_init_handle, p.cnt_open, p.cnt_read, p.cnt_get_length});
    words.insert(words.end(), {p.clear_settings, p.set_heap, p.set_thread, p.set_voices, p.start_ssd});
    words.insert(words.end(), {setup.heap_size, setup.thread_mode, setup.thread_priority, setup.voice_first,
                               setup.voice_last, static_cast<uint32_t>(setup.calls.size())});

    // The setup's calls with the title's functions, then empty calls up to kSsdMaxCalls.
    for (std::size_t i = 0; i < kSsdMaxCalls; i++)
    {
        if (i < setup.calls.size())
        {
            const ntdlib::rvl::snd::SsdCall& call = setup.calls[i];
            const uint32_t pointers =
                call.kind == ntdlib::rvl::snd::SsdCallKind::kSoundEffect ? kEffectLevelPointer : 0;
            words.insert(words.end(), {CallFunction(p, call.kind), call.args[0], call.args[1], call.args[2], pointers});
        }
        else
        {
            words.insert(words.end(), {0, 0, 0, 0, 0});
        }
    }

    words.insert(words.end(), {p.add_bank, p.add_song, p.prepare_song, p.start_song, setup.start_mode, p.song_playing});

    return words;
}

// The driver's image with the block filled in for `profile` and `banks`. Returns nothing and sets `error` if the block
// can't contain them.
std::optional<std::vector<uint8_t>> DriverImage(const SsdProfile& profile, const std::vector<std::string>& banks,
                                                std::string* error)
{
    std::vector<uint8_t> image(std::begin(ssd::kDriverBlob), std::end(ssd::kDriverBlob));
    uint8_t* block = image.data() + (ssd::kDriverParams - ssd::kDriverBase);
    if (image.size() < ssd::kDriverParams - ssd::kDriverBase + kBlockSize ||
        xsflib::LoadBe32(block + DriverBlock::kVersionOffset) != kSsdVersion)
    {
        return LibraryError(error, "the SSD driver doesn't match its block");
    }

    if (banks.size() > kSsdMaxBanks)
    {
        return LibraryError(error, "too many wave banks: the SSD driver loads at most " + std::to_string(kSsdMaxBanks));
    }

    if (!profile.setup)
    {
        return LibraryError(error, "the profile has no setup");
    }

    if (profile.setup->calls.size() > kSsdMaxCalls)
    {
        return LibraryError(
            error, "the setup has too many calls: the SSD driver makes at most " + std::to_string(kSsdMaxCalls));
    }

    for (const ntdlib::rvl::snd::SsdCall& call : profile.setup->calls)
    {
        if (CallFunction(profile, call.kind) == 0)
        {
            return LibraryError(error, "the profile has no function for a call of its setup");
        }
    }

    // A setup that moves SSD's thread or voices from SSD's defaults requires the title's setter of them.
    const ntdlib::rvl::snd::SsdSetup defaults;
    const ntdlib::rvl::snd::SsdSetup& setup = *profile.setup;
    if (profile.set_thread == 0 &&
        (setup.thread_mode != defaults.thread_mode || setup.thread_priority != defaults.thread_priority))
    {
        return LibraryError(error, "the setup sets SSD's thread, and the profile has no setter of it");
    }

    if (profile.set_voices == 0 &&
        (setup.voice_first != defaults.voice_first || setup.voice_last != defaults.voice_last))
    {
        return LibraryError(error, "the setup sets SSD's voices, and the profile has no setter of them");
    }

    xsflib::StoreBe32(block + kBankCountOffset, static_cast<uint32_t>(banks.size()));
    for (std::size_t i = 0; i < banks.size(); i++)
    {
        if (!PutPath(block + kBanksOffset + i * kSsdPathSize, banks[i]))
        {
            return LibraryError(error, "the path of the wave bank " + banks[i] + " is longer than " +
                                           std::to_string(kSsdPathSize - 1) + " bytes");
        }
    }

    const std::vector<uint32_t> words = ProfileWords(profile, *profile.setup);
    for (std::size_t i = 0; i < words.size(); i++)
    {
        xsflib::StoreBe32(block + kProfileOffset + 4 * i, words[i]);
    }

    return image;
}

// The files of a library that plays `songs` of `files`: the banks, in the order of loading, then the songs, each as its
// path in the set and its bytes. `banks` gets the banks' paths. Returns nothing and sets `error` when there's no song,
// when the songs load other banks, when a path is longer than the driver's block holds, or when two of the files have
// the same path in the set.
std::optional<std::vector<std::pair<std::string, std::vector<uint8_t>>>> LibraryFiles(
    std::span<const ntdlib::dse::NamedFile> files, std::span<const ntdlib::dse::SequenceSet> songs,
    std::vector<std::string>& banks, std::string* error)
{
    if (songs.empty())
    {
        return LibraryError(error, "no song to rip");
    }

    // One list of banks for every song.
    for (const ntdlib::dse::SequenceSet& song : songs)
    {
        if (song.banks != songs.front().banks)
        {
            return LibraryError(error, files[song.file].path + " loads other wave banks than " +
                                           files[songs.front().file].path +
                                           ". A set of SSD's driver loads one list of banks.");
        }
    }

    std::vector<std::size_t> kept = songs.front().banks;
    for (const ntdlib::dse::SequenceSet& song : songs)
    {
        kept.push_back(song.file);
    }

    // Each file's path in the set's one archive.
    std::vector<std::pair<std::string, std::vector<uint8_t>>> library;
    std::set<std::string> paths;
    for (const std::size_t index : kept)
    {
        const std::string path = FileNameOf(files[index].path);
        if (path.size() + 1 > kSsdPathSize)
        {
            return LibraryError(
                error, "the path of " + path + " is longer than " + std::to_string(kSsdPathSize - 1) + " bytes");
        }

        if (!paths.insert(path).second)
        {
            return LibraryError(error, "two files of the title have the path " + path +
                                           " in the set: the title's contents read one archive in a set");
        }

        library.emplace_back(path, std::vector<uint8_t>(files[index].bytes.begin(), files[index].bytes.end()));
    }

    banks.clear();
    for (const std::size_t index : songs.front().banks)
    {
        banks.push_back(FileNameOf(files[index].path));
    }

    return library;
}

} // namespace

std::vector<uint32_t> SsdFunctions(const SsdProfile& profile)
{
    std::vector<uint32_t> functions;
    for (const uint32_t SsdProfile::* field : kFunctionFields)
    {
        if (profile.*field)
        {
            functions.push_back(profile.*field);
        }
    }

    for (const SsdCallFunction& call : profile.call_functions)
    {
        functions.push_back(call.function);
    }

    return functions;
}

std::optional<SsdProfile> DeriveSsdProfile(const SsdProfile& source, std::span<const uint8_t> dol_bytes,
                                           const ntdlib::rvl::snd::SsdSetup& setup)
{
    const std::optional<ntdlib::Dol> dol = ntdlib::Dol::Parse(dol_bytes);
    std::vector<uint32_t> addresses = SsdFunctions(source);
    addresses.insert(addresses.end(), source.anchors.begin(), source.anchors.end());
    if (!dol || source.anchors.size() != kSsdAnchors || source.signatures.size() != addresses.size())
    {
        return std::nullopt;
    }

    const std::optional<std::vector<uint32_t>> found = FindFunctions(*dol, addresses, source.signatures);
    const std::optional<uint32_t> main = FindMain(*dol);
    if (!found || !main)
    {
        return std::nullopt;
    }

    // Each function moved as its signature says. The calls' functions follow the fields.
    const auto moved = [&addresses, &found](uint32_t address)
    {
        const auto at = std::find(addresses.begin(), addresses.end(), address);
        return address && at != addresses.end() ? (*found)[static_cast<std::size_t>(at - addresses.begin())] : address;
    };

    SsdProfile derived = source;
    for (uint32_t SsdProfile::* field : kFunctionFields)
    {
        derived.*field = moved(source.*field);
    }

    for (SsdCallFunction& call : derived.call_functions)
    {
        call.function = moved(call.function);
    }

    std::copy(found->end() - static_cast<std::ptrdiff_t>(source.anchors.size()), found->end(), derived.anchors.begin());
    derived.main = *main;
    derived.setup = &setup;
    derived.derive_for.clear();
    derived.signatures.clear();
    derived.derived_from = source.setup;

    return derived;
}

std::optional<SsdProfile> FindSsdProfile(std::span<const uint8_t> dol)
{
    const ntdlib::rvl::snd::SsdSetup* setup = ntdlib::rvl::snd::SsdSetupOf(xsflib::Sha1::Hex(xsflib::Sha1::Of(dol)));
    if (!setup)
    {
        return std::nullopt;
    }

    for (const SsdProfile& profile : KnownSsdProfiles())
    {
        if (profile.setup == setup)
        {
            return profile;
        }
    }

    for (const SsdProfile& profile : KnownSsdProfiles())
    {
        if (std::ranges::find(profile.derive_for, setup->game_id) != profile.derive_for.end())
        {
            if (std::optional<SsdProfile> derived = DeriveSsdProfile(profile, dol, *setup))
            {
                return derived;
            }
        }
    }

    return std::nullopt;
}

std::optional<std::vector<uint8_t>> SsdSongPatch(const std::string& song, const SsdStart& start)
{
    std::vector<uint8_t> patch(kSsdPathSize + 4 * kSsdStartWords);
    if (!PutPath(patch.data(), song))
    {
        return std::nullopt;
    }

    for (std::size_t i = 0; i < kSsdStartWords; i++)
    {
        xsflib::StoreBe32(&patch[kSsdPathSize + 4 * i], start[i]);
    }

    return patch;
}

std::optional<std::vector<uint8_t>> BuildSsdLibrary(const ntdlib::disc::GameFiles& title, const SsdProfile& profile,
                                                    std::span<const ntdlib::dse::NamedFile> files,
                                                    std::span<const ntdlib::dse::SequenceSet> sets, const Tags& tags,
                                                    std::string* error)
{
    std::vector<std::string> banks;
    std::optional<std::vector<std::pair<std::string, std::vector<uint8_t>>>> set_files =
        LibraryFiles(files, sets, banks, error);
    if (!set_files)
    {
        return std::nullopt;
    }

    const std::optional<ntdlib::Dol> dol = ntdlib::Dol::Parse(title.dol);
    if (!dol)
    {
        return LibraryError(error, "the title's main program isn't a DOL");
    }

    std::optional<std::vector<uint8_t>> driver = DriverImage(profile, banks, error);
    if (!driver)
    {
        return std::nullopt;
    }

    const GameLibrary library{.driver = std::move(*driver),
                              .base = ssd::kDriverBase,
                              .entry = ssd::kDriverEntry,
                              .main = profile.main,
                              .ios_version = 0,
                              .files = std::move(*set_files)};

    return BuildGameLibrary(title, *dol, library, tags, error);
}

std::optional<std::vector<uint8_t>> BuildSsdMini(const std::string& song, const SsdStart& start,
                                                 const std::string& lib_name, const Tags& tags)
{
    const std::optional<std::vector<uint8_t>> patch = SsdSongPatch(song, start);
    if (!patch)
    {
        return std::nullopt;
    }

    ProgramBuilder program;
    program.AddMemory(kSsdSongAddress, *patch);
    Tags mini_tags = tags;
    mini_tags["_lib"] = lib_name;

    return xsflib::psf::WritePsf(kPsfVersionWsf, {}, program.Data(), mini_tags);
}

void FindSsdFiles(const ntdlib::disc::GameFiles& title, SsdFiles& found)
{
    found.files = ntdlib::dse::FindGameFiles(title, found.storage);
}

bool HasSsdSongs(std::span<const ntdlib::dse::NamedFile> files)
{
    return std::ranges::any_of(files, ntdlib::dse::IsBigEndianSong, &ntdlib::dse::NamedFile::bytes);
}

std::vector<SsdTitleSong> SsdSongs(std::span<const ntdlib::dse::NamedFile> files)
{
    const std::vector<ntdlib::dse::rip::Job> all = ntdlib::dse::rip::SelectSequences(files, std::regex(""), true);
    std::vector<SsdTitleSong> songs;
    for (std::size_t i = 0; i < all.size(); i++)
    {
        const std::optional<ntdlib::dse::SequenceSet> set = ntdlib::dse::FindSequenceSet(files, all[i].sequence);
        if (set)
        {
            songs.push_back({.index = static_cast<uint32_t>(i),
                             .label = all[i].label,
                             .path = FileNameOf(all[i].sequence.path),
                             .set = *set});
        }
    }

    return songs;
}

std::optional<xsflib::rip::Timing> MeasureSsdSong(std::span<const ntdlib::dse::NamedFile> files,
                                                  const ntdlib::dse::SequenceSet& set,
                                                  const ntdlib::rvl::snd::SsdSetup& setup, xsflib::rip::Limit limit)
{
    try
    {
        return ntdlib::dse::MeasureRevolutionSong(files, set, limit, ntdlib::rvl::snd::SsdSongStart(setup),
                                                  ntdlib::rvl::snd::SsdVoiceCount(setup));
    }
    catch (const xsflib::FormatError&)
    {
        return std::nullopt;
    }
}

} // namespace wsf::rip
