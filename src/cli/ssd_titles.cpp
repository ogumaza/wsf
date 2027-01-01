// SPDX-License-Identifier: MIT

// wsfrip's rips of the titles whose sound library is SSD (see ssd_titles.h).

#include "cli/ssd_titles.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <regex>
#include <string>
#include <vector>

#include "ntdlib/disc/game.h"
#include "ntdlib/dse/sets.h"
#include "ntdlib/file_paths.h"
#include "ntdlib/rvl/snd/ssd_setups.h"
#include "xsflib/binary.h"
#include "xsflib/cli/length_analysis.h"
#include "xsflib/cli/rip.h"
#include "xsflib/rip/file_names.h"
#include "xsflib/rip/length.h"
#include "xsflib/rip/tool.h"
#include "xsflib/text.h"

#include "cli/stage.h"
#include "cli/wsfrip.h"
#include "rip/ssd.h"
#include "rip/ssd_analysis.h"
#include "wsf/format.h"

namespace wsf::cli
{
namespace
{

namespace fs = std::filesystem;

// A song of a title with SSD to rip.
struct SsdJob
{
    uint32_t index = 0;           // the song's place among the title's songs, from 0
    std::string label;            // the song's file name without its extension
    std::string path;             // the song's path in the set
    ntdlib::dse::SequenceSet set; // the song's file and banks among the title's files
    std::optional<xsflib::rip::Timing> timing;
    std::string error; // why the length analysis failed, if it did
};

// The songs of `files` (rip::SsdSongs) whose labels match --only. Every song of a title is music: --bgm selects them
// all. The banks of sound effects (sedb) aren't ripped yet.
std::vector<SsdJob> SelectSongs(const std::vector<ntdlib::dse::NamedFile>& files, const Options& o)
{
    std::vector<SsdJob> jobs;
    for (const rip::SsdTitleSong& song : rip::SsdSongs(files))
    {
        if (std::regex_search(song.label, o.only))
        {
            jobs.push_back({.index = song.index, .label = song.label, .path = song.path, .set = song.set});
        }
    }

    return jobs;
}

// Lists the title's songs with the banks that SSD loads for each, and the driver profile.
void ListSongs(const std::vector<ntdlib::dse::NamedFile>& files, const std::vector<SsdJob>& songs,
               const rip::SsdProfile* profile)
{
    std::fprintf(stderr, "%s of SSD:\n", xsflib::Counted(songs.size(), "song", "songs").c_str());
    for (const SsdJob& job : songs)
    {
        std::string banks;
        for (const std::size_t bank : job.set.banks)
        {
            banks += (banks.empty() ? "" : ", ") + ntdlib::FileNameOf(files[bank].path);
        }

        std::fprintf(stderr, "  %s (%s), banks: %s\n", job.label.c_str(), files[job.set.file].path.c_str(),
                     banks.c_str());
    }

    if (profile)
    {
        std::fprintf(stderr, "profile: %.*s (game mode)\n", static_cast<int>(profile->setup->name.size()),
                     profile->setup->name.data());
    }
    else
    {
        std::fprintf(stderr, "no driver profile for this title: WSF can't rip it\n");
    }
}

// The names of the titles that WSF has profiles for: those made for a title's main program, and those that a profile
// derives for (SsdProfile::derive_for), in the order of ntdlib::rvl::snd::kSsdSetups.
std::string ProfileTitleNames()
{
    std::string names;
    for (const ntdlib::rvl::snd::SsdSetup& setup : ntdlib::rvl::snd::kSsdSetups)
    {
        const auto covers = [&setup](const rip::SsdProfile& profile)
        {
            return profile.setup == &setup ||
                   std::ranges::find(profile.derive_for, setup.game_id) != profile.derive_for.end();
        };
        if (std::ranges::any_of(rip::KnownSsdProfiles(), covers))
        {
            names += (names.empty() ? "" : ", ") + std::string(setup.name);
        }
    }

    return names;
}

// The length analysis of each job: the model's timing, then the player's first and last sounds (rip/ssd_analysis.h).
// Music runs to the long limit.
void AnalyzeSongs(std::vector<SsdJob>& jobs, const std::vector<ntdlib::dse::NamedFile>& files,
                  const std::vector<uint8_t>& lib, const rip::SsdProfile& profile, unsigned threads)
{
    const auto analyze = [&](SsdJob& job)
    {
        const std::optional<xsflib::rip::Timing> model =
            rip::MeasureSsdSong(files, job.set, *profile.setup, xsflib::rip::Limit::kLong);
        if (model)
        {
            job.timing = rip::HearSsdSong(lib, job.path, profile.setup->start, *model, &job.error);
        }
        else
        {
            job.error = "the model can't measure the song";
        }

        if (!job.timing && !job.error.empty())
        {
            std::fprintf(stderr, "warning: %s: %s\n", job.label.c_str(), job.error.c_str());
        }

        return true;
    };

    xsflib::cli::AnalyzeLengths(jobs, threads, analyze);
}

} // namespace

std::optional<int> RipSsdTitle(const std::string& input, const fs::path& out_dir, const ntdlib::disc::GameFiles& title,
                               const Options& o, xsflib::cli::FileNameRegistries& registries)
{
    // A title whose files the search can't read rips as a title without SSD.
    rip::SsdFiles found;
    try
    {
        const xsflib::cli::ProgressTicker stage = StartStage("looking for SSD's songs");
        rip::FindSsdFiles(title, found);
    }
    catch (const xsflib::FormatError& e)
    {
        std::fprintf(stderr, "note: the search for SSD's songs can't read the title's files: %s\n", e.what());
        return std::nullopt;
    }

    if (!rip::HasSsdSongs(found.files))
    {
        return std::nullopt;
    }

    // The songs, and the profile that plays them.
    const std::optional<rip::SsdProfile> profile = rip::FindSsdProfile(title.dol);
    if (o.list)
    {
        ListSongs(found.files, SelectSongs(found.files, Options{}), profile ? &*profile : nullptr);
        return 0;
    }

    if (!profile)
    {
        std::fprintf(stderr,
                     "error: this title's music plays on SSD, and WSF has no driver profile for its main program "
                     "(known: %s)\n",
                     ProfileTitleNames().c_str());
        return 1;
    }

    if (o.mode == "archive" || !o.only_archive.empty() || !o.ArchiveOptionsGiven().empty())
    {
        std::fprintf(stderr,
                     "error: this title's music plays on SSD. Such a title rips in game mode only. Leave out "
                     "--mode archive, --archive and the options of archive mode.\n");
        return 2;
    }

    if (profile->derived_from)
    {
        std::fprintf(stderr,
                     "note: this profile comes from the one for %.*s. Its functions were found in this title's "
                     "main program.\n",
                     static_cast<int>(profile->derived_from->name.size()), profile->derived_from->name.data());
    }

    std::vector<SsdJob> jobs = SelectSongs(found.files, o);
    if (jobs.empty())
    {
        return !o.only_text.empty() || o.bgm ? xsflib::rip::NoSoundMatches(o.only_text, o.bgm) : 0;
    }

    // One library of every selected song, with the banks that SSD loads.
    std::vector<ntdlib::dse::SequenceSet> sets;
    for (const SsdJob& job : jobs)
    {
        sets.push_back(job.set);
    }

    std::string error;
    const std::string game_name = o.game_name.empty() ? title.Title() : o.game_name;
    const Tags common = xsflib::cli::RipTags(o, game_name, "wsf", "game");
    const auto build_library = [&]
    {
        const xsflib::cli::ProgressTicker stage = StartStage(kBuildingLibrary);

        return rip::BuildSsdLibrary(title, *profile, found.files, sets, common, &error);
    };
    const std::optional<std::vector<uint8_t>> lib = build_library();
    if (!lib)
    {
        std::fprintf(stderr, "error: %s\n", error.c_str());
        return 1;
    }

    std::size_t silent = 0;
    if (o.lengths)
    {
        AnalyzeSongs(jobs, found.files, *lib, *profile, o.jobs);
        silent = xsflib::cli::SkipSilent(jobs);
    }

    // The songs' minis.
    const std::string skipped_text = xsflib::cli::SkippedText(0, "", silent, "song");
    xsflib::rip::FileNames& names = xsflib::cli::NamesIn(registries, out_dir, ".wsflib", ".miniwsf");
    const auto build_mini = [&profile](const std::string& lib_name, const SsdJob& job, Tags tags)
    {
        return *rip::BuildSsdMini(job.path, profile->setup->start, lib_name, tags);
    };
    return WriteGameSet(input, out_dir, names, game_name, *lib, jobs, common, build_mini, skipped_text);
}

} // namespace wsf::cli
