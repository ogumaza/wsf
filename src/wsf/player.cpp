// SPDX-License-Identifier: MIT

// WSF player core (see player.h).

#include "wsf/player.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "ntdlib/disc/header.h"
#include "ntdlib/flipper/game_source.h"
#include "ntdlib/ppc/cpu.h"
#include "xsflib/player/modes.h"
#include "xsflib/player/player.h"

#include "wii/system.h"
#include "wsf/archive_player.h"
#include "wsf/native_effects.h"

namespace wsf
{
namespace
{

// Emulated time run per step while producing output: 1 ms of CPU cycles.
constexpr uint64_t kStepCycles = wii::System::kCpuClock / 1000;

// Longest time allowed from boot until the driver reports that the sound plays.
constexpr uint64_t kBootTimeout = uint64_t{10} * wii::System::kCpuClock;

} // namespace

struct Player::SourceSnapshot : xsflib::player::ModeSnapshot<ArchivePlayer::Snapshot, wii::System::Snapshot>
{
    // Game mode's models of the effects, if they play.
    std::shared_ptr<const NativeEffects::Snapshot> native_effects;
};

Player::Player() = default;

Player::~Player() = default;

void Player::Unload()
{
    native_effects_.reset();
    system_.reset();
    disc_.reset();
    title_.reset();
    contents_.reset();
    archive_.reset();
}

bool Player::Playable() const
{
    return set_.descriptor || set_.archive;
}

uint32_t Player::DriverStatus() const
{
    if (archive_)
    {
        return archive_->Busy() ? xsflib::player::kDriverPlaying : xsflib::player::kDriverFinished;
    }

    if (!system_)
    {
        return xsflib::player::kDriverPlaying;
    }

    return ntdlib::flipper::DriverStatus(system_->Memory(), set_.descriptor ? set_.descriptor->status_address : 0);
}

std::vector<int16_t>& Player::Output()
{
    return archive_ ? archive_->Output() : system_output_;
}

uint64_t Player::NativeEffectFrames() const
{
    return native_effects_ ? native_effects_->Frames() : 0;
}

uint64_t Player::EmulatedCycles() const
{
    return system_->Cpu().Cycles();
}

bool Player::StartSource()
{
    // A restart releases the source of the last start first.
    Unload();
    if (set_.archive)
    {
        archive_ = std::make_unique<ArchivePlayer>();
        if (auto err = archive_->Start(set_))
        {
            return Fail(*err);
        }

        return true;
    }

    // A disc game's disc: the partition's header and the set's files. Or a title's contents: one U8 archive of the
    // set's files.
    const ProcessDescriptor& d = *set_.descriptor;
    if (d.IsTitle())
    {
        contents_ = ntdlib::flipper::ArchiveFromFiles(set_.files);
        title_ = std::make_unique<wii::Title>(wii::Title{d.title_id, contents_.get()});
        system_ = std::make_unique<wii::System>(*title_);
    }
    else
    {
        disc_ = ntdlib::flipper::DiscFromFiles(set_.files, kHeaderPath, ntdlib::disc::kWiiMagicOffset,
                                               ntdlib::disc::kWiiMagic, 4);
        system_ = std::make_unique<wii::System>(*disc_);
    }

    // The set's memory, then the boot.
    if (!ntdlib::flipper::LoadMemChunks(system_->Memory(), set_.memory))
    {
        return Fail("a MEM chunk lies outside the Wii's memory");
    }

    system_->Start(d.entry, d.ios_version);
    if (!interpret_effects_)
    {
        native_effects_ = NativeEffects::Attach(*system_);
    }

    system_output_.clear();
    system_->DspRegisters().on_audio = [this](std::span<const uint8_t, 32> block)
    {
        ntdlib::flipper::AppendAudioBlock(system_output_, block);
    };

    if (prepare_game_)
    {
        prepare_game_(*system_);
    }

    // Run until the driver reports that the sound plays. Discard the silence before that point.
    return RunUntilSoundPlays(kBootTimeout);
}

bool Player::RunStep()
{
    if (archive_)
    {
        if (!archive_->RunFrame())
        {
            return Fail("AX's microcode stopped responding");
        }

        return true;
    }

    // The CPU stops at each call to an effect's functions that WSF's models replace (see native_effects.h). After the
    // call, the step goes on.
    ntdlib::ppc::Cpu& cpu = system_->Cpu();
    const uint64_t end = cpu.Cycles() + kStepCycles;
    ntdlib::ppc::StopReason reason = ntdlib::ppc::StopReason::kBudget;
    do
    {
        reason = system_->Run(end - std::min(end, cpu.Cycles()));
    } while (reason == ntdlib::ppc::StopReason::kIllegal && native_effects_ && native_effects_->OnStop());

    if (const auto message = ntdlib::flipper::StopMessage(reason))
    {
        return Fail(*message);
    }

    return true;
}

bool Player::Finished() const
{
    return DriverStatus() == xsflib::player::kDriverFinished;
}

std::shared_ptr<const Player::SourceSnapshot> Player::SaveSource(const SourceSnapshot* previous)
{
    std::shared_ptr<const SourceSnapshot> saved = xsflib::player::SaveModes(archive_.get(), system_.get(), previous);
    if (saved && native_effects_)
    {
        auto with_effects = std::make_shared<SourceSnapshot>(*saved);
        with_effects->native_effects = native_effects_->Save();

        return with_effects;
    }

    return saved;
}

bool Player::CanRestore(const SourceSnapshot* source) const
{
    return xsflib::player::CanRestoreModes(archive_.get(), system_.get(), source);
}

void Player::RestoreSource(const SourceSnapshot& source)
{
    xsflib::player::RestoreModes(archive_.get(), system_.get(), source);
    if (native_effects_ && source.native_effects)
    {
        native_effects_->Restore(*source.native_effects);
    }
}

} // namespace wsf
