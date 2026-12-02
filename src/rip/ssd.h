// SPDX-License-Identifier: MIT

// Game mode for the titles whose sound library is SSD: the driver profiles of the titles (ssd_profiles.cpp) and the
// sets that play their songs with driver/ssd.c (ssd.cpp). SSD plays DSE files on AX. A title's set contains the title's
// main program, the driver, and the wave banks and songs as FILE chunks. The driver reads them through the title's CNT
// library (docs/wsf.md, "SSD's driver (version 3)").

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ntdlib/disc/game.h"
#include "ntdlib/dse/sets.h"
#include "ntdlib/rvl/snd/ssd_setups.h"
#include "xsflib/rip/length.h"

#include "rip/profiles.h"
#include "wsf/format.h"

namespace wsf::rip
{

// The block of driver/ssd.c: what a .miniwsf patches, and the most that the block contains.
inline constexpr uint32_t kSsdSongAddress = DriverBlock::kAddress + 0x0c;
inline constexpr std::size_t kSsdPathSize = 32;  // a path's bytes, with its NUL
inline constexpr std::size_t kSsdStartWords = 4; // SSD's sequence parameters at a song's start
inline constexpr std::size_t kSsdMaxBanks = 4;
inline constexpr std::size_t kSsdMaxCalls = 8;

// SSD's sequence parameters at a song's start, as the title passes them to SSD's functions that set a song's
// parameters and start it (ntdlib::rvl::snd::SsdSetup::start).
using SsdStart = std::array<uint32_t, kSsdStartWords>;

// The title's SSD function that makes the calls of one kind in the title's setup (ntdlib::rvl::snd::SsdSetup::calls).
struct SsdCallFunction
{
    ntdlib::rvl::snd::SsdCallKind kind = ntdlib::rvl::snd::SsdCallKind::kClearMessages;
    uint32_t function = 0;
};

// A title's driver profile for driver/ssd.c: the addresses of the title's functions in its main program. The block of
// the driver contains them in this order, with the values that the title's setup gives SSD (ntdlib's
// rvl::snd::SsdSetupOf).
struct SsdProfile
{
    const ntdlib::rvl::snd::SsdSetup* setup = nullptr; // the title's values; the addresses belong to its main program
    uint32_t main = 0;                                 // patched to branch to the driver
    uint32_t content = 0;                              // the content of game files, for CNTInitHandle

    // The start-up: AIInit, AXInit or AXInitEx, AXFXSetHooks, OSAllocFromMEM1ArenaLo, OSSuspendThread and
    // AXRegisterCallback.
    uint32_t ai_init = 0, ax_init = 0, axfx_set_hooks = 0, alloc = 0, suspend_thread = 0, ax_register_callback = 0;

    // CNTInit, CNTInitHandle, CNTOpen, CNTRead and CNTGetLength.
    uint32_t cnt_init = 0, cnt_init_handle = 0, cnt_open = 0, cnt_read = 0, cnt_get_length = 0;

    // SSD's functions that clear its start-up settings and set its heap, its main thread and its voices, and SSD's
    // start-up. set_thread and set_voices are 0 for a title that doesn't call them.
    uint32_t clear_settings = 0, set_heap = 0, set_thread = 0, set_voices = 0, start_ssd = 0;

    // The functions of the setup's calls, a function for each kind of call, in the order of the title's calls.
    std::vector<SsdCallFunction> call_functions = {};

    // SSD's functions that add a wave bank, add a song, set a song's parameters (0 for a title that doesn't call it
    // before the start), start a song with the setup's mode, and tell whether a song plays.
    uint32_t add_bank = 0, add_song = 0, prepare_song = 0, start_song = 0, song_playing = 0;

    // The titles whose profiles derive from this one (DeriveSsdProfile), by their game IDs.
    std::vector<std::string> derive_for = {};

    // The signatures of the profile's functions: those of the fields from ai_init to song_playing that aren't 0, in
    // that order, then those of call_functions. Then the anchors': the title's functions that make the calls, whose
    // signatures keep the constants that the title passes (FunctionSignature::constants). A profile that others derive
    // from has kSsdAnchors anchors, in the order of SsdAnchor.
    std::vector<uint32_t> anchors = {};
    std::vector<FunctionSignature> signatures = {};

