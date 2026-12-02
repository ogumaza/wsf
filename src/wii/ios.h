// SPDX-License-Identifier: MIT

// A high-level model of IOS, the kernel of the Wii's I/O processor. The game's IPC library reaches IOS through
// Hollywood's IPC registers (physical 0x0D000000, mirrored at 0x0D800000). The PPC writes a request's physical address
// to PPCMSG and sets X1 in PPCCTRL. IOS acknowledges with Y2 and carries out the request. It replies by putting the
// address in ARMMSG and setting Y1. The PPC clears Y1 and sets X2 when it has taken the reply. Y1 and Y2 interrupt the
// PPC when IY1 and IY2 allow it. The interrupt goes through bit 30 of the PPC's Hollywood interrupt flags (0x30, with
// its mask at 0x34).
//
// A request is 0x20 bytes: the command (1 open, 2 close, 3 read, 4 write, 5 seek, 6 ioctl, 7 ioctlv), the result, the
// file descriptor, and the command's arguments, with physical addresses. A reply sets the command to 8. It moves the
// original command to where the descriptor was.
//
// The devices are those that the OS and the sound code open: the state machine (/dev/stm), the NAND file system
// (/dev/fs and its files, with the console settings), the disc drive (/dev/di) and ES (/dev/es). Opening anything else
// fails as if it were missing. A disc game runs with its disc in the drive. A title for the NAND runs with the drive
// empty, and ES reads the title's contents.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ntdlib/dsp/memory.h"
#include "ntdlib/flipper/disc.h"
#include "ntdlib/flipper/file_disc.h"
#include "ntdlib/ppc/cpu.h"
#include "ntdlib/types.h"

namespace wsf::wii
{

// The disc that the drive reads: the game partition's data (ntdlib::flipper).
using Disc = ntdlib::flipper::Disc;

// The disc drive: the disc in it, or none for a title. A read of an empty drive fails.
struct Drive
{
    bool Read(uint64_t offset, void* out, std::size_t size) const
    {
        return disc != nullptr && disc->Read(offset, out, size);
    }

    Disc* disc = nullptr;
};

// A title for the Wii's NAND that runs in place of a disc game: its title ID, and its contents. ES opens the same U8
// archive for every content index. The archive must outlive the system.
struct Title
{
    uint64_t id = 0;
    const ntdlib::flipper::FileArchive* contents = nullptr;
};

// IOS's state apart from its open devices. A snapshot of the system copies it (see Ios::Save).
class IosState
{
protected:
    struct Request
    {
        ntdlib::PAddr address = 0;
        int32_t result = 0;
        uint64_t due = 0;
    };

    uint32_t ppc_message_ = 0;
    uint32_t ppc_control_ = 0;
    uint32_t arm_message_ = 0;
    uint32_t irq_flags_ = 0;
    uint32_t irq_mask_ = 0;

    // The acknowledgement waiting to be given, and the replies waiting to be sent, in order.
    uint64_t ack_due_ = UINT64_MAX;
    std::deque<Request> replies_;
    bool reply_out_ = false; // a reply the PPC hasn't released with X2

    // The NAND file system's files, by path.
    std::map<std::string, std::vector<uint8_t>> nand_files_;
};

class Ios : private IosState
{
public:
    // An open device that a descriptor names.
    class Device;

    // IOS's state, with a copy of each open device.
    struct Snapshot
    {
        IosState state;
        std::map<int32_t, std::shared_ptr<const Device>> descriptors;
    };

    // A disc game's IOS with its disc in `drive` and no `title`, or a title's with `drive` empty.
    Ios(ntdlib::dsp::WiiMemory& memory, Drive drive, const Title* title, ntdlib::ppc::Cpu& cpu);
    ~Ios();

    // A 32-bit register at `offset` from 0x0D000000.
    uint32_t Read(uint32_t offset) const;
    void Write(uint32_t offset, uint32_t value);

    // Whether the IPC interrupt is pending and enabled: the Hollywood line to the processor interface.
    bool InterruptPending() const;

    // The CPU cycle of the next acknowledgement or reply, and those due by `now`.
    uint64_t NextEvent() const;
    void Advance(uint64_t now);

    // IOS's state between runs of the CPU, and its restoration.
    Snapshot Save() const;
    void Restore(const Snapshot& snapshot);

private:
    class Stm;
    class FileSystem;
    class NandFile;
    class DiscDrive;
    class Es;

    // Carries out the request at `address`. Returns false for one that stays pending, such as an event hook.
    bool Execute(ntdlib::PAddr address, int32_t& result);

    // Whether a reply waits and may go out once it's due: the PPC has taken the last reply (X2) and cleared Y1.
    bool CanSendReply() const;

    int32_t Open(const std::string& path);

    void SetIrq();

    ntdlib::dsp::WiiMemory& memory_;
    Drive drive_;
    const Title* title_;
    ntdlib::ppc::Cpu& cpu_;
    std::map<int32_t, std::unique_ptr<Device>> descriptors_;
};

} // namespace wsf::wii
