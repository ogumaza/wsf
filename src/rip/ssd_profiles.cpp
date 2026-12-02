// SPDX-License-Identifier: MIT

// The driver profiles of the titles with SSD (see ssd.h).

#include <cstdint>
#include <vector>

#include "ntdlib/rvl/snd/ssd_setups.h"

#include "rip/ssd.h"

namespace wsf::rip
{
namespace
{

using ntdlib::rvl::snd::SsdCallKind;

// The content of game files in each title: content 2, a U8 archive.
constexpr uint32_t kGameContent = 2;

} // namespace

const std::vector<SsdProfile>& KnownSsdProfiles()
{
    // Line Attack Heroes (WC8J). The sound manager's start-up (0x80107fa4) calls AIInit(NULL), AXInit and AXFXSetHooks
    // (0x80108050 to 0x80108064), then the SSD manager's start-up (0x801383f0). That sets SSD's heap, its main thread
    // and its voices, then calls SSD's start-up (0x80138544). The manager's set-up (0x80138584) makes the calls of the
    // setup. The game registers a song (0x80138b10), then sets its parameters (0x80139448) and starts it (0x801394d4)
    // with the setup's mode. ntdlib's setup gives the values.
    static const SsdProfile kLineAttackHeroes{
        .setup = ntdlib::rvl::snd::SsdSetupOf(ntdlib::rvl::snd::kLineAttackHeroesSha1),
        .main = 0x8000bec0,
        .content = kGameContent,
        .ai_init = 0x8002be50,
        .ax_init = 0x8002c2c0,
        .axfx_set_hooks = 0x80032b50,
        .alloc = 0x8000ecc0,
        .suspend_thread = 0x80017650,
        .ax_register_callback = 0x8002e1d0,
        .cnt_init = 0x800f5d20,
        .cnt_init_handle = 0x800f6700,
        .cnt_open = 0x800f67b0,
        .cnt_read = 0x800f6af0,
        .cnt_get_length = 0x800f6c10,
        .clear_settings = 0x8014516c,
        .set_heap = 0x801453cc,
        .set_thread = 0x80145414,
        .set_voices = 0x8014545c,
        .start_ssd = 0x801454c0,
        .call_functions = {{SsdCallKind::kClearMessages, 0x80145bc8},
                           {SsdCallKind::kEffectPool, 0x80148288},
                           {SsdCallKind::kGroupVolume, 0x80146258},
                           {SsdCallKind::kSoundEffect, 0x8014b548},
                           {SsdCallKind::kOutputMode, 0x801461b4}},
        .add_bank = 0x80146460,
        .add_song = 0x80146900,
        .prepare_song = 0x8014705c,
        .start_song = 0x80146c08,
        .song_playing = 0x80146b90,
    };

    // Pokémon Fushigi no Dungeon: Ikuzo! Arashi no Bōkendan (WPAJ). main calls AIInit(NULL) and AXInitEx (0x80007c44,
    // 0x80007c4c), then the sound's start-up (0x80052218). That sets SSD's heap and its voices (the function at
    // 0x80316f38, called at 0x80052264), and calls SSD's start-up (0x8005226c). The title leaves SSD's main thread at
    // its default. The start-up and the loader of the banks make the calls of the setup (0x80052270 to 0x8005246c).
    // The game's start of a song (0x80052be4) registers it and starts it with the setup's mode (0x80052de8,
    // 0x80052e70). ntdlib's setup gives the values. The Pokémon titles WPHJ and WPFJ derive their profiles from this
    // one. The signatures keep the constants that li loads: a derived title makes the same calls with the same voices,
    // flags and mode.
    static const SsdProfile kArashi{
        .setup = ntdlib::rvl::snd::SsdSetupOf(ntdlib::rvl::snd::kArashiSha1),
        .main = 0x80007c20,
        .content = kGameContent,
        .ai_init = 0x801d7880,
        .ax_init = 0x801d7d24,
        .axfx_set_hooks = 0x801de2a4,
        .alloc = 0x801bb644,
        .suspend_thread = 0x801c40d8,
        .ax_register_callback = 0x801d9a88,
        .cnt_init = 0x802bffb0,
        .cnt_init_handle = 0x802c05ec,
        .cnt_open = 0x802c0664,
        .cnt_read = 0x802c075c,
        .cnt_get_length = 0x802c0994,
        .clear_settings = 0x80316c98,
        .set_heap = 0x80316ef0,
        .set_voices = 0x80316f38,
        .start_ssd = 0x80316f9c,
        .call_functions = {{SsdCallKind::kOutputMode, 0x80317c74},
                           {SsdCallKind::kSoundEffect, 0x8031ba4c},
                           {SsdCallKind::kPauseMask, 0x803174cc},
                           {SsdCallKind::kClearMessages, 0x80317720}},
        .add_bank = 0x80317db0,
        .add_song = 0x803181a8,
        .start_song = 0x803184b0,
        .song_playing = 0x80318438,
        .derive_for = {"WPHJ", "WPFJ"},
        .anchors = {0x80052218, 0x80052be4, 0x80052de8},
        .signatures = {{0x180, 0x9421ffe0, 0x25fcee24901ac57a},      {0x60, 0x9421fff0, 0xa9064fbb7ccc626c},
                       {0xc, 0x906d0000, 0xc451fab2e0a8dd0b},        {0x34, 0x800d0000, 0xfad1a78efc06182b},
                       {0x194, 0x9421ffe0, 0x73fbba266a468bbe},      {0x44, 0x9421fff0, 0xa0d7e48a180ad991},
                       {0x44, 0x9421fff0, 0x78ab93f00895f278},       {0x78, 0x38000000, 0xa75d10ae06a7e84e},
                       {0xf8, 0x9421ffe0, 0x449d845b9994f07a},       {0x118, 0x9421ffe0, 0xbc1440874914af12},
                       {0x24, 0x88030000, 0x6be944243c5a15c9},       {0xc0, 0x9421fff0, 0x9732269577eeb027},
                       {0x48, 0x9421fff0, 0xfa8fea3b0e3c1e61},       {0x64, 0x9421fff0, 0xfc89d31ecd0ccd59},
                       {0x3d4, 0x9421ffe0, 0x427b900a16e26cb5},      {0x268, 0x9421ffe0, 0x06eff71a2990d4ca},
                       {0x1a0, 0x9421ffe0, 0x617b9afccf0225d8},      {0x25c, 0x9421ffe0, 0xd8f9aa3a87685bcb},
                       {0x78, 0x9421fff0, 0x763ef6ccc1388cdb},       {0x94, 0x9421fff0, 0x3d82e52eb20710fd},
                       {0xfc8, 0x9421ffe0, 0x6ce7de201a98d86e},      {0x10, 0x3c800000, 0x89e9fc904bda0a1f},
                       {0x18, 0x3c800000, 0xb575b7cefba7c0bf},       {0x270, 0x9421ff40, 0xf76c2aee2fd70f5e, true},
                       {0xc4, 0x9421ffc0, 0x8775081954c52dfe, true}, {0xa0, 0x9421ff70, 0xfb7d2ce81ea0523f, true}},
    };

    static const std::vector<SsdProfile> kProfiles = {kLineAttackHeroes, kArashi};

    return kProfiles;
}

} // namespace wsf::rip
