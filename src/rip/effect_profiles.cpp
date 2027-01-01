// SPDX-License-Identifier: MIT

// The effect profiles of the Wii games that WSF rips: the effects that each game's code puts on the aux buses for its
// sounds (ntdlib/rvl/snd/game_effects.h), and the functions that game mode's driver calls for them (see profiles.h).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ntdlib/dol.h"
#include "ntdlib/rsar/formats.h"
#include "ntdlib/rvl/axfx/axfx.h"
#include "ntdlib/rvl/snd/effect_setup.h"
#include "ntdlib/rvl/snd/game_effects.h"
#include "ntdlib/rvl/snd/game_setups.h"
#include "xsflib/sha1.h"

#include "rip/dol_search.h"
#include "rip/profiles.h"
#include "rip/rip.h"
#include "wsf/models.h"

namespace wsf::rip
{
namespace
{

// The main.dol files of the games with profiles (ntdlib/rvl/snd/game_setups.h). Each of the six games has a driver
// profile (see KnownProfiles) and an effect profile (see KnownEffectProfiles). The five channels and Pokémon Rumble
// have an effect profile and no driver profile. They rip in archive mode only.
using nw4r::kCityFolkSha1;
using nw4r::kForecastChannelSha1;
using nw4r::kMarioKartSha1;
using nw4r::kMiiChannelSha1;
using nw4r::kNewsChannelSha1;
using nw4r::kPhotoChannelSha1;
using nw4r::kPokemonRumbleSha1;
using nw4r::kSmoothMovesSha1;
using nw4r::kWiiMusicSha1;
using nw4r::kWiiPlaySha1;
using nw4r::kWiiShopChannelSha1;
using nw4r::kWiiSportsSha1;

// The addresses of `profile`'s functions, in the order of its signatures: AXRegisterCallback, AxManager's GetInstance,
// AppendEffect and ClearEffect, SeqSoundHandle's constructor and destructor and SeqSound::ReadVariable where the
// profile has them, then each class's functions.
std::vector<uint32_t*> EffectFunctions(EffectProfile& profile)
{
    std::vector<uint32_t*> functions = {&profile.ax_register_callback, &profile.ax_manager, &profile.append_effect,
                                        &profile.clear_effect};
    for (uint32_t* function : {&profile.seq_handle_ctor, &profile.seq_handle_dtor, &profile.read_variable})
    {
        if (*function != 0)
        {
            functions.push_back(function);
        }
    }

    for (EffectClass& effect_class : profile.classes)
    {
        functions.insert(functions.end(),
                         {&effect_class.ctor, &effect_class.mem_size, &effect_class.assign, &effect_class.set_param,
                          &effect_class.start_up, &effect_class.shutdown, &effect_class.update_buffer});
    }

    return functions;
}

const std::vector<EffectProfile>& KnownEffectProfiles()
{
    static const std::vector<EffectProfile> kProfiles = {
        {
            .dol_sha1 = kWiiSportsSha1,
            .game_id = "RSPE01",
            .axfx_build = axfx::Build::kDecember2006,
            .ax_register_callback = 0x80106260,
            .ax_manager = 0x800312e8,
            .append_effect = 0x80031d5c,
            .clear_effect = 0x80031f60,
            // SeqSound::WriteVariable (0x8003f9c8) passes the SeqPlayer at +0xd8 to SeqPlayer::SetLocalVariable
            // (0x8003e830). The local variables are at +0xf8 of the SeqPlayer.
            .seq_variables = 0xd8 + 0xf8,
            .classes =
                {
                    {nw4r::EffectType::kReverbHi, 0x8003a668, 0x8003a6f4, 0x8003a720, 0x8003a84c, 0x8003a730,
                     0x8003a7ec, 0x8003aa38},
                    {nw4r::EffectType::kChorus, 0x80039d88, 0x80039dfc, 0x80039e28, 0x80039f54, 0x80039e38, 0x80039ef4,
                     0x8003a0c0},
                },
            .anchors = {0x80104450},
            .signatures =
                {
                    {0x44, 0x9421fff0, 0xa0d7e48a180ad991},  {0x64, 0x9421fff0, 0xc6bcc4e1821f0a4e},
                    {0x204, 0x9421ffc0, 0x9d5cc845ad848986}, {0xc8, 0x9421ffe0, 0xe2ec3a9c84a610f3},
                    {0x8c, 0x9421ffd0, 0xcb31914fa11fed70},  {0x2c, 0x9421fff0, 0x03071cb3942a82a7},
                    {0xcc, 0x38630000, 0x894189134e969a59},  {0x1ec, 0x9421ffe0, 0xe49a28b6e723d392},
                    {0xbc, 0x9421ffe0, 0x27575a32c85c8399},  {0x60, 0x9421ffe0, 0x2e338e3485d8bc6b},
                    {0x44, 0x9421ffe0, 0xa0c96b3a5b882892},  {0x74, 0x9421ffe0, 0x4242d47254e35f43},
                    {0x2c, 0x9421fff0, 0x03071cb3942a82a7},  {0xcc, 0x38630000, 0x894189134e969a59},
                    {0x16c, 0x9421ffe0, 0x8cd480b7638c6104}, {0xbc, 0x9421ffe0, 0x27575a32c85c8399},
                    {0x60, 0x9421ffe0, 0x2e338e3485d8bc6b},  {0x44, 0x9421ffe0, 0xa0c96b3a5b882892},
                    {0x54, 0x9421fff0, 0x60936706004ec277},
                },
        },
        {
            .dol_sha1 = kWiiPlaySha1,
            .game_id = "RHAE01",
            .axfx_build = axfx::Build::kDecember2006,
            .ax_register_callback = 0x80105c48,
            .ax_manager = 0x800312e0,
            .append_effect = 0x80031d54,
            .clear_effect = 0x80031f58,
            .seq_tracks = 0xd8 + 0xb8, // SeqSound's SeqPlayer (0x8003fa84), and its tracks (0x8003e9e4)
            .track_volume = 0x8,       // SeqTrack::SetVolume (0x80040cb4)
            .classes =
                {
                    {nw4r::EffectType::kReverbHi, 0x8003a600, 0x8003a68c, 0x8003a6b8, 0x8003a7e4, 0x8003a6c8,
                     0x8003a784, 0x8003a9d0},
                    {nw4r::EffectType::kChorus, 0x80039d20, 0x80039d94, 0x80039dc0, 0x80039eec, 0x80039dd0, 0x80039e8c,
                     0x8003a058},
                    {nw4r::EffectType::kDelay, 0x8003a118, 0x8003a28c, 0x8003a2b8, 0x8003a3e4, 0x8003a2c8, 0x8003a384,
                     0x8003a540},
                },
            .anchors = {0x80103e38},
            .signatures =
                {
                    {0x44, 0x9421fff0, 0xa0d7e48a180ad991},  {0x64, 0x9421fff0, 0xc6bcc4e1821f0a4e},
                    {0x204, 0x9421ffc0, 0x9d5cc845ad848986}, {0xc8, 0x9421ffe0, 0xe2ec3a9c84a610f3},
                    {0x8c, 0x9421ffd0, 0xcb31914fa11fed70},  {0x2c, 0x9421fff0, 0x03071cb3942a82a7},
                    {0xcc, 0x38630000, 0x894189134e969a59},  {0x1ec, 0x9421ffe0, 0xe49a28b6e723d392},
                    {0xbc, 0x9421ffe0, 0x27575a32c85c8399},  {0x60, 0x9421ffe0, 0x2e338e3485d8bc6b},
                    {0x44, 0x9421ffe0, 0xa0c96b3a5b882892},  {0x74, 0x9421ffe0, 0x4242d47254e35f43},
                    {0x2c, 0x9421fff0, 0x03071cb3942a82a7},  {0xcc, 0x38630000, 0x894189134e969a59},
                    {0x16c, 0x9421ffe0, 0x8cd480b7638c6104}, {0xbc, 0x9421ffe0, 0x27575a32c85c8399},
                    {0x60, 0x9421ffe0, 0x2e338e3485d8bc6b},  {0x44, 0x9421ffe0, 0xa0c96b3a5b882892},
                    {0x174, 0x9421ffd0, 0xd3122aeba6f9ba41}, {0x2c, 0x9421fff0, 0x03071cb3942a82a7},
                    {0xcc, 0x38630000, 0x894189134e969a59},  {0x15c, 0x9421ffe0, 0x71e20de898e8cb90},
                    {0xbc, 0x9421ffe0, 0x27575a32c85c8399},  {0x60, 0x9421ffe0, 0x2e338e3485d8bc6b},
                    {0x44, 0x9421ffe0, 0xa0c96b3a5b882892},  {0x54, 0x9421fff0, 0x60936706004ec277},
                },
        },
        {
            .dol_sha1 = kSmoothMovesSha1,
            .game_id = "RODE01",
            .axfx_build = axfx::Build::kOctober2006,
            .ax_register_callback = 0x8002ff80,
            .ax_manager = 0x800d97e8,
            .append_effect = 0x800da878,
            .clear_effect = 0x800daa7c,
            .seq_handle_ctor = 0x800e6d68,
            .seq_handle_dtor = 0x800feef0,
            .read_variable = 0x800e6cbc,
            // SeqSound::ReadVariable (0x800e6cbc) passes the SeqPlayer at +0xd8 to 0x800e62ec. That reads the local
            // variables at +0xdc of the SeqPlayer. The game links no SeqSound::WriteVariable.
            .seq_variables = 0xd8 + 0xdc,
            .classes =
                {
                    {nw4r::EffectType::kReverbStd, 0x800e31d8, 0x800e325c, 0x800e3288, 0x800e33ac, 0x800e3298,
                     0x800e334c, 0x800e3538},
                    {nw4r::EffectType::kChorus, 0x800e2514, 0x800e2588, 0x800e25b4, 0x800e26d8, 0x800e25c4, 0x800e2678,
                     0x800e2820},
                    {nw4r::EffectType::kDelay, 0x800e28e0, 0x800e2a34, 0x800e2a60, 0x800e2b84, 0x800e2a70, 0x800e2b24,
                     0x800e2cbc},
                },
            // AXRegisterCallback and SeqSoundHandle's destructor match in several places. AXInit places the first. The
            // game's function that reads the music's variables (0x800fee28, which driver.c follows) places the second.
            .anchors = {0x8002e3f0, 0x800fee28},
            .signatures =
                {
                    {0x44, 0x9421fff0, 0xa0d7e48a180ad991},  {0x64, 0x9421fff0, 0xc6bcc4e1821f0a4e},
                    {0x204, 0x9421ffc0, 0x9d5cc845ad848986}, {0xc8, 0x9421ffe0, 0xe2ec3a9c84a610f3},
                    {0x108, 0x9421ffe0, 0x3ab8381b7a6d4019}, {0x54, 0x9421fff0, 0x8c27b2db545ed4aa},
                    {0x50, 0x9421fff0, 0xe4d13d3b9e57f7e0},  {0x84, 0x9421ffd0, 0xe7af0ca778fbb3b0},
                    {0x2c, 0x9421fff0, 0x03071cb3942a82a7},  {0xc4, 0x38630000, 0x68cbcd27cd639700},
                    {0x18c, 0x9421fff0, 0xc5bafced5b1e6603}, {0xb4, 0x9421ffe0, 0x9e48aa8c140d1b40},
                    {0x60, 0x9421fff0, 0x8995c55a93d3a9c2},  {0x44, 0x9421ffe0, 0xa0c96b3a5b882892},
                    {0x74, 0x9421ffe0, 0x4242d47254e35f43},  {0x2c, 0x9421fff0, 0x03071cb3942a82a7},
                    {0xc4, 0x38630000, 0x68cbcd27cd639700},  {0x148, 0x9421ffe0, 0x9fa6a8ea745a3664},
                    {0xb4, 0x9421ffe0, 0x9e48aa8c140d1b40},  {0x60, 0x9421fff0, 0x8995c55a93d3a9c2},
                    {0x44, 0x9421ffe0, 0xa0c96b3a5b882892},  {0x154, 0x9421ffe0, 0x875ce753b7fed176},
                    {0x2c, 0x9421fff0, 0x03071cb3942a82a7},  {0xc4, 0x38630000, 0x68cbcd27cd639700},
                    {0x138, 0x9421fff0, 0x3d63a8a733f6c736}, {0xb4, 0x9421ffe0, 0x9e48aa8c140d1b40},
                    {0x60, 0x9421fff0, 0x8995c55a93d3a9c2},  {0x44, 0x9421ffe0, 0xa0c96b3a5b882892},
                    {0x40, 0x9421fff0, 0x50ffca50e67c275d},  {0xc8, 0x9421ffe0, 0x535d001042662a33},
                },
        },
        {
            .dol_sha1 = kCityFolkSha1,
            .game_id = "RUUE01",
            .axfx_build = axfx::Build::kSeptember2008,
            .ax_register_callback = 0x80376748,
            .ax_manager = 0x8025914c,
            .append_effect = 0x80259b98,
            .clear_effect = 0x80259d9c,
            .sound_sends = 0xd0,
            .seq_tracks = 0x22c,
            .track_volume = 0x8,
            .classes =
                {
                    {nw4r::EffectType::kReverbHi2008, 0x80262d10, 0x80262de0, 0x80262e34, 0x80262fe8, 0x80262e44,
                     0x80262f6c, 0x8026333c},
                },
            .anchors = {0x80374924},
            .signatures =
                {
                    {0x44, 0x9421fff0, 0xa0d7e48a180ad991},
                    {0x64, 0x9421fff0, 0xc6bcc4e1821f0a4e},
                    {0x204, 0x9421ffc0, 0x9d5cc845ad848986},
                    {0x15c, 0x9421ffe0, 0x9befc0e47bab4e14},
                    {0xd0, 0x9421ffc0, 0x039354d5ccec9971},
                    {0x54, 0x9421fff0, 0xafb952a0e6c9afa7},
                    {0x138, 0x38630000, 0x97851330e118afe4},
                    {0x354, 0x9421ffe0, 0x17d7f12fd32b83d0},
                    {0x128, 0x9421ffe0, 0x6c652ee81a3bc9a4},
                    {0x7c, 0x9421ffe0, 0xd0bfd2100e516bd0},
                    {0xa0, 0x9421ffd0, 0xf04fd0562541f958},
                    {0x54, 0x9421fff0, 0x60936706004ec277},
                },
        },
        {
            .dol_sha1 = kMarioKartSha1,
            .game_id = "RMCE01",
            .axfx_build = axfx::Build::kSeptember2008,
            .ax_register_callback = 0x80126c04,
            .ax_manager = 0x80088750,
            .append_effect = 0x80089170,
            .clear_effect = 0x80089360,
            .seq_tracks = 0x100 + 0x114, // SeqSound's SeqPlayer (0x8009a990), and its tracks (0x800997e0)
            .track_volume = 0x8,         // SeqTrack::SetVolume (0x8009bdd0)
            // SeqSound::WriteVariable (0x8009a9b0) passes the SeqPlayer at +0x100 to SeqPlayer::SetLocalVariable
            // (0x80099760). The local variables are at +0x154 of the SeqPlayer.
            .seq_variables = 0x100 + 0x154,
            .classes =
                {
                    {nw4r::EffectType::kReverbStd2008, 0x80095080, 0x80095150, 0x800951b0, 0x80095380, 0x800951d0,
                     0x80095300, 0x800956a0},
                },
            .signatures =
                {
                    {0x44, 0x9421fff0, 0xa0d7e48a180ad991},
                    {0x64, 0x9421fff0, 0xc6bcc4e1821f0a4e},
                    {0x1f0, 0x9421ffc0, 0x727cd9d284365b23},
                    {0xc8, 0x9421ffe0, 0xe0fe1cc79461efd3},
                    {0xc4, 0x9421ffc0, 0xec0a766fee3b8b41},
                    {0x54, 0x9421fff0, 0xafb952a0e6c9afa7},
                    {0x148, 0x38630000, 0x934ca3d31fef2304},
                    {0x31c, 0x9421ffe0, 0xaa7c744d0175d5a2},
                    {0x128, 0x9421ffe0, 0xbd6df491c46977e4},
                    {0x7c, 0x9421ffe0, 0x40b3d5b5b84ab030},
                    {0xa0, 0x9421ffd0, 0x5854c13449161e78},
                },
        },
        {
            .dol_sha1 = kWiiMusicSha1,
            .game_id = "R64E01",
            .axfx_build = axfx::Build::kSeptember2008,
            .ax_register_callback = 0x800e8b48,
            .ax_manager = 0x800ac63c,
            .append_effect = 0x800ad130,
            .clear_effect = 0x800ad334,
            .sound_sends = 0xd0,         // BasicSound::SetFxSend (0x800b38e4) stores the send at +0xd0 + 4 × the bus
            .seq_tracks = 0x10c + 0x120, // SeqSound's SeqPlayer (0x800bd810), and its tracks (0x800bc658)
            .track_volume = 0x8,         // SeqTrack::SetVolume (0x800bed68)
            .classes =
                {
                    {nw4r::EffectType::kReverbStd2008, 0x800b7f24, 0x800b7fe8, 0x800b8014, 0x800b813c, 0x800b8024,
                     0x800b80d8, 0x800b83d4},
                    {nw4r::EffectType::kReverbHi2008, 0x800b71a8, 0x800b7278, 0x800b72a4, 0x800b73cc, 0x800b72b4,
                     0x800b7368, 0x800b7698},
                },
            .signatures =
                {
                    {0x44, 0x9421fff0, 0xa0d7e48a180ad991},
                    {0x64, 0x9421fff0, 0xc6bcc4e1821f0a4e},
                    {0x204, 0x9421ffc0, 0x9d5cc845ad848986},
                    {0x15c, 0x9421ffe0, 0x9befc0e47bab4e14},
                    {0xc4, 0x9421ffc0, 0xec0a766fee3b8b41},
                    {0x2c, 0x9421fff0, 0x03071cb3942a82a7},
                    {0xc4, 0x38630000, 0xe7f5b805ad388eb6},
                    {0x298, 0x9421ffe0, 0xa0ce37ffefa99ff6},
                    {0xb4, 0x9421ffe0, 0xe553350da1d254f6},
                    {0x64, 0x9421ffe0, 0x34b83493f8cebe5a},
                    {0x58, 0x9421ffe0, 0xb75671833a45eae1},
                    {0xd0, 0x9421ffc0, 0x039354d5ccec9971},
                    {0x2c, 0x9421fff0, 0x03071cb3942a82a7},
                    {0xc4, 0x38630000, 0xe7f5b805ad388eb6},
                    {0x2cc, 0x9421ffe0, 0x9324aaef50f3b9d2},
                    {0xb4, 0x9421ffe0, 0xe553350da1d254f6},
                    {0x64, 0x9421ffe0, 0x34b83493f8cebe5a},
                    {0x58, 0x9421ffe0, 0xb75671833a45eae1},
                },
        },
        // The channels. A title rips in archive mode only. The addresses for game mode's driver are those of the
        // channel's functions.
        {
            .dol_sha1 = kWiiShopChannelSha1,
            .axfx_build = axfx::Build::kSeptember2008,
            .ax_register_callback = 0x801ec8e0,
            .ax_manager = 0x801824e0,
            .append_effect = 0x80182f70,
            .clear_effect = 0x80183160,
            .classes =
                {
                    {nw4r::EffectType::kReverbHi2008, 0x8018d6b0, 0x8018d780, 0x8018d7b0, 0x8018d900, 0x8018d7d0,
                     0x8018d890, 0x8018dbd0},
                },
        },
        {
            .dol_sha1 = kMiiChannelSha1,
            .axfx_build = axfx::Build::kDecember2006,
            .ax_register_callback = 0x801a4dd8,
            .ax_manager = 0x800f0e60,
            .append_effect = 0x800f1e40,
            .clear_effect = 0x800f205c,
            .classes =
                {
                    {nw4r::EffectType::kReverbHi, 0x800f9ac0, 0x800f9b4c, 0x800f9b78, 0x800f9c9c, 0x800f9b88,
                     0x800f9c3c, 0x800f9e5c},
                },
        },
        {
            .dol_sha1 = kPhotoChannelSha1,
            .axfx_build = axfx::Build::kSeptember2008,
            .ax_register_callback = 0x8016e90c,
            .ax_manager = 0x801169c4,
            .append_effect = 0x801174b8,
            .clear_effect = 0x801176bc,
            .classes =
                {
                    {nw4r::EffectType::kReverbHi2008, 0x80120854, 0x80120924, 0x80120950, 0x80120a78, 0x80120960,
                     0x80120a14, 0x80120d44},
                },
        },
        {
            .dol_sha1 = kForecastChannelSha1,
            .axfx_build = axfx::Build::kDecember2006,
            .ax_register_callback = 0x8010d1cc,
            .ax_manager = 0x800b618c,
            .append_effect = 0x800b6a6c,
            .clear_effect = 0x800b6c70,
            .classes =
                {
                    {nw4r::EffectType::kReverbHi, 0x800bcaa4, 0x800bcb30, 0x800bcb5c, 0x800bcc6c, 0x800bcb6c,
                     0x800bcc18, 0x800bce48},
                },
        },
        {
            .dol_sha1 = kNewsChannelSha1,
            .axfx_build = axfx::Build::kDecember2006,
            .ax_register_callback = 0x80125d34,
            .ax_manager = 0x800cec58,
            .append_effect = 0x800cf538,
            .clear_effect = 0x800cf73c,
            .classes =
                {
                    {nw4r::EffectType::kReverbHi, 0x800d5570, 0x800d55fc, 0x800d5628, 0x800d5738, 0x800d5638,
                     0x800d56e4, 0x800d5914},
                },
        },
        // Pokémon Rumble rips in archive mode only. The addresses for game mode's driver are those of the game's
        // functions. The AXFX of February 2009 has the reverbs of September 2008.
        {
            .dol_sha1 = kPokemonRumbleSha1,
            .axfx_build = axfx::Build::kSeptember2008,
            .ax_register_callback = 0x802dc400,
            .ax_manager = 0x802720a0,
            .append_effect = 0x80272be0,
            .clear_effect = 0x80272dd0,
            .classes =
                {
                    {nw4r::EffectType::kReverbStd2008, 0x8027be70, 0x8027bf40, 0x8027bf70, 0x8027c0c0, 0x8027bf90,
                     0x8027c050, 0x8027c360},
                    {nw4r::EffectType::kChorus2009, 0x8027b5f0, 0x8027b680, 0x8027b6b0, 0x8027b800, 0x8027b6d0,
                     0x8027b790, 0x8027b9b0},
                    {nw4r::EffectType::kDelay2009, 0x8027ba10, 0x8027baa0, 0x8027bad0, 0x8027bc20, 0x8027baf0,
                     0x8027bbb0, 0x8027be10},
                },
        },
    };
    return kProfiles;
}

} // namespace

std::optional<EffectProfile> FindEffectProfile(std::span<const uint8_t> dol, const std::string& game_id)
{
    const std::string sha1 = xsflib::Sha1::Hex(xsflib::Sha1::Of(dol));
    for (const EffectProfile& profile : KnownEffectProfiles())
    {
        if (sha1 == profile.dol_sha1)
        {
            return profile;
        }
    }

    // Another release of a game with a profile.
    for (const EffectProfile& source : KnownEffectProfiles())
    {
        if (!SameGame(source.game_id, game_id))
        {
            continue;
        }

        std::optional<EffectProfile> derived = DeriveEffectProfile(source, dol);
        if (derived)
        {
            derived->dol_sha1 = sha1;
            derived->game_id = game_id;
            derived->source_dol_sha1 = source.dol_sha1;

            return derived;
        }
    }

    return std::nullopt;
}

std::optional<EffectProfile> DeriveEffectProfile(const EffectProfile& source, std::span<const uint8_t> dol_bytes)
{
    // The functions to find: the profile's, then its anchors.
    EffectProfile derived = source;
    std::vector<uint32_t*> functions = EffectFunctions(derived);
    for (uint32_t& anchor : derived.anchors)
    {
        functions.push_back(&anchor);
    }

    const std::optional<ntdlib::Dol> dol = ntdlib::Dol::Parse(dol_bytes);
    if (source.signatures.size() != functions.size() || !dol)
    {
        return std::nullopt;
    }

    std::vector<uint32_t> addresses;
    for (const uint32_t* function : functions)
    {
        addresses.push_back(*function);
    }

    const std::optional<std::vector<uint32_t>> found = FindFunctions(*dol, addresses, source.signatures);
    if (!found)
    {
        return std::nullopt;
    }

    for (std::size_t i = 0; i < functions.size(); i++)
    {
        *functions[i] = (*found)[i];
    }

    return derived;
}

nw4r::GameEffects EffectsOf(const EffectProfile& profile)
{
    const nw4r::GameEffects effects = nw4r::GameEffectsOf(profile.dol_sha1);
    if (effects != nullptr || profile.source_dol_sha1.empty())
    {
        return effects;
    }

    return nw4r::GameEffectsOf(profile.source_dol_sha1);
}

nw4r::ArchiveEffects FindEffects(const std::optional<EffectProfile>& profile, const std::string& archive_path,
                                 const ntdlib::rsar::SoundArchive& archive)
{
    return nw4r::EffectsOfArchive(profile ? EffectsOf(*profile) : nullptr, archive_path, archive);
}

} // namespace wsf::rip