    // The setup of the profile that a derived profile comes from, or nothing.
    const ntdlib::rvl::snd::SsdSetup* derived_from = nullptr;
};

// The anchors of a profile that others derive from, in their order in SsdProfile::anchors.
enum SsdAnchor : std::size_t
{
    kSoundStartUp, // the title's sound start-up: SSD's start-up settings, SSD's start-up and the calls after it
    kSongStart,    // the title's start of a song: the sequence parameters' flags
    kSongPlay,     // adds the song to SSD and starts it, with the mode
    kSsdAnchors,
};

const std::vector<SsdProfile>& KnownSsdProfiles();

// The profile for a title's main program `dol`: the title's setup (ntdlib::rvl::snd::SsdSetupOf), with the profile made
// from that main program, or else one derived from a profile that lists the setup's game ID in `derive_for`. Returns
// nothing if the main program has no setup, or if neither profile exists.
std::optional<SsdProfile> FindSsdProfile(std::span<const uint8_t> dol);

// Finds `source`'s functions and anchors in `dol` by their signatures (FindFunctions), for the title of `setup`. main
// comes from the start-up code (FindMain). The anchors' signatures cover the constants that the title passes with li.
// Returns the profile, or nothing if `source` has no anchors in the order of SsdAnchor, or if a function or an anchor
// isn't there.
std::optional<SsdProfile> DeriveSsdProfile(const SsdProfile& source, std::span<const uint8_t> dol,
                                           const ntdlib::rvl::snd::SsdSetup& setup);

// The words of the profile's functions, in the order of SsdProfile::signatures without the anchors.
std::vector<uint32_t> SsdFunctions(const SsdProfile& profile);

// The bytes of driver/ssd.c's block from its song on: the path of the song's file in the set and its start. A .miniwsf
// loads them at kSsdSongAddress. Returns nothing for a path that the block can't contain.
std::optional<std::vector<uint8_t>> SsdSongPatch(const std::string& song, const SsdStart& start);

// The .miniwsf of a song: `lib_name` as its _lib, and the song's path and start (SsdSongPatch). Returns nothing for a
// path that the block can't contain.
std::optional<std::vector<uint8_t>> BuildSsdMini(const std::string& song, const SsdStart& start,
                                                 const std::string& lib_name, const Tags& tags);

// A title's DSE files (ntdlib::dse::FindGameFiles). `files` point into the title's files and into `storage`.
struct SsdFiles
{
    SsdFiles() = default;
    SsdFiles(const SsdFiles&) = delete;
    SsdFiles& operator=(const SsdFiles&) = delete;

    std::vector<std::vector<uint8_t>> storage = {};
    std::vector<ntdlib::dse::NamedFile> files = {};
};

// Reads the DSE files of `title` into `found`. Throws xsflib::FormatError as ntdlib::disc::ReadGameFile does.
void FindSsdFiles(const ntdlib::disc::GameFiles& title, SsdFiles& found);

// Whether `files` contain a big-endian song of the Wii (smdb): SSD plays the title's music.
bool HasSsdSongs(std::span<const ntdlib::dse::NamedFile> files);

// A song of a title. A file's path in a set is its file name: the title's files reach SSD's driver through one U8
// archive (docs/wsf.md, "SSD's driver (version 3)"), and the driver's block holds paths of 31 bytes at most.
struct SsdTitleSong
{
    uint32_t index = 0;                // the song's place among the title's songs, from 0
    std::string label = {};            // the name of the song's file without its extension
    std::string path = {};             // the song's path in a set
    ntdlib::dse::SequenceSet set = {}; // the song and the wave banks that SSD loads for it, among the title's files
};

// The songs of a title's DSE files `files`, in their order (ntdlib::dse::rip::SelectSequences), each with the wave
// banks that SSD loads for it (ntdlib::dse::FindSequenceSet). A song without its banks is left out. The songs after it
// keep their places.
std::vector<SsdTitleSong> SsdSongs(std::span<const ntdlib::dse::NamedFile> files);

// Builds the .wsflib of a title with SSD that plays the songs of `sets` among `files`: the title's main program with
// main patched to branch to the driver, the driver with `profile` and its setup, and the songs' banks, in the order of
// loading, then the songs, as FILE chunks. Every song must load the same banks: the driver's block names them. Returns
// nothing and sets `error` in these cases:
// - there's no song
// - the songs load other banks
// - two of the files have the same path in the set
// - the title's main program isn't a DOL
// - the driver's block can't contain the banks, their paths or the setup's calls
// - the profile has no function for a call of the setup
// - the setup moves SSD's thread or voices from SSD's defaults, and the profile has no setter of them
// - the library is larger than a player loads
std::optional<std::vector<uint8_t>> BuildSsdLibrary(const ntdlib::disc::GameFiles& title, const SsdProfile& profile,
                                                    std::span<const ntdlib::dse::NamedFile> files,
                                                    std::span<const ntdlib::dse::SequenceSet> sets, const Tags& tags,
                                                    std::string* error);

// The model's timing of the song of `set` among `files`, on SSD as `setup` gives it: ntdlib::dse::MeasureRevolutionSong
// with the setup's voices and song start (ntdlib::rvl::snd::SsdVoiceCount, SsdSongStart). The model decides whether the
// song loops, ends or never sounds, and gives a loop's pass. The player's output gives the first and the last sounds
// (HearSsdSong). Returns nothing when the model can't measure the song.
std::optional<xsflib::rip::Timing> MeasureSsdSong(std::span<const ntdlib::dse::NamedFile> files,
                                                  const ntdlib::dse::SequenceSet& set,
                                                  const ntdlib::rvl::snd::SsdSetup& setup,
                                                  xsflib::rip::Limit limit = xsflib::rip::Limit::kDefault);

} // namespace wsf::rip
