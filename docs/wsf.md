# WSF: Wii Sound Format

Version 1. WSF stores sequenced music from Nintendo Wii games so that it can be played back as the game plays it. Every
WSF rip contains the game's DSP program: the microcode of AX, the SDK library that mixes the Wii's audio on the DSP, or
the DSP program of JAudio, the sound library of Nintendo's JSystem. Every player runs that program on an emulated DSP. A
rip uses one of two modes:

- **Game mode**, like 2SF for the DS. The rip contains the game's code. The player runs that code. Game mode is exact.
  It requires a driver profile for the game (see "Ripping").
- **Archive mode**, like NCSF. The rip contains one of the game's sound archives. The player plays it with a model of
  the sound player in the SDK: `nw4r::snd` of NintendoWare for Revolution, and the CPU side of the AX library. Archive
  mode works for any sound archive. See "Archive mode".

Wii games play sounds from NintendoWare sound archives (`.brsar`, RSAR): sequences, wave sounds and streams. WSF plays
sequences. Streams are recorded audio. Other tools already play them.

In game mode, a WSF player emulates the parts of a Wii that a game's code uses to play its sound:

- Broadway, the Wii's PowerPC 750CL CPU, with its floating-point and paired-single instructions;
- MEM1 and MEM2, and the hardware registers of Hollywood, the Wii's system chip, that the game's OS uses: the processor
  interface's interrupts, the DSP interface, the audio interface, the external interface (the clock and console
  settings), the serial interface, and the IPC registers to the I/O processor;
- a high-level model of IOS, the I/O processor's kernel, that handles the requests of the game's OS and sound code;
- the DSP at the instruction level to run the game's DSP program.

A rip boots the game's `main.dol` from its entry point. The OS initialises itself. The game's static constructors run.
The game's `main` is patched to branch to a small **driver** stored in the rip. The driver sets up the game's sound
library, loads the data of one sound from the emulated disc and plays it. It then calls the per-frame update of the
sound library forever. The player produces the output of the audio interface. For a game with an effect profile, the
driver also sets up the game's effects on the auxiliary buses (see "Effects"). For other games, a sound's sends to the
auxiliary buses are lost. AX loses them the same way when no effect is registered on a bus.

## Files

| Extension | Contents |
|---|---|
| `.wsflib` | Shared data for one sound archive, or for the sound files of a JAudio game. Game mode: the game's code and sound files, the driver and the disc header. Archive mode: the sound archive and AX's microcode. |
| `.miniwsf` | One sound, or sounds that play together: a small chunk that selects them, plus tags. It references a `.wsflib` with `_lib`. |

Both use the PSF container. There is no standalone `.wsf` file: Windows treats `.wsf` as a Windows Script Host script.

## PSF container

```
0x00  3 bytes  "PSF"
0x03  u8       version: 0x27 for WSF (see "Version byte" below)
0x04  u32      R: size of the reserved area
0x08  u32      N: size of the compressed program
0x0C  u32      CRC-32 of the compressed program
0x10  R bytes  reserved area (uncompressed)
      N bytes  program, zlib-compressed
      "[TAG]" followed by tags (optional)
```

All integers in the container, the chunk headers and the descriptors are little-endian. The CRC-32 is the one used by
zlib. Data that the Wii itself reads, such as the driver's parameter block, keeps the Wii's big-endian byte order.

### Version byte

WSF uses **0x27**. Known PSF version bytes are 0x01 (PSF1), 0x02 (PSF2), 0x11 (SSF), 0x12 (DSF), 0x13 (Sega Genesis),
0x21 (USF), 0x22 (GSF), 0x23 (SNSF), 0x24 (2SF), 0x25 (NCSF), 0x26 (3SF) and 0x41 (QSF). The high nibble 2 marks
Nintendo systems. 0x27 is the next free value after the one for the 3DS. The value is defined once, in
`src/wsf/format.h`.

## Program: chunks

The decompressed program is a sequence of chunks. Each chunk is an 8-byte header followed by its payload. The payload is
padded with zeros to a multiple of 4 bytes:

```
u32  type (four ASCII characters, stored as bytes in order)
u32  size of the payload in bytes (excluding padding)
...  payload
```

| Type | Payload | Meaning |
|---|---|---|
| `MEM ` | `u32 address`, then data | Load the data into the Wii's memory at `address`. The address is a cached address in the game's view of memory: 0x80000000-0x817FFFFF for MEM1 and 0x90000000-0x93FFFFFF for MEM2. |
| `FILE` | `u16 path length`, the UTF-8 path (no leading `/`, `/` separators), zeros to a multiple of 4, then the file data | A file on the game's disc (for example `Sound/sound.brsar`), or a file that the descriptor names. |
| `SND ` | one or more `u32 sound index` | Archive mode: the index of the sound to play in the sound archive's sound table. A list of several selects sounds that play together, in the order in which they start (see "Sounds that play together"). The last `SND ` chunk in loading order takes effect. |

Unknown chunk types are skipped. Chunks are applied in order. For the same address or path, later data replaces earlier
data. A player loads a decompressed program of at most 1 GiB.

### Loading order

As in other PSF formats, `_lib` is loaded recursively before the file that references it. Its path is relative to that
file. After the referencing file, `_lib2`, `_lib3` and so on are loaded in numeric order. Loading stops at the first
missing number. An empty `_lib` or `_libN` names no file. Chunks are applied in this loading order. A game-mode
`.miniwsf` usually contains one `MEM` chunk that patches the driver's parameter block. An archive-mode file contains one
`SND ` chunk.

## Reserved area: descriptors

The reserved area may contain a process descriptor (game mode) or an archive descriptor (archive mode). At least one
loaded file must have a descriptor. The last descriptor in loading order takes effect and determines the mode.

### Process descriptor (game mode)

```
0x00  u32  magic "WSFP"
0x04  u32  descriptor version (1 for a disc game, 2 for a title)
0x08  u32  entry point: main.dol's, or a title's main program's, a cached address
0x0C  u32  address of the driver's status word (0 if none)
0x10  u32  the IOS the game runs on, as its title's low word (21 for IOS21)
0x14  u32  flags: bit 0 = the DSP is required; versions 1 and 2 have no other flags
0x18  u64  version 2: the title ID (0x000100015750414A)
```

Version 1 boots a disc game. Version 2 boots a title for the Wii's NAND, such as a WiiWare game: the set's `FILE`
chunks make up the title's contents, not a disc (see "The emulated system"). A version 2 descriptor that ends before
its title ID isn't a descriptor. A player rejects process descriptors of another version, and flags other than 1
(only bit 0 set). Players of WSF 1.13.0 and older accept version 1 alone. They refuse a title's set with the message
"process descriptor version 2; this player supports version 1". Later players accept versions 1 and 2.

### Archive descriptor (archive mode)

```
0x00  u32  magic "WSFA"
0x04  u32  descriptor version (1, 2 for a set whose files select sounds that play together, or 3 for a rip with
           the Photo Channel 1.1's mood effect)
0x08  u32  flags: bit 0 = the DSP is required; version 1 has no other flags
0x0C  u32  output mode: 1 stereo (version 1 plays stereo only)
0x10  u32  the address the game loads AX's microcode from (a cached address)
0x14  u16  length of the sound archive's path, then the path (UTF-8)
      u16  length of the microcode's path, then the path (UTF-8)
      zeros to a multiple of 4
      u32  the game's build of nw4r::snd, by the date in its version banner as YYYYMMDD (20080308), or 0 if unknown
      u32  the number of effects (see "Effects"), then each effect:
             u8   bus: 0 A, 1 B, 2 C
             u8   type: 1 FxReverbHi of 2006 and 2007, 2 FxReverbHi of 2008, 3 FxChorus, 4 FxDelay,
                  5 WarioWare: Smooth Moves' standard reverb, 6 FxReverbStd of 2008,
                  7 the Photo Channel 1.1's mood effect (version 3), 8 FxChorus of 2009, 9 FxDelay of 2009
             u8   the number of words in the type's parameters (6, 11, 3, 3, 5, 10, 1, 5 and 5)
             u8   0
             u32  the number of presets, or 0 for an effect with one set of parameters
             u32  the number of sounds that the effect lists
             u32  the parameters: the words of one set, or of each preset in turn
             u32  the sounds that the effect lists, by their index in the archive's sound table
      u32  the number of sends that the game sets on sounds, then each send:
             u32  the sound, by its index in the archive's sound table
             u32  the bus, or 3 for the main mix (version 3)
             f32  the send
      u32  the number of sounds whose tracks the game sets (see "Tracks that the game silences"), then each sound:
             u32  the sound, by its index in the archive's sound table
             u32  the tracks that play, bit N for track N
```

A descriptor that ends after the paths has a build of 0. The model then plays the older build (see "Archive mode"). A
descriptor that ends after the build has no effects and no sends. One that ends after the sends plays every track of
every sound. These blocks are little-endian, like the rest of the descriptor. The parameters are the words of the
parameter structure of the effect class: floats as their bits, and the integer modes of the reverbs of 2008 as integers.
The one word of the mood effect is its mode, from 0 to 4, as an integer. "Effects" says which sounds get an effect: the
sounds that it lists pick its presets or, without presets, get the effect. A send to the main mix adds to the main send
of each of the sound's tracks. A track's main send is relative: 0 is the full send, and -1 takes the track out of the
main mix. A player skips an effect of a type that it doesn't support, and one whose number of words doesn't fit its type
or whose bus isn't A, B or C. It skips a send whose bus isn't A, B, C or the main mix. It skips a sound whose tracks
have a bit above bit 15 set. Players older than 1.4.0 ignore the effects and the sends. Players of 1.4.1 and older
ignore the tracks. Players of 1.8.2 and older skip types 8 and 9. They play Pokémon Rumble's music with its reverb
alone.

The paths identify `FILE` chunks containing the sound archive (`.brsar`) and AX's microcode: the 4,096 big-endian 16-bit
words that the game loads into the DSP's instruction memory. A player rejects archive descriptors with flags other than
1, or an output mode other than 1. Output modes 0 (mono) and 2 (surround) are reserved for a later version.

Version 2 of the archive descriptor has the layout of version 1. It marks a set in which a `.miniwsf` selects several
sounds that play together (see "Sounds that play together"). Players of WSF 1.5.0 and older accept version 1 only. They
refuse a set of version 2 with the message "archive descriptor version 2; this player supports version 1". They would
otherwise play the first sound of each list alone. Players of 1.6.0 and 1.7.0 accept versions 1 and 2, and reject any
other. With version 1, a player plays the first sound of a list alone. A set whose files each select one sound has
version 1.

Version 3 has the layout of version 2 and plays lists in the same way. Only a version 3 descriptor may contain the mood
effect or a send to the main mix. The `.miniwsf` of a rip with a mood contains such a descriptor (see "Effects"). As the
last descriptor in loading order, it replaces the descriptor of the library. The library keeps version 1 or 2, and the
other rips of the set then play in older players too. Players of 1.6.0 and 1.7.0 refuse a rip with a mood. Their message
is "archive descriptor version 3; this player supports versions 1 and 2". They would otherwise play the sound without
its mood. Later players accept versions 1 to 3, and reject any other.

## The emulated system (game mode)

A player provides:

- **The CPU.** Broadway at 729 MHz, one cycle per instruction. Its time base and decrementer count at a quarter of the
  243 MHz bus clock. The CPU starts at the descriptor's entry point with floating point enabled and address translation
  on. Block address translation registers map MEM1 cached at 0x80000000 and uncached at 0xC0000000. They map MEM2 cached
  at 0x90000000 and uncached at 0xD0000000.
- **Memory.** MEM1 (24 MiB at physical 0) and MEM2 (64 MiB at physical 0x10000000). Both are zero-filled and then loaded
  with the `MEM` chunks. Before the game starts, low memory contains what the loader of the system menu leaves: the
  first 32 bytes of the disc header at 0x80000000, the boot magic 0x0D15EA5E at 0x80000020, the memory sizes, the bus
  and CPU clocks (0x800000F8 and 0x800000FC), the disc's file system table near the top of MEM1 (its address at
  0x80000038), the OS arenas (in MEM1, ending at 0x81700000 below the driver, and in MEM2, from 0x90000800 to
  0x933E0000) and the IOS version at 0x80003140. Since WSF 1.4.0, 0x80003188 contains the IOS that the game's TMD
  requests, with the same version. The OSInit of a later SDK stops the game unless the two words match. Players before
  1.4.0 leave 0x80003188 at 0. They can't start the rips of New Play Control! Donkey Kong Jungle Beat.
- **A title's memory.** With a process descriptor of version 2, low memory contains what the SDK's NAND boot program
  leaves before it starts the title's main program. The boot program clears low memory first. It then writes the
  memory sizes, the console type 0x10000013 (0x10000011 plus the top 4 bits of the processor interface's register
  0x2C), the bus and CPU clocks, a copy of the parts of bi2.bin that the OS reads at 0x817FE000 (its address at
  0x800000F4, and the word 0x04000000 at 0x817FE02C), and the DVD device code 0x8002 at 0x800030E6. IOS's words follow:
  the sizes and arenas of MEM1 and MEM2 (MEM2's arena from 0x90000800 to 0x935E0000, the IPC buffer to 0x93600000 and
  IOS's heap to 0x93620000), the Hollywood version, the IOS version, the vendor of MEM2's chips (0xFF01 at 0x80003158)
  and 0xDEADBEEF in the unused words between them. Then come the boot program's marker (0x80 at 0x8000315C), the game
  ID (the title ID's last 4 bytes) at 0x80003180, the application type of a title (0x81 at 0x80003184) and the IOS
  that the title requests at 0x80003188. There's no disc header, boot magic or file system table. The OS arena's top
  and the end of MEM1 are 0x81700000, below the driver. The boot program leaves 0 and 0x81800000 there. The IOS
  versions have revision 0, like a disc game's. A player leaves out what the OS in the boot program leaves: the
  exception and interrupt handlers, threads, contexts and EXI probe times, the time of the boot and the debugger hook.
  The title's OS replaces them.
- **A title's driver area.** In a set with a process descriptor of version 2, the driver and its data may use MEM1
  from 0x81700000 up to 0x817FE000. The player owns 0x817FE000 to 0x81800000: it writes the copy of bi2.bin there,
  and its address at 0x800000F4, after it loads the `MEM` chunks.
- **The disc.** A game partition made of the set's files: `sys/boot.bin`, the partition's 0x440-byte header, then a file
  system table generated from the paths of the other `FILE` chunks, and their data. The game reads it through IOS's disc
  drive device.
- **A title's contents.** With a process descriptor of version 2, the drive is empty. The set's `FILE` chunks make up one
  U8 archive: a 0x20-byte header, a file system table generated from their paths, and their data, each file at a
  multiple of 32 bytes. The title reads its contents through ES. ES opens that archive for every content index.
- **Hollywood.** The processor interface's interrupt cause and mask registers drive the CPU's external interrupt. The
  DSP interface (physical 0x0C005000) has the mailboxes, the DSP control register, the ARAM DMA (to MEM2) and the audio
  interface's DMA. The DSP's documentation describes these. The DSP runs one slice behind the CPU. Every 12,600 CPU
  cycles, it runs the cycles of the previous slice, at one DSP cycle per 6 CPU cycles. A CPU read of the high half of a
  mailbox first lets the DSP run 12 cycles. The audio interface's sample counter counts at the streaming rate while
  playback is on. It starts a period after playback starts or the rate changes. The external interface has the clock
  (at 0) and default console settings in SRAM. Other registers keep what's written to them.
- **IOS.** Requests come through Hollywood's IPC registers. IOS acknowledges them after 1,000 CPU cycles and answers
  after 20,000. The devices: `/dev/stm/immediate` and `/dev/stm/eventhook` (the event hook never fires), `/dev/fs` and
  the NAND files, with `/shared2/sys/SYSCONF` containing stereo sound and default settings, `/dev/di` (the disc) and
  `/dev/es` (the game's title ID, and a title's contents: OpenContent, ReadContent, SeekContent and CloseContent, with
  the position of each open content). Other devices are missing. The disc is a single-layer disc. Its drive rejects two
  requests that a retail drive rejects and that the SDK's start-up code checks for: an unencrypted read past the disc's
  end ("logical block address out of range", 0x052100) and a ReportKey ("invalid command", 0x052000). RequestError then
  returns those errors.
- **Output.** The audio interface's DMA, 16-bit stereo at 32,000 Hz: 8 samples from main memory every 182,250 CPU
  cycles. The player reports them as they come.

A player may skip the iterations of a three-instruction loop that loads a word from memory, compares it and branches
back while it's unchanged. It may skip them up to the next interrupt check. Nothing else changes memory while the CPU
runs. The result is therefore the same.

## Archive mode

An archive-mode player runs a model of the sound library of the SDK on AX's microcode instead of the game's code:

- **The DSP** is the same as in game mode. It runs the microcode from the `FILE` chunk that the descriptor names. The
  model starts the microcode in the state that the DSP's boot ROM leaves it in. It exchanges AX's mails with the
  microcode each frame.
- **AX's CPU side**: 96 voices with AX's priorities, the copy of the parameter blocks of the voices to main memory each
  frame with AX's DSP-cycle budget, and AX's command lists. The model mixes in stereo. While an auxiliary bus has an
  effect, the command list has the microcode mix the bus, and the effect runs in each frame (see "Effects"). Without
  one, a sound's sends to the bus are lost. Game mode loses them the same way. A frame is 96 samples (3 ms at 32 kHz).
- **`nw4r::snd`**: the sequence player (sequence commands, tracks, variables, random numbers), bank lookup, envelopes,
  LFO, sweep, portamento, pitch and volume and pan curves, the voices and their priorities. The random number generator
  (x = x × 0x19660D + 0x3C6EF35F, from 0x12345678) steps once a frame, after the updates of the channels. The first
  frame of the sound comes before the first step of the generator. Game mode with WSF's driver behaves the same way.

The model (`rvl/ax` and `rvl/snd` in ntdlib) follows the builds of `nw4r::snd` (June 2007) and AX (December 2006) that
Wii Sports and Wii Play link. The archive descriptor records the game's build of `nw4r::snd`. For builds from March 2008
(Mario Kart Wii) on, the model follows that build where the builds differ:

- The commands 0xa3, 0xa4 and 0xa5 set a time for the command of 0xb0-0xdf that follows them. The time comes from the
  command, a random range or a variable, after the command's argument. The track's volume, pan and surround pan move to
  their new values over that many ticks.
- A note's envelope holds at its peak for (hold + 1)² / 4 milliseconds before it decays. The hold comes from the bank's
  region or from the track's command 0xb1. A track that command 0xb2 makes monophonic plays each note on the channel of
  the last note.
- A voice's envelope lands on its target when the step towards it is too small to take in a frame. The last frame of a
  released note shows this.
- A note whose region has a note-off type of 1 ignores the note-off at the end of its length. A note whose region has a
  key group (its alternate assign) releases the notes of its track in that group as it starts.
- The sweep of command 0xe3 is in 64ths of a semitone rather than 32nds. Command 0xe1 keeps the tempo within 0 to 1023.
  A tempo from a variable left at its default of -1 then stops the sequence.

Builds from June 2008 (Wii Music's build) on also differ in these ways:

- Command 0xb3 sets the track's velocity range. A note's velocity is scaled by the range over 127. The velocity can then
  exceed 127. Command 0xfb sets the track's attack, decay, sustain, release and hold back to the bank's values.
- Commands 0xb4 and 0xb5 set the type of a biquad filter on the track's notes and its value over 127. Types 1 to 5 are
  the library's presets: a low-pass, a high-pass and three band-passes. The model applies them. Any other type takes its
  coefficients from a function that the game registers. Archive mode plays such a type unfiltered.

Later builds differ again. The earliest builds seen with these changes are of November 20 2008 and September 24 2009.
The latest build seen without the first change is of September 19 2008. The builds between those dates haven't been
checked. The model takes them as the older kind.

- Builds from November 2008 on take the cutoff of the low-pass filter from a table. The Wii U's library does the same. A
  value below 0.169 maps to 80 Hz. Above that, each thirtieth of the value raises the cutoff by about a third of an
  octave. The highest step is 12800 Hz, from 0.869. A value of 0.9 or more maps to 16000 Hz and turns the filter off.
  Older builds compute the cutoff as 32000 × 2^(10 (v − 1)) Hz for a value v from 0 to 1.
- Builds from September 2009 on let a note's volume and its envelope go above full level. A volume LFO on a note at full
  level then swings above full level as well as below. AX's envelope stops at twice full level. Older builds cap the
  volume and the envelope at full level.
- Builds from September 2009 on also move a track's pitch bend (command 0xc4) over the time that the commands 0xa3, 0xa4
  and 0xa5 set.

The model also follows an older pair of builds: AX of October 2006 and the build of `nw4r::snd` that comes with it.
WarioWare: Smooth Moves links them. That build of `nw4r::snd` has no version banner. The archive descriptor contains a
build of 0 for it. The model recognises AX's build by the AX microcode in the set. That microcode reads parameter blocks
of 0x120 bytes. The later microcodes read 0x140 bytes. A build of `nw4r::snd` without a banner can also come with a
later AX. The Mii Channel links one with AX of August 2007. Whatever AX comes with it, the model plays every build of 0
as the older build of `nw4r::snd`. The build of AXFX follows the build of AX. Where the older builds differ from the
base builds:

- AX of October 2006 has 64 voices. Its parameter blocks are 0x120 bytes long, with a block for updates within a frame
  and no biquad filter. Its command list uses other command numbers. AX also counts other DSP cycles for each voice.
  The other differences below are in `nw4r::snd`.
- A sequence counts time in 416ths of a tick. Each frame, the player first takes out the whole ticks that it has
  counted. It adds the tempo next. Then it plays the ticks that it took out. The timebase plays no part. A tick lasts
  416 / tempo frames.
- Commands 0xc0, 0xd7 and 0xdc (pan, surround pan and starting pan) raise a value of 0 or 1 by one.
- The pan always follows the square root curve. Each channel of a stereo wave pans from its side, whatever the pan mode
  of the archive.
- A released note stops once its volume times its envelope reaches 0, whether or not a track owns it.
- Each frame, a voice's envelope starts at the volume that the last frame aimed for. It steps towards the new target by
  the difference over 96 samples. The step is rounded towards 0. The mix changes at once, with no ramp.

Other versions of the library may differ in other ways. Their archive-mode rips may then differ from what the game
plays. A game whose AX microcode rejects the command lists that the model makes can't be ripped in archive mode. When a
game has a driver profile, game mode is preferred.

Version 1 plays sequence sounds only. A sound's data comes from the groups in the archive. The ripper skips sounds whose
sequence or bank isn't in the archive. The output starts with the first frame after the sound starts. The sound has
finished when the sequence has ended and no voice is sounding. Some games start several sequences together as one
piece. A rip can play them together (see "Sounds that play together").

## Effects

Games put effects on AX's three auxiliary buses, A, B and C: reverbs, choruses and delays. The AXFX library of the SDK
contains the effects. `nw4r::snd` wraps each in an effect class: `FxReverbHi`, `FxReverbStd`, `FxChorus` and `FxDelay`.
`AxManager::AppendEffect` puts an effect on a bus. Each voice sends some of its sound to the buses. While a bus has an
effect, AX's command list has the microcode mix the bus into a ring of three frames in main memory. AX's interrupt then
runs the callback of the bus on the frame that the DSP mixed two frames before. The callback runs the effects of the bus
in turn. The microcode mixes the result back into the main mix two frames later. Each frame of a bus contains 96 samples
of the left, right and surround channels as 32-bit integers.

WSF plays the effects of the games that it has an effect profile for. A profile is for the `main.dol` whose SHA-1 it
names. Another release of the game may take it. The ripper then finds the functions of the profile in the `main.dol` of
that release by their signatures. Driver profiles work the same way (see "Game mode"). The European releases of the six
games in the table below take the profile of the USA release that way. So does the Japanese release of WarioWare: Smooth
Moves. The ripper writes the effects for each sound archive into the archive descriptor and into the driver's parameter
block. The rips of other games of NW4R SND play without effects. Before 1.4.0, all of them did. For a game without a
profile, `wsfrip` says once that its rips play without the game's reverb and other effects.

| Game | Bus A | Bus B | Bus C |
|---|---|---|---|
| Wii Sports (USA, revision 1) | a reverb: the menus' in the common archive, each sport's in its archive | tennis, baseball and bowling: a chorus | none |
| Wii Play (USA, revision 1) | a reverb | a chorus | a delay |
| WarioWare: Smooth Moves (USA) | a reverb that the music picks | a delay | a chorus |
| Animal Crossing: City Folk (USA) | a reverb, with the game's sends on some music | none | none |
| Mario Kart Wii (USA) | a reverb with the parameters of the sound's scene | none | none |
| Wii Music (USA) | a reverb, and another for Mii Maestro | none | none |
| Wii Shop Channel (World) | a reverb | none | none |
| Mii Channel (World) | a reverb, with the channel's sends on its sound effects | none | none |
| Photo Channel 1.1 (World) | none | the channel's mood effect, for the photos' music with a mood | a reverb |
| Forecast Channel (USA) | none | none | a reverb |
| News Channel (USA) | none | none | a reverb |
| Pokémon Rumble (WiiWare, USA) | a reverb that the music picks | most music: a delay | some music: a chorus |

The ripper takes the parameters of each effect from the game's code. A game sets its effects up when a scene starts,
long before its music plays. A rip sets them up with its sound instead: the effects start in the first AX frame after
the sound has started. The oscillator of a chorus then starts with the sound. The callback of a bus outputs silence for
its first two frames, and so does the callback in the game.

Some games change the effect of a bus from scene to scene. The profile then has an effect for each setting. Each effect
lists the sounds of the scenes that use it. An effect without presets is set up for the sounds that it lists. One that
lists no sounds is set up for every sound that no other effect without presets on its bus lists. An effect with presets
is set up for every sound. The sounds that it lists pick its presets. A sound whose scene isn't known gets the effect
that lists no sounds.

- **Wii Sports** puts the default reverb of `nw4r::snd` on bus A in its menus. Each sport sets bus A as its scene
  starts. Golf and boxing have reverbs of other times and levels. Tennis, baseball and bowling keep the default reverb
  and add the default chorus of `FxChorus` on bus B. The ripper sets the effects of each sport for the archive of that
  sport, and the effects of the menus for the common archive.
- **Wii Play** has the same effects in every scene.
- **WarioWare: Smooth Moves** sets its delay and chorus up once at boot. Its music picks the reverb on bus A. In each
  frame, the game reads the local variables 0 and 1 of the music, in that order. A value from 1 to 10 that differs from
  the last one sets that row of a table of 10 reverbs, clears bus A and appends the reverb again. A value of 0 clears
  bus A. Other values change nothing. In a rip, the variables of the music do the same in each AX frame. The music is
  what `wsfrip --bgm` takes. A sound effect plays with bus A empty: the state of the game before any music has picked a
  reverb. The reverb is the SDK's "standard" reverb of 2006. The music of the microgames picks nothing. In the game, it
  plays through the reverb of its stage. The profile sets variable 0 of such a piece to the value of the stage that
  plays it first (see "Variables that the game sets").
- **Animal Crossing: City Folk** has one reverb on bus A, with the parameters of the builds of `nw4r::snd` from 2008. As
  it starts a piece of music, the game sets the send of the sound to bus A: 0.25 for the outdoor and town music, and
  0.28 for K.K. Slider's songs. The descriptor lists those sends by sound. A rip sets the send as the sound starts.
- **Mario Kart Wii** has the standard reverb of 2008 on bus A. As each scene starts, the game sets the reverb from one
  set of parameters. A race on Mushroom Gorge or on the N64 courses Mario Raceway, Sherbet Land and DK's Jungle Parkway
  shortens the pre-delay and lowers the damping. The menus pick a setting by the music that their scene loads. The
  character selection and the globe of the online menus lower the output gain. The rankings have a shorter reverb. The
  sounds of each course get the reverb of the course. Each piece of menu music gets the reverb of its scene. Other
  sounds get the reverb as the game sets it up first. Only six of the 1,460 sequences in the archive send anything to
  bus A: four pieces of menu music and two sounds of N64 Sherbet Land. The scene of one of them, `SEQ_O_OPTION_CH`,
  isn't known.
- **Wii Music** has the standard reverb of 2008 on bus A in every scene but Mii Maestro. There, bus A has an
  `FxReverbHi` of 2008. The sounds of Mii Maestro (`RP_OCS_`) get that reverb. Some scenes put a reverb on bus B too. No
  sequence sends anything to bus B. In a jam session, the game sets the sends of the instruments to the buses by stage.
  A rip has no stage and plays the instruments without those sends. Pitch Perfect sends its phrases and the jingles of
  its pictures (`RP_KKM_SE_PHRASE_1_*` and `RP_KKM_SE_IMG_*`) to bus A at 0.2. Their scene sets that send, and the
  ripper sets the same send.
- **The Wii Shop Channel** puts an `FxReverbHi` of 2008 on bus A as its sound system starts. It sets no send on a
  sound. Its sequences set the sends to bus A. The channel takes the reverb away while it pauses its sounds. It sets
  the reverb up again as they resume. A rip plays the reverb throughout.
- **The Mii Channel** puts an `FxReverbHi` on bus A, with the parameters of the builds of `nw4r::snd` from 2006
  and 2007. As it starts a sound effect, the channel sets the send of the effect to bus A to 0.2. The descriptor lists
  those sends by sound. The music, `SEQ_TMP_BGM`, has no send.
- **The Photo Channel 1.1, the Forecast Channel and the News Channel** share a sound manager. As each channel starts,
  the sound manager puts `FxReverbHi` on bus C, with the same parameters in all three. The music sends to bus C from its
  sequences. The Photo Channel's build of 2008 reads five more words. Their defaults bound the pre-delay to 0.02 s. The
  sound manager also puts an effect that the channel defines on bus B. That effect starts off. Nothing sends to bus B.
  Only the Photo Channel turns it on. While a photo with a mood is shown, the photos' music (`BGM_MAIN` or
  `BGM_MAIN_KEIJI`) plays through it. The channel sets the mode of the effect by the mood. It sets the main send of the
  music to -1, its send to bus C to -1 and its send to bus B to 1. The music then plays through the mood effect alone.
  The ripper rips each of the two pieces as the channel starts it, without the mood effect. It then rips each piece once
  with each of the four moods. The title of such a rip ends in `mood 1` to `mood 4`. Its file name ends in `_mood_1` to
  `_mood_4`. Its `.miniwsf` contains a descriptor of version 3 (see "Archive descriptor"). The moods set these modes:
  - Mood 1, an echo: each sample adds 0.6 of the output of the effect from 180 ms before. A band-pass filter from 1 to
    14 kHz then runs on the sum.
  - Mood 2, an old radio: the two channels make one. A band-pass filter from 1 to 3.4 kHz runs on it. A random gain
    from 0.9 to 1 changes every 8 samples. The low 7 bits of each sample are cleared.
  - Mood 3, a vibrato: each sample reads the music from 5.3 to 6.7 ms before, along a sine with a period of 90 ms. 0.2
    of the output of the effect from 180 ms before is mixed with 0.8 of that.
  - Mood 4, an octave down: two grains, 96 ms apart, read the music at half speed. Each has a Hamming window 192 ms
    long. The output is 1.2 times their sum.
- **Pokémon Rumble** sets its effects up as each piece of music starts. The first user parameter of the sound of the
  piece picks one of nine presets. If the preset differs from the last one, the game clears the three buses at once and
  sets the preset up. Every preset puts the standard reverb of 2008 on bus A, with one of two settings. Presets 2 to 9
  add a delay on bus B, of 167 to 438 ms with a feedback of 0.4 to 0.8. Presets 4, 5, 6 and 9 add a chorus on bus C,
  with a feedback of 0.9. In the game's build of `nw4r::snd` (2009), `FxChorus` and `FxDelay` have five parameters each.
  The chorus gains a feedback and an output gain. The delay gains a longest delay and a low-pass filter. The two classes
  run the SDK's `AXFXChorusExp` and `AXFXDelayExp`. A sound effect plays through the effects of the music that plays
  with it. Its rip plays without effects: the state of the game before its first piece of music.

Archive mode plays WSF's models of the effects: `AXFXReverbHi` and its core `AXFXReverbHiExp` of 2006 and 2008, the
standard reverbs of October 2006 and of September 2008 (`AXFXReverbStdExp`), `AXFXChorus` with its core `AXFXChorusExp`,
`AXFXDelay`, Pokémon Rumble's `AXFXChorusExp` and `AXFXDelayExp` of February 2009, and the Photo Channel 1.1's mood
effect. Each model follows the game's code operation for operation, in single precision where the game uses it. The
models produce the same samples as the code of the games. Their tests run the functions of each game on an emulated
Broadway and compare thousands of frames. The ripper's length analysis plays the effects too. A sequence that ends plays
until the output of its effects falls silent.

Game mode sets the effects up with the game's code and runs them on the same models. The game's code for an effect takes
tens of thousands of instructions in each AX frame. The models take a small part of that time on the computer that plays
the rip. The driver block names the class of each effect, with its `StartUp`, `Shutdown` and `UpdateBuffer` (see
"Driver"). The player replaces the first instruction of each of those and of `SetParam` with an instruction that
Broadway doesn't have. When the CPU stops there, the player makes the same call on its model of the object. Then the
player does what the replaced instruction does and lets the game's code go on. In `UpdateBuffer`, the model processes
the frame of the bus in memory instead. The CPU returns to the caller at once. The call takes one cycle of emulated
time. The save state of a player contains the models.

Twilight Princess's sound library, JAudio2, puts no effects on AX's buses. JAudio2's DSP program mixes four FX lines
instead. Each line is a delay with a feedback filter. The game's audio set-up sets all four lines from the first
configuration in the start-up archive (`.baa`). Game mode runs that set-up and the game's DSP program. Game-mode rips of
Twilight Princess therefore have the game's echo. As a scene starts, the game sets lines 2 and 3 from the scene's
configuration. Those two lines belong to the surround mix. In stereo, the game's echo is the same in every scene. Link's
Crossbow Training sets up the lines in the same way. Game-mode rips of that game have its echo too.

## Tracks that the game silences

A game can play only some tracks of a sequence. As the sound starts, the game sets the volumes of the other tracks to 0
through the handle of the sound (`SeqSound::SetTrackVolume`). Those tracks still run and take voices. A sequence can
then contain several arrangements of a piece, and the game picks one. An effect profile can list the tracks that a game
plays of some sounds. The ripper writes them into the archive descriptor and into the driver's parameter block. In
archive mode, a sound plays those tracks unless its `wsf_tracks` tag sets others (see "Tags"). The game-mode driver sets
the volumes of the other tracks to 0 as it starts the sound. The length analysis plays the same tracks.

**Animal Crossing: City Folk** has such arrangements in its outdoor music (`BGM_OUTDOOR_00` to `23`), its town music
(`BGM_TOWN_EARLY`, `_DAY`, `_NIGHT` and `_MIDNIGHT`) and the music of its museum (`BGM_MUSEUM`). Each piece of outdoor
and town music contains three arrangements, one for each kind of weather. A rip plays the one for the game's first three
kinds of weather. The piece also rips once more in each other arrangement. The names of those rips end in `rain` and
`snow`. The town music also silences track 15 in every weather. The museum's music has seven arrangements. The room
picks one. A rip plays the one that the game picks by default as the music starts. The music also rips once more as
`arrangements 2 and 3` (the two play the same tracks), `arrangement 4`, `arrangement 5` and `arrangement 6`. No room
plays arrangement 7. With `--mode archive`, `--tracks` rips any arrangement of a piece.

**Wii Play** mutes tracks of seven pieces while they play. Pose Mii's music for play (`RP_BOM_BGM_PLAY`) plays only
its track 0.

Five minigames add or swap tracks as a game goes on. A rip of each piece plays the tracks that sound as the minigame
starts it. The piece also rips once more with each later set of tracks. The name of each rip contains the state of the
minigame:

- Table Tennis plays `RP_PNP_BGM_PLAY` for one player and `RP_PNP_BGM_PLAY_VS` for two. Each starts without tracks 7 to
  11 and 15. A rip plays the other tracks. The rally's arrangement, `rally`, plays tracks 0 to 3, 7 to 11, 14 and 15.
  One player hears it each time a rally's count reaches a multiple of 10. Two players hear it each time the ball goes
  into play. Three bars later, the game fades it back to the tracks of the start in under a second. In a match, once a
  player has 11 points, the rally's arrangement stays.
- Laser Hockey's `RP_HKY_BGM_ALL_PLAY` starts with tracks 1 to 5. `last 30 s` adds tracks 0, 12 and 14. They join
  once 30 seconds or less of the match are left. In a match that ends at 8 goals, tracks 0, 13 and 14 join once a
  player has 7 goals: `match point`. `last 30 s at match point` plays every track.
- Billiards' `RP_BIL_BGM_PLAY` starts with tracks 0, 1, 2, 5 and 7. `state 3` adds track 3. The game enters that state
  as the crowd boos. `state 4` plays every track. The game enters it as the crowd cheers. The game plays states 2 and 3
  at half the volume of the sound (-6 dB). The rips play at full volume.
- Find Mii's `RP_WLY_BGM_PLAY_GUSU` plays as the time runs out. It fades in at 20 seconds left with track 9 alone. A rip
  plays that track. Tracks then join every 2 seconds: `17 or 18 s left` adds track 0, `15 or 16 s left` track 1,
  `13 or 14 s left` track 2 and `11 or 12 s left` track 3. `7 to 10 s left` adds tracks 4 and 12. In the `last 6 s`,
  only tracks 0, 3 and 4 play as the music fades out. Track 11 never plays.
- Tanks' `RP_TNK_BGM_LOOP2` plays the tracks in a cell of a table. The strongest kind of enemy tank still in play picks
  the row, and the number of enemy tanks left, up to 4, the column. A rip plays the tracks of the first row: 0, 4
  and 10. `arrangement 2` to `arrangement 22` play the other sets of tracks of the table, in table order.

**Wii Music** plays the music of its main menu, `RP_MUSIC_MAINMENU_BACKTRACK`, with some of its 15 tracks. The state of
the menu picks them. Tracks 0 and 7 play in every state. The game starts the menu in state 0. States 0, 2 and 4 play
tracks 0 to 7. A rip plays those tracks. The music also rips once more with the tracks of each other state. The name of
each rip contains the states:

- `state 1`: tracks 0, 7 and 8 to 11.
- `state 3`: tracks 0, 6, 7 and 12 to 14.
- `states 5 to 7`: tracks 0 and 7.

The game sets the volumes of the tracks each frame. As the state changes, it fades them to the levels of the new state
over a second. In state 0, the menu's carousel plays tracks 1 to 6 at 0.74 or 0.51 of their volume (-2.6 or -5.8 dB), by
the stop that faces the front. State 2 plays them at 0.9. Each rip plays its tracks at full volume.

Wii Music's Pitch Perfect plays its beats, `RP_KKM_BEATS_LOOP`, with tracks 0, 1 and 3 at its lowest levels. Higher
levels add tracks 4, 5 and 6. Track 2 joins once the round's time reads 10 seconds or less. A rip plays the tracks of
the lowest levels. The beats also rip once more with the tracks of each other set of levels, with and without track 2:

- `levels 2 and 3`: tracks 0, 1, 3 and 4.
- `levels 4 to 6`: tracks 0, 1 and 3 to 5.
- `levels 7 to 9`: tracks 0, 1 and 3 to 6.
- `with track 2`, `levels 2 and 3 with track 2` and so on: the same sets with track 2.

In two of its modes, the game plays `RP_KKM_BEATS_LOOP_MAKE_SCORE` instead. That piece has five tracks. It rips once
more as `levels 2 to 9`, `with track 2` and `levels 2 to 9 with track 2`.

**The Mii Channel** silences tracks 9, 10 and 11 of its music, `SEQ_TMP_BGM`, as the music starts. The scenes then let
some of them play. A rip plays the tracks that the channel plays from boot: every track but 10 and 11. The music also
rips once more in each of four other states of the channel. The code of the channel names none of these scenes. The name
of each rip contains the number that the code assigns to the scene, or the label of the sound that the channel plays as
the state starts:

- `scene 4`: track 10 alone.
- `menu out`: tracks 9 and 11. The channel lets track 11 play as it plays `SEQ_DOOL_MENU_OUT`. With
  `SEQ_DOOL_INTO_MENU`, it silences track 11 again. The rip adds track 11 to the tracks from boot.
- `scenes 1 and 3`: none of the three.
- `plaza speed up`: the tracks from boot, at 1.0878 times the tempo. The channel sets that tempo as it plays
  `SEQ_PLAZA_SPEED_UP`. With `SEQ_PLAZA_SPEED_DOWN`, it sets the tempo back.

The channel changes its state while the music plays. Each rip plays one state from the start of the music. Its tags
record the tracks and the tempo of the state (see "Tags"). The channel also turns the music down to 0.4 of its volume in
a fifth state. No tag sets a volume. That state therefore has no rip.

The menus of **Mario Kart Wii** play two pieces with some of their tracks: `SEQ_O_SELECT`, the music of the menus, and
`SEQ_O_EARTH`, the music of the Wi-Fi menus. Each page of the menus has a state. As a page opens, the game fades the
tracks to those of the state of the page in 30 frames. As `SEQ_O_EARTH` starts, the section of the menus picks its
state. A rip plays state 0: track 0 of `SEQ_O_SELECT` alone, as the main menu plays it, and tracks 1, 2, 4 and 6 of
`SEQ_O_EARTH`, as the first of the Wi-Fi menus plays them. Each piece rips once more in each other state. The game names
none of the states. The name of each rip contains the number of the state:

- `SEQ_O_SELECT`, `state 1`: tracks 0, 1 and 3. `state 2`: tracks 0, 1 and 2. In both, the game plays track 0 at 0.93 of
  its volume. No tag sets a volume. The rips play the track at full volume.
- `SEQ_O_EARTH`, `state 1`: tracks 0, 1, 2, 4, 6, 8, 9 and 11. `state 2`: tracks 1, 2, 4, 5, 6, 8, 9, 11 and 13.
  `state 3`: every track.

Each rip plays one state from the start of the music. Two pages take a state that keeps the tracks and turns the music
down to 0.55 of its volume. No tag sets a volume. That state therefore has no rip.

**Twilight Princess** sets the volumes of some children of track 0 to 0 as it starts five pieces of music
(`Z2SeqMgr::bgmStart`). The game-mode driver does the same through the game's code (see "JAudio2's driver (version 2)").
Hyrule Field's day music contains two arrangements. One plays while Link walks: `Z2BGM_FIELD_LINK_DAY` mutes children 5
to 11. The other plays while he rides: `Z2BGM_FIELD_LINK_DAY_riding` mutes children 12 to 15. Both rips have the number
of the piece. `Z2BGM_HORSE_BATTLE` mutes children 11 to 13, `Z2BGM_TOAL_VILLEGE` 9 and 10, `Z2BGM_BOSS_SNOWWOMAN_1` 10
to 12 and `Z2BGM_VS_GANON_02` 10 to 13. The scenes, the fights and the other code that starts music set states for 17
more pieces (ntdlib's `kTwilightPrincessStates`). Some states play a child at a volume between 0 and 1, and some write a
status to port 9. A rip starts a piece in the state that the game starts it in, such as Castle Town's music in its first
room. Each other state rips separately, named after the piece and the state, for example `Z2BGM_TOAL_VILLEGE_status1`,
with the number of the piece.

## Variables that the game sets

A sequence can read variables that the game writes through the handle of the sound (`SeqSound::WriteVariable`). Some
sequences play nothing until the game sets a variable. An effect profile can list the values that a game sets for some
variables of a sound. The game-mode driver writes them into the player of the sound as it starts the sound. The ripper
writes the offset of the local variables in the player of a sound into the driver's parameter block, and the values of a
sound into its `.miniwsf`. The driver writes local variables (0 to 15) only. In archive mode, the ripper writes the
values into the `wsf_var` tag of the sound (see "Tags"). `--var` sets others, and a variable that it leaves out keeps
the value from the profile. The archive descriptor contains no variables. The length analysis plays the same values.

The golf of **Wii Sports** plays its wind, `SE_LV_Wind`, only while the hole has wind. In every frame, the game writes
the speed of the wind to variable 0 of the sound, and the direction of the wind from the camera, 0 to 7, to variable 1.
At a speed of 0, the sequence plays nothing. The courses draw the speed of each hole from 0 to 15. A rip plays a speed
of 8 and direction 0. With `--mode archive`, `--var 0=N` and `--var 1=N` rip another speed or direction.

In **WarioWare: Smooth Moves**, bus A keeps the reverb of the last piece of music that set its variable 0 (see
"Effects"). The opening of each stage and the music between its microgames pick a row of the table of reverbs, or clear
the bus. The music of the microgames and the songs of Dribble and Spitz pick nothing. Each of these pieces plays through
the reverb of its stage. A rip plays the stage that plays the piece first in the story: the stage of the microgame's
character. The stages of Wario, Mona, Kat and Ana, Dribble and Spitz and Orbulon pick row 1. The profile sets variable 0
of their pieces to 1. Ashley's stage picks row 4, and her pieces get 4. The stages of Young Cricket, Penny, 9-Volt, Tiny
Wario and Dr. Crygor clear the bus. Their pieces get no value and rip without the reverb. Only pieces that send to bus A
get a value. Later stages play some microgames again, with another reverb or none. Mix, Thrilling, Hard, Surprise and
the multiplayer modes play microgames from every stage. The rips play none of these other states. With `--mode archive`,
`--var 0=N` rips a piece with row N, and `--var 0=0` without the reverb.

**Mario Kart Wii** writes variable 0 of seven sound effects with a value for each play. A rip plays the value of the
first play of the effect in the game, from the start of the first race of a Grand Prix with controller 1.
`SE_CN_RBW_RING`, Rainbow Road's ring, gets 0, the value of the first ring. `SE_CN_RBW_STAR_RING` gets 0, its count at
the first ring. `SE_RC_RANK_UP` gets 1, for 11th place, the first rank up from 12th on the grid. `SE_RC_RANK_DOWN` gets
0, for 12th place. `SE_UI_BTN_OK` and `SE_UI_CTRL_ON` get 0, the channel of controller 1. Six of them transpose by the
variable. `SE_CC_MSR_GATE_PASS` keeps -1. The game sets it to the number of gates on the course minus the number of the
gate. The file of the course contains both. At -1 it plays the three tracks of the gate without the transposition of the
count.

## Sounds that play together

A game can play a piece of music as several sequences that it starts together. **Mega Man 9** plays each piece of its
music as four sequences, one for each channel of the NES's sound chip: the two pulse channels, the triangle and the
noise. The table of its 33 pieces (0x802805c0) lists the four sounds of each piece in that order. The function at
0x800d5564 starts the four in that order, with one call for each. The four start in the same sound frame. While a sound
effect uses one of the NES channels, the game sets the sequence of the music for that channel to a volume of 0
(0x800d4ca8). A rip plays the music without sound effects.

**The Forecast Channel and the News Channel** play a piece as a base sequence and a layer. Each sequence has a player of
its own. Every frame, a fader sets the volume of each sequence. Each view of the channel sets a target of 0 or 1 for
each sequence. The base and the layer have one tempo.

- The News Channel (USA, version 7) starts `NEW_BGM_NEWS` and `NEW_BGM_READ` together for its news, in that order
  (0x80030720). The fader takes both to 1 in 60 frames. The archive sets a volume of 0 for `NEW_BGM_READ`. The news
  therefore sounds as `NEW_BGM_NEWS` alone. The globe takes `NEW_BGM_READ` to 0 and `NEW_BGM_CIKYU` to 1 (0x80030650).
  The globe starts `NEW_BGM_CIKYU` afresh as it opens. `NEW_BGM_NEWS` goes on from where it was. The fader is at
  0x8002fb34. The pieces of the slide show play alone.
- The Forecast Channel (USA, version 7) starts its base and its layer together, in that order (0x8000f4b8). By day
  they're `WTR_BGM_MORNING_YOHOU` and `WTR_BGM_MORNING_CIKYU`. At night they're `WTR_BGM_NIGHT_YOHOU` and
  `WTR_BGM_NIGHT_CIKYU`. The globe takes both to 1. The forecasts take the layer to 0 (0x8000ee34). The layer then
  plays on in silence. The two stay in step. The fader is at 0x8000dec4. The other pieces play alone.

A rip of a state plays the volumes of the state from its first frame. The base and the layer start together. The fades
from one view to another have no rip. Each base rips alone, and once more with the layer of the globe. The title of that
rip ends in `globe`.

In archive mode, a `.miniwsf` for such a piece lists its sounds in its `SND ` chunk, in the order in which the game
starts them. The archive descriptor of the set has version 2 (see "Archive descriptor"). A player then plays the sounds
together:

- Every listed sound starts before the first AX frame, in list order. Each sound has a sequence player of its own. In
  each frame, the players run in the order in which they started.
- The effects that the archive descriptor sets for the first sound go on the buses (see "Effects"). Where the variables
  of a sound pick the presets of an effect, the variables of the first sound pick them. Each sound gets the sends that
  the descriptor sets for it.
- Each sound plays the tracks that the descriptor lists for it, unless the `wsf_tracks` tag sets others. `wsf_tracks`,
  `wsf_tempo` and `wsf_var` apply to every sound of the list (see "Tags").
- The sounds have finished when every sequence has ended and no voice is sounding.
- A list contains at most 16 sounds. A player refuses a longer one.

The ripper finds such pieces by their labels (see "Archive mode" under "Ripping"). The labels work without a profile
of a game's code: for the game's other releases and for a loose archive.

## Jungle Beat's states of music

New Play Control! Donkey Kong Jungle Beat changes the tracks of its music during play (see "Donkey Kong Jungle Beat's
driver"). A rip starts each piece as the game starts it. It also contains the later states of 44 pieces, 102 variants in
all. Each variant follows its piece and has the number of the piece. Its label is the label of the piece, "_" and the
name of the state, for example `JA_BGM_MAIN_01_combo1`. The states:

- `combo1` and `combo2`: the layers of a combo. Once the count of the combo reaches the first or second count of the
  stage, the BGM player plays more tracks. Most stages use the counts 10 and 45. The third count plays the tracks of
  the second and gets no variant.
- `helibird`: the tracks that a Helibird adds while it carries DK, in three pieces. `helibird_combo1` and
  `helibird_combo2` add the layers of a combo too.
- `below_75`, `change`, `round2` and `round2_below_30`: the fights against the four Kongs. The boss's face sets these
  states once the boss has 75 % of its health or less, while the boss changes between the rounds, in the second round,
  and once the boss has 30 % or less there.
- `hit`, `change`, `round2` and `round2_hit`: the two-round fights against GoroPig, ElephantCannon and SlumpBird. The
  boss's code sets these states while DK hits or holds the boss in the first round, while the boss changes between the
  rounds, in the second round, and while DK hits or holds the boss there.
- `hold`, `below_60`, `below_60_hold`, `below_30` and `below_30_hold`: the final fight. The boss's health picks the
  state. `hold` plays while DK holds on to the boss.
- `underwater`: TropicalCoast's music while DK is below a depth of 12,000.
- `fall`: JA_BGM_MAIN_22 while DK falls from the Helibird into the final fight.
- `state1` and `state2`: the other states of the second table of the BGM player. VsFinalKong's frame sets state 2 of
  JA_BGM_MAIN_22 by DK's place. EndingCeremony's frame sets state 2 of JA_BGM_ENDING_CELEMONY by DK's place. The bind's
  music, JA_BGM_BIND_01, gets state 1. The Wii release adds a row for JA_BGM_COURSE_SELECT. The code of the menus sets
  its state 1. That state turns two of its tracks off.

The pieces with variants play in these stages, by the names in the game's stage table:

| Piece | Stages |
| --- | --- |
| JA_BGM_MAIN_01 | MorningField |
| JA_BGM_MAIN_02 | SteepValley |
| JA_BGM_MAIN_03 | DeepJungle |
| JA_BGM_MAIN_04 | BigGodTree |
| JA_BGM_MAIN_05 | TropicalCoast |
| JA_BGM_MAIN_06 | SkyGarden01, TheNestOfHeliBird |
| JA_BGM_MAIN_07 | GoUpTheWaterFall |
| JA_BGM_MAIN_08 | EscapeFromRelic |
| JA_BGM_MAIN_09 | KikkiFestival |
| JA_BGM_MAIN_10 | FactoryRelic, UnderGroundMaze |
| JA_BGM_MAIN_11 | DesertRelic |
| JA_BGM_MAIN_12 | IceCave, IceTunnel |
| JA_BGM_MAIN_13 | InfernalZoo |
| JA_BGM_MAIN_15 | CloudHeaven |
| JA_BGM_MAIN_16 | AboveTheClouds |
| JA_BGM_MAIN_17 | ClockTower |
| JA_BGM_MAIN_18 | FairyWood |
| JA_BGM_MAIN_19 | RoadToCastle |
| JA_BGM_MAIN_20 | InTheCastle |
| JA_BGM_MAIN_21 | DemonFireMarsh |
| JA_BGM_MAIN_22 | VsFinalKong, VsFinalKong2 |
| JA_BGM_UG_01 | LavaValley |
| JA_BGM_VOLCANO | VolcanoBottom |
| JA_BGM_BIRDRACE_01 and _02 | BirdLand, GreatestRace (_02 from the race's start) |
| JA_BGM_SEARACE_01 and _02 | SwimRace (_02 from the race's start) |
| JA_BGM_NINRACE_01 and _02 | RelicOfJungle (_02 from the race's start) |
| JA_BGM_MATSURI_A and _B | DreadKong01 (_B from the boxing's start) |
| JA_BGM_BOSS_KONFU_A and _B | VsKonfu (_B from the boxing's start) |
| JA_BGM_BOSS_MIYAMOTO_A and _B | VsMiyamoto (_B from the boxing's start) |
| JA_BGM_BOSS_AKEBONO_A and _B | VsAkebono (_B from the boxing's start) |
| JA_BGM_BOSS_GOROPY_B | VsGoroPig1 to 4 |
| JA_BGM_BOSS_IUZOU_B | VsElephantCannon1 to 4 |
| JA_BGM_BOSS_BIRD_B | VsSlumpBird1 to 4 |
| JA_BGM_BOSS_FINAL | VsFinalKong, VsFinalKong2 (from the fight's start) |
| JA_BGM_ENDING_CELEMONY | EndingCeremony |
| JA_BGM_BIND_01 | the bind |
| JA_BGM_COURSE_SELECT | the map |

A variant plays its state from the start of the piece. In the game, a state comes partway through the piece, with a fade
of 5 to 180 frames. The rips leave out the change from one state to the next. The profile lists the variants
(`JAudioProfile::layer_states`). Bits 16 to 21 of a variant's sound ID contain its states.

Some objects of a stage also play a chord effect beside the stage's music while they're near DK (see "Chord effects"): a
sleeping enemy, an angry one, an enemy that waits for DK's attack, the attack chance of a stunned enemy, the coconut
pigs' battle, an armadillo's rush and others. These effects repeat their steps until the object stops them. Some of them
replace a part of the music. A rip also contains each pair of a piece and such an effect that a stage plays: 135
variants of 27 pieces. The label of a variant is the label of the piece, "_" and the name of the effect without
`JA_SE_IST_`, in lower case, for example `JA_BGM_MAIN_01_enemy_sleeping`. The variants follow the states of the piece
and have its number. The effects:

- `enemy_sleeping` (record 134): PigPoppoSleep and KobuPakkun.
- `enemy_angry` (135): Garigari, KobuPakkunAngry, NoFin, NoMouth, PigPoppoFire, PigPoppoKiba, RollingFrog and BigBee.
- `dk_wait_attack` (136): most enemies while they wait for DK's attack.
- `dk_has_wait` (138) and `dk_has_weight_damage` (143): MiniIga and its fire and ice kinds.
- `enemy_wait_pig` (140) and `enemy_blow_wind` (141): PigPoppo, and BigBee and PigPoppoFire for the second.
- `attack_chance` (157 and 158 together): a stunned enemy, a pig that faints, and a CocoNut that DK hits in a GoroPig
  fight.
- `enemy_battle` (159): BigBee, NeedlePoppo and CocoPig.
- `garigari_rush` (34), `garigari_spin` (37) and `garigari_ball_roll` (44): Garigari.
- `only_head_move` (46), `bubble_flower_rotate` (47) and `lect_kikki_run` (132): OnlyHead, BubbleFlower and
  LectureKikki.

The names are those of the objects in the stages' files. Most objects request their record once a frame through
0x8027c0b0 (record, object), from 0x802615f0 and the helpers at 0x80261660 to 0x802616a0. 0x8027c0b0 starts the record
through `startChordSe` (0x80273870) while its effect doesn't play (0x80273f40), and keeps the effect playing otherwise.
The coconut pigs' battle and the attack chance start once instead, through the audio system's list of shared effects
(0x8027c1a0). For a variant, the driver writes the number of the stage to the number and row of the stage object. Like
the stage, it then starts the music of the row through `start_stage_music`. Each frame it then requests the records
through 0x8027c0b0, or starts the records that start once through 0x8027c050 while they don't play. A variant's mini
file can change the music that `start_stage_music` starts (see below). The tracks of the music play as the stage starts
them. The first state of JA_BGM_OP_CEMEMONY turns every track off. The rip of that layer writes the second state of the
piece over its first in main memory. The start of the stage then plays the tracks of the piece in the same way as the
rip of the piece alone. The length analysis leaves out the tracks of the effects: a track belongs to an effect if its
root track belongs to a JAISe. Each variant has the length of the music.

Two stages name `JA_BGM_MAIN_22` in their row: VsFinalKong (0x56) and VsFinalKong2 (0x58). For them, `start_stage_music`
in the Wii release reads the course that DK plays from the system object of the game (the pointer at 0x805012d8, with
the course record at +0x24). In Survival Mode, the course of world 5 and kingdom 3, the stage starts `JA_BGM_BOSS_FINAL`
in place of the music of the row (0x80277590, through 0x80265190 and 0x8027bb90). The GameCube release has no Survival
Mode, and its `start_stage_music` (0x8025049c) has no such test. The game's `main` creates the system object
(0x80226e90), and the driver doesn't. For a variant, the driver therefore creates a stand-in system object. The
constructor of the game sets up its course record (0x80230410). That record names the first course. The game's table of
courses (0x803aa4c0) puts VsFinalKong in world 5, kingdom 1 and VsFinalKong2 in kingdom 2. With the stand-in, the stages
therefore play the music of their row.

Survival Mode plays five stages in turn: DreadKong01, VsKonfu, VsMiyamoto, VsAkebono and VsFinalKong2 (0x801dc270 starts
the mode, and 0x8025fac0 picks the next stage). Of these, only VsFinalKong2 places objects that play chord effects:
PigPoppoKiba (`enemy_angry`) and NinKnifeMonkey (`dk_wait_attack`). Over `JA_BGM_BOSS_FINAL`, they make the variants
`JA_BGM_BOSS_FINAL_enemy_angry` and `JA_BGM_BOSS_FINAL_dk_wait_attack`. The game's test for Survival Mode (0x80265190)
compares the first word of the course record with the index of world 5 and kingdom 3 in the game's pairs of a world and
a kingdom (0x8043c738). The mini file of each such variant patches that test to answer yes (`li r3, 1` and `blr`), and
the stage starts `JA_BGM_BOSS_FINAL`. The driver has no code for Survival Mode. Such code, run before a layer's music
starts, would move the effects of the other layers against the frames of the DSP.

In the main game, the final fight's demo starts `JA_BGM_BOSS_FINAL` in place of `JA_BGM_MAIN_22` (0x800e7f0c, through
0x8027bb90). In the first round of the fight, while DK holds the pig of the boss, the states BindWait and BindDamage of
the pig request record 136 once a frame. That comes from a reading of the code and from runs of the game in an emulator,
with the faint of the pig and the mount of DK patched. The runs called the functions that the game reaches in play, and
sent the pig the hits of a player's sensor. No run reached that point through play. In one run, hooks on the state
setters showed that the piece stays in its first state then. `JA_BGM_BOSS_FINAL_dk_wait_attack` is therefore the music
of that part of the fight too.

A pig that faints starts the attack chance (FaintStart, 0x800f9240) while slot +0xa4 of its vtable returns 0. Only
PigPoppoBoss returns 1 there. PigPoppoSleepWithHint, PigPoppoKiba and PigPoppoFire make the variants
`JA_BGM_MAIN_01_attack_chance` (MorningField, 0x1e), `JA_BGM_MAIN_04_attack_chance` (BigGodTree, 0x2d),
`JA_BGM_MAIN_21_attack_chance` (DemonFireMarsh, 0x49) and `JA_BGM_MAIN_22_attack_chance` (VsFinalKong2, 0x58). In
Survival Mode, VsFinalKong2's PigPoppoKiba faints too, and its attack chance plays over `JA_BGM_BOSS_FINAL`:
`JA_BGM_BOSS_FINAL_attack_chance`, the third variant of Survival Mode.

At VsGoroPig1 to 4 (0x2e, 0x31, 0x34 and 0x37), the row names `JA_BGM_BOSS_GOROPY_A`, and the fight's demo starts
`JA_BGM_BOSS_GOROPY_B` before GoroPig throws its first CocoNut (0x800e3c98). A CocoNut that gets the message that ends
DK's attack event (77) plays the attack chance for 20 steps, a third of a second (AttackedInEvent, 0x8010dd50). The rip
of `JA_BGM_BOSS_GOROPY_B_attack_chance` writes `01 00 00 44` over the music of row 0x2e, at 0x803ab290 in the stage
table at 0x803aafb0. The stage's start (0x80277590) then starts `JA_BGM_BOSS_GOROPY_B`. The driver has no code for this
variant. The piece plays in the state that its start sets, and the variant plays the effect for as long as the piece
plays.

The pairs come from the objects that each stage places (the `objinfo` files of its `world/*.arc`) and the records that
the class of each object plays. The main.dol of the game names the classes of the states of the objects (RTTI). A piece
that several stages play gets each effect once, at the first stage by number that places such an object. At the castle
stages, 0x43 and 0x44, `startChordSe` refuses records 134, 135, 138, 140, 141, 143 and 157 to 159 (0x80273940). The
GameCube release places the same objects for these effects, except for KikkiFestival's MiniIga. The profile lists the
variants (`JAudioProfile::chord_layers`, ntdlib's `kJungleBeatWiiChordLayers`). Bit 23 of a variant's sound ID marks it.
Bits 16 to 22 contain bits 0 to 6 of its index in the list, and bit 15 contains bit 7. The table in the driver has room
for 256 variants.

## Chord effects

New Play Control! Donkey Kong Jungle Beat plays many of the effects of its instruments (`JA_SE_IST_*`) in the chords of
the music. The sequence of such an effect reads its keys from ports 0xb to 0xf of its tracks. While port 0xb is 0, the
sequence plays nothing. The game's chord code works out the keys and writes the ports as it starts the sound. The disc
contains the two files of the chord system. A record of the chord database (`ChordSeDataBase.csd`) starts an effect. The
chord archive (`JaiChord.arc`) contains a chord file for the music of each stage. The addresses below are in the
main.dol of the USA release (`R49E01`).

- `startChordSe` (0x80273870) starts a record. The game calls it through 0x8027c050 (record, object) at full volume. It
  refuses a record until the chords of the music are loaded. Some states of the game make it refuse records too.
- `startChordSe` swaps two effects by stage. The stage object, at +0xd14 of the audio system, contains the number of the
  stage at +4. At stage 0x2c, a record of `JA_SE_IST_AUTO_COMP_ALTO_SAX` (0x50042) or `JA_SE_IST_AUTO_COMP_TRUMPET`
  (0x50045) plays `JA_SE_IST_AUTO_COMP_E_PIANO_T` (0x50063) in its place. At stages 0x35 and 0x41, such a record plays
  `JA_SE_IST_AUTO_COMP_E_PIANO` (0x50062).
- 0x80273620 takes one of the 64 players of the chord system. 0x80274a10 sets the player up. A step that waits for a
  beat goes into the queue of beats at +0xcc4 of the audio system. Any other step plays at once.
- 0x80274c50 plays a step. It starts the step's sound and works out a key for each voice (0x802751f0). 0x8026e2b0 writes
  the keys to ports 0xb and up with `JASTrack::writePort` (0x802cd650). The last key goes into the key memory. The
  object of the chord system (+0xd10 of the audio system) points to the key memory at +0x14. The first byte of the last
  word of a record picks the byte of the record there. Each byte is 60 after the start-up of the game.
- The rhythm, at +0x818 of the audio system, follows the beats of the music. Its frame process (0x80270260) runs from an
  object of the game's scenes. The audio frame process doesn't call it. The scenes run the movement list of the rhythm
  (list 2, 0x8022570c) before that of the audio object (list 1, 0x80225a3c). In each frame, the frame process of the
  rhythm therefore runs before that of the audio system (0x80266cf0). The beat handlers (0x80271730 and 0x80271880) play
  a waiting step. They then move the effect on to its next step (0x80274e50).
- The chord manager, at +0xcc8 of the audio system, reads the index of the current chord from port 0xE of the music.
- `JA_SE_EAT_BIND_COMBO` (0x70) plays one tone of the chord for a count of the combo. 0x802678b0 (system, sound ID,
  count) starts it. The count picks a tone of the scale of the chord (0x802730b0).

**The state of a rip.** The game plays a chord effect only over a stage's music. Its keys depend on the stage, on the
chord of the moment and on earlier keys. A rip plays one state: the state that the game plays first or most, by its
code. WSF offers no variants of these effects. The driver starts the music of stage 0, the first row of the stage table:
`JA_BGM_MAIN_01`. The game plays stage 0 for any scene that the table leaves out. The driver then turns each track of
the music off at once with code 2 of the track states of the BGM player. The tracks still run and set the chords and
beats of the effect. The driver starts each effect through 0x8027c050 with the lowest-numbered record that names it. The
key memory and the random state (0x8050311c) are those of the game after its start-up. `JA_SE_IST_AUTO_COMP_E_PIANO_T`
plays at stage 0x2c and `JA_SE_IST_AUTO_COMP_E_PIANO` at stage 0x35. Both play the first record of
`JA_SE_IST_AUTO_COMP_ALTO_SAX`. `JA_SE_EAT_BIND_COMBO` plays for a count of 0. A step that waits for a beat waits for
the first beat of its kind in the music.

**The end of an effect.** A player stays busy (its byte at +0x18) after its last step until the game stops it. Later in
a combo, the game moves some effects on by more steps. A rip plays the steps that start by themselves: the first step
and the steps that wait for a beat. The effect ends when no step sounds and no step waits for a beat (the player's byte
at +0x19). The driver writes the JAISound of the music to its block (see "Donkey Kong Jungle Beat's driver"). The length
analysis leaves out the commands of the tracks of that sound.

**The steps.** A record names an entry of the database. The steps of the entry start with a byte that counts them. Two
bytes follow for each step. Two more bytes end the list. The low three bits of the first byte of a step set its timing.
Values 0 to 3 wait for one of the four kinds of beat of the rhythm (0x80271490, 0x80271400, 0x80271370 and 0x80271520).
A 4 plays the step at once. The high nibble names the next step. A 0 there names the step that follows. A 5 in the low
bits of the last pair ends the effect. Where the last pair names an earlier step instead, the effect repeats until the
game stops it. Its rip plays to the limit of the ripper, 600 seconds.

**The keys.** An entry contains the steps of the effect and a list of notes for each voice. A voice plays the notes of
its list in turn, one note for each step. The first byte of a note sets the rule for its key:

| Byte 0 | Key |
|---|---|
| 0 | the voice's last key |
| 1 | the key of the voice that byte 1 names |
| 2 | a tone of the current chord, picked by the eight masks of degrees from +0xd (0x80275650) |
| 3, 4 | a tone of the current chord, by other rules (0x80275cb0 and 0x80275e30) |
| 5 | none: the voice plays nothing |
| 6 | byte 1 |
| 7 | the record's byte of the key memory, or 60 for a player without one |

For rules 2 to 4, 0x802764f0 raises the tone by octaves to the voice's lowest key. Byte 1 then adds octaves. A byte 1 of
0x7f selects the highest octave within the range of the voice instead. With bit 7 of byte 2 set, 0x80275f60 moves the
key to a tone of the chord: the nearest one for a low nibble of 3, the one below for 2, and the one above otherwise. For
`JA_SE_IST_AUTO_COMP_ALTO_SAX` and `JA_SE_IST_AUTO_COMP_TRUMPET` (0x50045), 0x80272720 then moves a key that isn't a
tone of the chord to one. A key below the record's byte of the key memory moves down to the next tone. Any other key
moves up. A key above the voice's range drops by octaves into it. Where byte 9 isn't 0x7f, the voice moves on to the
note that byte 9 names instead. Byte 0xa does the same for a key below the range. Byte 0xc names the voice's next note:
0xfe the next note of the list (none after the last), 0xff none and 0xfd the previous note. Other values are the index
of the note.

**The chord file.** The parser is at 0x80272c90. The words of the file are big-endian:

```
0x0  "CITL" or "CITS"
0x4  u32  not read
0x8  u16  the number of progressions
0xA  u16  the number of chords
0xC  u32  the offset of each progression, then the offset of each chord
```

A progression contains its length in a byte, then the index of each of its chords. 0x80272dc0 (file, progression,
position) returns the index of a chord. A chord takes 16 bytes. Byte 0 contains a pitch class. The word at +0xc points
to the scale of the chord. In a CITS file, the parser turns that word from an offset into a pointer. A scale contains a
byte for each of the 7 degrees. 0x80272e00 returns the pitch class of a degree. It starts from the major scale (0, 2, 4,
5, 7, 9, 11, at 0x80272eb0). A byte of 1 raises the class by 1. A 2 lowers it by 1, a 3 raises it by 2 and a 4 lowers it
by 2. A degree of 0x7f isn't in the scale of the chord. This document doesn't cover bytes 1 to 11 of a chord.

**The chord database.** The relocation is at 0x802734b0. The words of the database are big-endian:

```
0x00  u32  not read
0x04  "CDSE"
0x08  u32  the number of entries
0x0C  u32  the offset of the table of records
0x10  u32  the offset of each entry
```

An entry contains the number of its voices (u16), a range of keys (the lowest and the highest key, a byte each), the
offset of its steps (u32) and the offset of the list of notes of each voice. A list contains the number of its notes in
byte 0 and a range of keys in bytes 2 and 3. The offset of each note follows from +4. A voice's range is the overlap of
the two ranges (0x80276460). Where one of them is 0 to 0, the voice's range is the other. The table of records contains
a count, then 16 bytes for each record: the entry, the sound ID and two more words. The count can be larger than the
number of records in the file. The driver reads only the records in the file (see "Donkey Kong Jungle Beat's driver").

## Effects that the game starts with a count

New Play Control! Donkey Kong Jungle Beat starts most effects by name. 0x80260f20 (name, count) looks the name up and
calls the audio system's start of a sound with a count, 0x802678b0 (system, sound ID, count). For some effects, that
function writes the count to port 0xb of the sound once it starts (0x802686b0). For some of them, it clamps a count
above a limit to the limit. Each of these effects reads the port and adds it to a key. The game's code sets the count.
Some of the game's objects start a sound and then write a value to port 0xb of it in the same way (0x8026e2b0, from
0x8026aea0). A rip plays the value that the game's code sets for an effect first.

| Effect | Sound ID | The value | First | Key |
|---|---|---|---|---|
| `JA_SE_PAUSE_MENU_CLAP_PARAM` | 0x8e | the opening ceremony's count of hits + 1 (0x801cf75c). The ceremony's constructor sets the count to 0 (0x801ced3c). Each hit raises it (0x801cf3a4). 0x802678b0 clamps the count to 0 to 11. | 1 | 71 + the value. With 0, the effect plays no note. |
| `JA_SE_STAGE_RESULT_DEC` | 0xcc | 7, from the stage's result (0x801d53c0) | 7 | 55 + the value |
| `JA_SE_BLACK_FAIRY_REFLECT` | 0x169 | (the reflections + 1) * 2 (0x8013c4a0). The count of reflections starts at 0 (0x8013a5b8), and only 0 is stored there otherwise (0x8013b3c4, 0x8013bac8). 0x802678b0 clamps the count to 0 to 14. | 2 | 62 + the value |
| `JA_SE_BEAT_POINT_ADD` | 0x37 | the points added so far + 60 (0x80268124), once a frame while the points added stay below a limit (0x802680d0). Both start at 0 (0x802680b4). No code in main.dol sets the limit. The game therefore never reaches the start. | 60 | the value |
| `JA_SE_MOOSHIN_CONTINUOUS_JUMP_H` | 0x18a | a count of jumps, from 8 (0x802123dc). The count starts at 0 (0x801e4db4) and rises by 1 after each jump's effect (0x801e5370). 0x802678b0 clamps the count to 0 to 20. | 8 | 55 + the value |
| `JA_SE_OBJ_SOUND_BLOCK_DISAPPEAR` | 0x4000f | the entry of a table (8, 4, 1, 0 at 0x80500780) for the block's step (0x8026bf6c). The step starts at 0 (0x8026aa10) and goes on by 1 after each block (0x8026aae0). It goes back to 0 after 90 frames without a block (0x8026aa80). | 8 | 56 + the value |
| `JA_SE_BOXING_COMBO` | 0x0e | the combo's count of hits - 1, at most 8 (0x80165adc). The hit raises the count first (0x80165a64). | 0 | 60 + the value |
| `JA_SE_MOOSHIN_CONTINUOUS_JUMP_L` | 0x189 | the same count of jumps, below 8 | 0 | 55 + the value |
| `JA_SE_CTN_CALL_GUAGE` | 0xc7 | the banana gauge's step, less 1 (0x8018d1a0). The gauge starts at 0 (0x8018ce8c) and rises. Each step of 200 plays the effect (0x8018d34c). | 0 | 67 + the value |
| `JA_SE_OBJ_SOUND_BLOCK_APPEAR` | 0x4000e | the entry of a table (0, 4, 7, 14, 12, 9 at 0x8045c2d0) for the block's step (0x8026bf40). The step starts at 0 and goes on by 1 after each block (0x8026aab0). | 0 | 60 + the value |
| `JA_SE_PLY_JUMP_OBJ` | 0x2000b | the object's count (0x8026bf20). It starts at 0 and rises by 2 after each jump, up to 10 or 11 (0x8026aa90). | 0 | 53 + the value |

The profile lists for the driver the effects whose first value isn't 0. The driver starts the first five through
0x802678b0 with their counts. With a count of 0 or more, 0x802678b0 starts the sound through another function
(0x8026cee0). That function refuses `JA_SE_OBJ_SOUND_BLOCK_DISAPPEAR`. The driver therefore starts that effect as it
starts other sounds, then writes its value to port 0xb (0x802686b0). The other effects play their first value, 0,
without the profile. Two effects stay open. The game's code doesn't name `JA_SE_BOSS_DK_FIST_COMBO` (0x47). Nobody has
found the code that starts it. 0x802678b0 clamps its count to 6 or below. `JA_SE_CHR_FAILY_SING` (0x30043) takes a note
of the chord that plays (0x80274350, from 0x8026c2ac). Their rips play them with 0 at the port.

## Driver (game mode)

Game-mode rips contain WSF's driver, `driver/driver.c`. The driver is loaded at 0x81700000, and its entry point is at
the same address. The parameter block of the driver is at **0x81700010**. The words of the block are big-endian:

```
0x00  u32  magic "WSFD"
0x04  u32  version (1)
0x08  u32  status (written by the driver): 0 booting, 1 playing, 2 finished, 0x80000000 | step on error
0x0C  u32  sound index: the sound to play
0x10  u32  group index: the group of the archive with the sound's sequence, and its bank unless 0xB4 says otherwise
0x14  u32  the size of the sound heap the group is loaded into
0x18  u32  time-base ticks between the driver's calls to the sound library's update (1,012,500: 60 Hz)
0x1C  u32  the size of the sound archive's INFO block
0x20  u32  the sound thread's priority (4)
0x24  u32  the disc thread's priority (3)
0x28  64   the sound archive's path on the disc, NUL-terminated
0x68  ...  game profile: addresses of the game's functions, then two sizes (see driver.c)
0xB4  u32  group index of the group with the sound's bank, when the group at 0x10 doesn't contain it, or 0xFFFFFFFF
0xB8  u32  the address of the sound system's flag byte, for a build that checks the flag before setting up the sound
           archive player, or 0
0xBC  ...  the effects' functions (see driver.c): AXRegisterCallback, AxManager's GetInstance, AppendEffect and
           ClearEffect, then SeqSoundHandle's constructor and destructor and SeqSound::ReadVariable, for presets
0xD8  u32  the offset of a sound's sends in nw4r::snd's BasicSound, for a send that the game sets on the sound
0xDC  u32  the number of effects, 0 to 4 (0: the driver sets up no effect)
0xE0  u32  1 if the sound's variables pick the presets, or 0
0xE4  u32  the bus of the send that the game sets on the sound, or 0xFFFFFFFF
0xE8  f32  that send
0xEC  ...  4 effects of 8 words: the bus, the effect class's constructor, GetRequiredMemSize, AssignWorkBuffer and
           SetParam, the number of words in its parameters, the number of presets (0 for one set), and the index of
           its first word at 0x16C
0x16C ...  64 words: the effects' parameters, as in the archive descriptor
0x26C u32  for the player: the build of AXFX that the game links (0 October 2006, 1 December 2006, 2 September 2008)
0x270 ...  for the player: 4 effects of 4 words, the effect class (its type in the archive descriptor) and the class's
           StartUp, Shutdown and UpdateBuffer
0x2B0 u32  the offset of the SeqPlayer's 16 track pointers in nw4r::snd's SeqSound, for tracks that the game silences
0x2B4 u32  the offset of the volume in SeqTrack
0x2B8 u32  the tracks that the game silences on the sound, bit N for track N, or 0
0x2BC u32  the offset of the SeqPlayer's 16 local variables in nw4r::snd's SeqSound, for variables that the game sets
0x2C0 u32  the local variables that the game sets on the sound, bit N for variable N, or 0
0x2C4 ...  16 s16: the values of those variables, by number
```

A `.miniwsf` patches only the sound, the group and the heap size (a 12-byte `MEM` chunk at 0x8170001C). It also patches
the bank's group when the sound requires one (a 4-byte `MEM` chunk at 0x817000C4). For a sound whose variables pick the
presets, or on which the game sets a send, it patches 0xE0 to 0xEB too (a 12-byte `MEM` chunk at 0x817000F0). The
library sets up the effects of a sound that no effect lists (see "Effects"). A `.miniwsf` whose sound gets other effects
patches the block from 0xDC to the end of 0x270's effects instead (a 468-byte `MEM` chunk at 0x817000EC). For a sound
whose tracks the game silences, it patches 0x2B8 (a 4-byte `MEM` chunk at 0x817002C8). For a sound whose variables the
game sets, it patches 0x2C0 to 0x2E3 (a 36-byte `MEM` chunk at 0x817002D0). After applying all `MEM` chunks, a player
checks the driver block. If the block has the expected magic, the player rejects a version that it doesn't support.
Players of WSF 1.1.0 and older support version 1 alone. Players from 1.2.0 to 1.13.0 support versions 1 and 2. Later
players support versions 1 to 3.

The driver starts the audio interface and AX, opens the archive on the disc and sets up the sound archive player. It
loads the group (and the bank's group, if there is one) into a sound heap. Then it starts the sound system of
`nw4r::snd` and the sound. The sound therefore always starts the same number of frames after the sound system. The time
the loading takes doesn't matter. In a 2008 build, the sound archive player can't be set up before the sound system. It
doesn't actually use the system. For such a build, the driver sets the flag byte whose address is at 0xB8 until it
starts the sound system. The driver then calls the update of the sound archive player. Between calls, it sleeps for the
period at 0x18. It sets the status to 2 when the handle of the sound is free again.

With effects, the driver creates the effect objects of the game after it starts the sound system. Each object gets a
work buffer for the largest of its presets. The driver then registers a frame callback with AX in place of the one that
`nw4r::snd` registered. The callback of the driver calls that one first. With effects, tracks to silence or variables to
set, the driver turns interrupts off and starts the sound. Like `SeqSound::SetTrackVolume`, it sets the volumes of the
tracks that the game silences to 0. Like `SeqSound::WriteVariable`, it writes the variables that the game sets into the
player of the sound. With effects, it then sets the game's send on the sound and calls the update once. That update
passes the send to the player of the sound. The driver turns interrupts on again. In the next AX frame, the callback of
the driver appends the effects without presets. In every frame after that, the callback applies the presets that the
variables of the sound pick. Archive mode does the same.

The status address in the descriptor points at the status word (0x81700018). A player uses it at both ends of the sound:

- **Start.** The player runs the rip from boot and discards the output until the status first reads 1 or 2. The boot and
  the loading of the sound then don't count towards its length. The player stops with an error if the status has bit 31
  set (the low byte is the step that failed). It also stops with an error if the status hasn't reached 1 after 10
  emulated seconds. With a status address of 0, there's no status word. The output then starts at boot.
- **End.** Like any PSF player, a player plays for the tagged length plus fade. Without a length tag, it plays until
  the driver reports that the sound has finished (status 2), then the silence that it sets after a track. It stops
  sooner if a default length and fade end first. The player checks the status after every millisecond of emulated time.

### JAudio2's driver (version 2)

Game-mode rips of games whose sound library is JAudio2 contain WSF's other driver, `driver/jaudio.c`. It loads at the
same address, and its parameter block has the same place and magic. Its version is 2, and the format's other rules stay
at version 1. Players of WSF 1.1.0 and older refuse it with "driver block version 2; this player supports version 1".
The block:

```
0x00   u32  magic "WSFD"
0x04   u32  version (2)
0x08   u32  status: the same as version 1's
0x0C   u32  sound ID: the ID that the game passes to its sound library for the sound to play
0x10   u32  the sound's handle (written by the game): its sound while it plays, then 0
0x14   u32  the number of wave groups to load, at most 64
0x18   256  the wave groups: each the wave system in the high half and the group in the low half
0x118  u32  video frames between the calls to the game's audio frame process (2)
0x11C  ...  the sizes that the game's start-up gives, and the addresses of the game's functions and variables (40 words,
            in the order of ntdlib's drivers/jaudio/z2.h)
0x1BC  u32  the address of the game's function that erases a wave group of the music's wave system (1), or 0
0x1C0  u32  the address of the game's function that erases a wave group of the sound effects' wave system (0), or 0
0x1C4  u32  the number of the first scene's wave groups that follow, at most 4
0x1C8  16   the first scene's wave groups, each as at 0x18
0x1D8  u32  the number of the start-up's other wave groups that follow, at most 4
0x1DC  16   the start-up's other wave groups, each as at 0x18, erased only to make room
0x1EC  u32  the address of the game's variable that contains its music manager (Z2SeqMgr), or 0
0x1F0  u32  the address of the game's Z2SeqMgr::setChildTrackVolume, or 0
0x1F4  u32  the address of the game's Z2SoundStarter::setPortData, or 0
0x1F8  u32  the children of the sound's track 0 that the driver mutes after it starts the sound, bit n for child n
0x1FC  u32  the children 0 to 15 of track 0 that play at a volume between 0 and 1, bit n for child n
0x200  64   the volumes of those children, child n's at 0x200 + 4n, as floats
0x240  u32  the piece's status: 0x10000 plus the value that the driver writes to port 9 of the root track, or 0
0x244  u32  the address of the game's sleep of the calling thread, or of the driver's sleep (0x27C)
0x248  u32  time-base ticks in one video frame (1,012,500: 60 Hz)
0x24C  u32  the address of the game's variable that contains the reset data's address
0x250  u32  the reset data's byte that lets the audio set-up read the disc
0x254  u32  for the driver's sleep: the address of the game's OSSetAlarm
0x258  u32  the address of the game's OSDisableInterrupts
0x25C  u32  the address of the game's OSRestoreInterrupts
0x260  u32  the address of the game's OSSuspendThread
0x264  u32  the address of the game's OSResumeThread
0x268  u32  for the driver's loading of a wave group: the address of the game's variable that contains JAUSectionHeap's
            instance
0x26C  u32  the offset in that object of two words: the address of the wave banks' array, then its length
0x270  u32  the address of the game's JASWaveArc::load
0x274  u32  the address of the game's JASWaveArc::loadTail
0x278  u32  the address of the game's JASWaveArc::erase
0x27C  u32  for the ripper (written by the driver's build): the address of the driver's sleep
0x280  u32  the address of the driver's function that loads a wave group of wave bank 0
0x284  u32  the address of the driver's function that loads a wave group of wave bank 1
0x288  u32  the address of the driver's function that gives a wave group's load status
0x28C  u32  the address of the driver's function that erases a wave group of wave bank 1
0x290  u32  the address of the driver's function that erases a wave group of wave bank 0
0x294  u32  for the driver's start of the sound: the address of the game's start of a sound (Z2AudioMgr::startSound)
0x298  u32  the address of JASDriver::finishDSPFrame's count of full rings, or 0
0x29C  u32  for the ripper (written by the driver's build): the address of the driver's start of the sound
```

A `.miniwsf` patches the sound ID (a 4-byte `MEM` chunk at 0x8170001C) and the wave groups (a `MEM` chunk at 0x81700024
with the count and the groups). A rip of a piece in one of the states of Twilight Princess also patches the state: a
`MEM` chunk at 0x81700208 with the words of the state from 0x1F8 on, up to the last that isn't 0. A state that only
mutes children takes 4 bytes.

The driver repeats the game's start-up for sound with the game's functions: the heaps, the ARAM manager (the Wii keeps
it in MEM2), the thread switch manager, the disc thread, and the audio set-up. Before that, it sets up the reset data
that the game's main would allocate. The audio set-up loads the wave groups of the first scene, among others. The first
change of scene in the game erases them. Before it loads the wave groups of the sound, the driver erases those groups of
the first scene that the list at 0x18 doesn't contain. It then loads the wave groups. The game's wave heap puts each
group below the lowest group in it. Space that an erased group leaves above that group stays unused. If a group doesn't
fit, the driver waits until none of the groups of the sound is loading. It erases the groups of the sound that loaded
and the groups at 0x1DC. Then it loads the groups of the sound again. Once they're loaded, the driver starts the sound.
If the block names the music manager, the driver then sets the volume of each child at 0x1F8 to 0 at once, in the way
that Twilight Princess's `bgmStart` does. It sets the volume of each child at 0x1FC from 0x200 the same way. If the
block names setPortData and the status at 0x240 is set, the driver then writes the status to port 9 of the root track of
the sound in the way that the game's `changeBgmStatus` does. Then it calls the audio frame process. It sleeps between
calls for the video frames at 0x118. The function at 0x244 does the sleeping. Some games have no such function. In
others, the scene manager has no function that loads or erases one wave group. For such a game, the ripper writes the
addresses of the driver's functions from 0x27C where the game's functions would go: at 0x244, and in the list at 0x11C
in place of loadSeWave, loadBgmWave, getWaveLoadStatus, eraseBgmWave and eraseSeWave. The driver's sleep works like
Twilight Princess's threadSleep. It sets an alarm with the functions at 0x254 to 0x264. The handler of the alarm resumes
the thread. The driver's functions for a wave group call the functions at 0x270 to 0x278. Twilight Princess's scene
manager calls them the same way. For a game whose profile names the count of finishDSPFrame, the ripper writes the
address at 0x29C in the list at 0x11C in place of startSound, the start of the game at 0x294 and the address of the
count at 0x298. finishDSPFrame on the Wii counts the DSP frames that find the ring of output buffers of the DSP full. At
the seventh, it starts one more DSP frame. JASDriver::updateDSP takes the short gaps of the frames that follow for a DSP
that can't keep up. It stops the lowest active channel at each sub-frame, for about 6 ms. That happens early in the
start-up of the audio driver. A sound that started before then would lose the notes that it began with. The driver's
start of the sound runs the game's frames until the count reaches 8. Then it calls the game's start. A group of wave
bank 0 loads at the head of the wave heap, and a group of bank 1 at the tail. The status rules are those of version 1.
On an error, the low byte names the step: 1 the block's header, 2 the root and system heaps, 3 the game's heaps, 4 the
audio heap, 5 the audio set-up, 6 the wave groups, 7 the start of the sound. Steps 5 and 6 give up after 600 frames.

### Donkey Kong Jungle Beat's driver (version 2)

Game-mode rips of New Play Control! Donkey Kong Jungle Beat contain a third driver, `driver/jungle_beat.c`. It loads at
the same address. Its block has the same place, magic and version as the block of `driver/jaudio.c`. The first 0x118
bytes of the two blocks match: the header, the status, the sound ID, the handle and the wave groups. A `.miniwsf`
patches them in the same way. The profile follows:

```
0x118  u32  time-base ticks in one frame of the game (1,012,500: 60 Hz)
0x11C  ...  the sizes that the game's start-up gives, and the addresses and offsets of the game's functions, variables
            and tables (49 words, in the order of driver/jungle_beat.c's Params)
0x1E0  u32  written by the driver: the JAISound of the music that a chord effect plays over, or 0
0x1E4  u32  the game's function that writes a port of a sound that plays
0x1E8  40   the effects that the game starts with a count: five pairs of a sound ID and the count that the game's code
            sets for the effect first. A pair without an effect contains 0xFFFFFFFF
0x210  8    the effect to which a game object writes a value at port 0xb after the start: a pair of a sound ID and the
            value that the game's code sets for the effect first, as above
0x218  u32  the BGM player's function for the state of the first table that a combo's count picks
0x21C  u32  the game's function for the count at which a stage's combo reaches a layer
0x220  u32  the stage whose counts the driver uses (30, MorningField: 10, 45 and 80)
0x224  u32  the BGM player's function for the state of the first table that the player's flags pick
0x228  u32  the offset of the player's flags in the BGM player
0x22C  u32  the game's function that starts a chord record's effect, or keeps it playing, for an object
0x230  u32  the game's function that returns whether a chord record's effect plays
0x234  u32  the address of the game's variable that contains its system object
0x238  u32  the offset of the course record in the system object
0x23C  u32  the course record's constructor
0x240  1024 the chord layers: 256 words of a record, a second record, a stage and a flag (see "Chord effects")
```

The driver repeats the game's start-up for sound with the game's functions: the root heap, the game's heaps, the ARAM
manager (the game keeps its "ARAM" in MEM2) and the sound files. The game's audio system then starts. The driver takes
the manager of the Wii Remote speaker out of it. That manager sends the sounds of the speaker to the Wii Remotes. The
player has no Wii Remotes. Then the driver loads the wave groups and starts the sound. The game's BGM player starts
music. It sets each track of a piece to the first state of the piece from tables in the game's code. A piece whose first
state turns every track off gets its next state at once. A variant of a piece then gets the states that the game sets
for the piece during play, from bits 16 to 23 of its sound ID: a combo's layer in bits 16 and 17, a state of the second
table of the BGM player in bits 18 to 20, and a flight with a Helibird in bit 21. The driver starts the piece with those
bits 0. For a flight, it sets the flags of the BGM player to 4 and calls its function for the flags. For a combo, it
sets the number of the stage object to the stage at 0x220 and calls the combo function of the BGM player with the count
at which the combo of that stage reaches the layer. For a state of the second table, it calls the function of the BGM
player for that table. The game fades to each state. The driver sets each one at once. A chord effect starts through the
game's chord code over the music of a stage. The tracks of the music are off (see "Chord effects"). The profile contains
the number of records in the chord database. An effect that the game starts with a count starts through the audio
system's start of a sound with a count, with the count that the game's code sets for it first (see "Effects that the
game starts with a count"). Other sounds start in the game's sound manager. A game object writes a value to port 0xb of
one effect after the start. The driver does the same. The driver calls the audio frame process once a frame and sleeps
for a frame between calls. While a chord effect plays, the frame process of the rhythm runs before each audio frame, as
in the game. The driver starts chord effects between the two. On an error, the low byte of the status names the step: 1
the header of the block, 2 the game's heaps, 4 the sound files, 5 the audio system, 6 the wave groups, 7 the start of
the sound. Step 6 gives up after 600 frames.

### New Play Control! Pikmin's driver (version 2)

Game-mode rips of New Play Control! Pikmin contain the driver `driver/pikmin.c`. The game's sound library is an early
JAudio1 that the game calls through C functions (see "Game mode for Jac games"). The driver loads at the same address.
Its block has the same place, magic and version as the block of `driver/jaudio.c`. The sound ID and the wave groups
have the same places too. A `.miniwsf` patches them in the same way. The block:

```
0x00   u32  magic "WSFD"
0x04   u32  version (2)
0x08   u32  status: as in version 1
0x0C   u32  sound ID: 0x80000000 | the part << 8 | the piece's number in the game's sequence index, or an effect's
            ID (see "Game mode for Jac games")
0x10   u32  the address of a word that contains the sound's root track while the sound plays, then 0 (written by the
            driver)
0x14   u32  the number of wave groups to load, at most 64
0x18   256  the wave groups: each the wave system in the high half and the group in the low half
0x118  u32  time-base ticks between the driver's polls (1,012,500: 60 Hz)
0x11C  ...  the sizes and values that the game's start-up gives, and the addresses of the game's functions and
            variables (39 words, in the order of driver/pikmin.c's Params). The last 13 serve the effects.
```

The driver gives the sound library the memory that the game's start-up gives it: a heap in MEM1, and a block of MEM2 in
place of ARAM. The driver also gives the library a buffer for the disc before it starts the library. The library loads
the game's sequence index, the banks and the first wave group of the sound effects. Once the library is up, the driver
loads the wave groups. For part 0, the driver reads the sequence of the piece first. Once the disc has read those files,
the driver plays the piece in the game's slot for music. The root track of the piece is the root track of the sound. The
game's cutscenes play parts of one piece. The sound library starts that piece during its start-up. For any other part,
the driver writes the number of the part to a port of the root track of that piece. A cutscene does the same. The root
track then opens a track that plays the part, and that track is the root track of the sound. The driver polls once a
frame and sleeps between polls. The driver sets the status to 2 when the root track of the sound is free again.

For an effect, the driver sets the game's scene to the play of a stage. It loads the wave groups as the set-up of the
first scene of play in the game loads them. The groups of the wave system of the effects load without becoming the scene
of the system. Once the disc has read them and the tracks of the effects are there, the driver starts the effect with
the game's function for its kind. An effect of the system goes through `Jac_PlaySystemSe` and one of the player through
`Jac_PlayOrimaSe`. For the effect of an event, the driver creates an event at the camera with `Jac_CreateEvent` and
plays the action with `Jac_PlayEventAction`. For the sound of the formation, the driver calls `Jac_Orima_Formation` once
a frame with a full move straight ahead. The track that plays the effect becomes a child of the track for its kind. That
child is the root track of the sound. Once a frame, the driver calls the game's update of the camera.

On an error, the low byte of the status names the step: 1 the header of the block, 2 the start of the sound library, 3
the read of the sequence and the wave groups from the disc, 4 the start of the piece, 5 the root track that a cutscene
writes to, 6 the start of the part, 7 the read of the wave groups of an effect from the disc, 8 the tracks of the
effects, 9 the start of an effect, 10 the track that plays the effect. Steps 2, 3, 6, 7, 8 and 10 give up after 600
polls.

### New Play Control! Pikmin 2's driver (version 2)

Game-mode rips of New Play Control! Pikmin 2 contain the driver `driver/pikmin2.c`. The game's sound library is a later
JAudio1. A sound layer in the game's code calls the library. The driver loads at the same address. Its block has the
same place, magic and version as the block of `driver/jaudio.c`. The first 0x118 bytes of the two blocks match, and a
`.miniwsf` patches them in the same way. The sound ID is the number of a piece in the table at 0x224 with bit 31 set, or
the ID of an effect. Bits 20 to 27 of the ID of an effect contain a count of random numbers. The driver draws that many
from the generator of the sound library before the set-up. The game's effect IDs leave bits 16 to 30 clear. The profile
follows:

```
0x118  u32  time-base ticks between the sound layer's frames (2,025,000: 30 Hz)
0x11C  ...  15 sizes that the game's start-up gives, then 48 addresses of the game's functions, variables and strings
            (in the order of driver/pikmin2.c's Params)
0x218  u32  the Home Button menu's wave group, as at 0x18
0x21C  u32  the address of the game's JASPlayer::getRandomS32, the sound library's random numbers
0x220  u32  the number of pieces in the table, at most 96
0x224  ...  the pieces, 0x44 bytes each: a word with how the game makes the piece's object (bits 0 to 7), a boss's
            start point (bits 8 to 15) and the root track's beat interval (bits 16 to 31, 0 for the default); the
            object's sound information (4 words); the sequence's file name (24 bytes); an AutoBgm's conductor (24 bytes)
```

The driver repeats the game's start-up for sound with the game's functions. It enters the game's folder on the disc. It
creates the root heaps of MEM1 and MEM2, the system heap, the ARAM manager (the game keeps its "ARAM" in MEM2) and the
heap of the sound system. It reads the start-up archive, and creates the factory of the sound layer and its global
scene. The global scene loads group 0 of wave system 0, the wave group of the Home Button menu and the effects sequence.
For a piece, the driver creates a scene of the type that the game uses for the menu of the challenge mode. The scene
loads the other groups at 0x18, one in each of its two areas. The driver creates the object of the piece in it as the
game creates it, and the scene starts the piece. The music of a boss starts at the start point of the boss. For the
music of the final boss, l_boss, the driver first sets the variable that contains the sound object of the final boss to
a stand-in. The directors of the music then take the tracks that they take on the floor of the boss. An effect starts as
the system effects of the game start. The driver calls the frame work of the sound layer once a frame and sleeps between
calls for the time at 0x118. On an error, the low byte of the status names the step: 1 the header of the block or the
number of the piece, 2 the disc and the heaps, 3 the sound system, 4 the resources of the global scene, 5 the scene and
the object of the piece, 6 the resources of the scene, 7 the start of the sound. Steps 4 and 6 give up after 600 frames.

### Super Mario Galaxy's driver (version 2)

Game-mode rips of Super Mario Galaxy contain another driver, `driver/galaxy.c`. It loads at the same address. Its block
has the same place, magic and version as the block of `driver/jaudio.c`. The first 0x118 bytes of the two blocks match:
the header, the status, the sound ID, the handle and the wave groups. A `.miniwsf` patches them in the same way. The
profile follows:

```
0x118  u32  time-base ticks in one frame of the game (1,012,500: 60 Hz)
0x11C  ...  the sizes that the game's start-up gives, and the addresses and offsets of the game's functions, variables
            and paths (51 words, in the order of driver/galaxy.c's Params)
```

The driver repeats the game's start-up for sound with the game's functions: the root heaps, the game's heaps, the ARAM
manager (the game keeps its "ARAM" in MEM2) and the sound files. The game's audio system then starts. The driver takes
the system of the Wii Remote speaker out of it. That system sends the sounds of the speaker to the Wii Remotes. The
player has no Wii Remotes. The audio system turns its sounds down while the video interface reports a dimmed screen. The
driver therefore sets the screen-saver threshold of the interface to the value that VIInit in the SDK sets. The driver
then sets the volumes that the game sets as each scene starts. The audio system loads one wave group itself. The game's
scene manager then loads the wave groups that the game loads before its first scene. Then the driver loads the listed
wave groups and starts the sound. Music starts in the game's BGM manager. The manager sets each track of a piece to the
first state of the piece from a table in the game's code. Other sounds start in the audio system. The game starts its
sound effects through sound objects. A sound object writes the low-pass cutoff of the effect to port 0xa of its track:
127 unless the sound table marks the effect for the filter of the stage. The driver writes the port with the game's
function. The `.miniwsf` of a Luigi variant sets the Luigi word of the profile to 1. The driver then puts the game's
scene manager in Luigi mode before it starts the sound. As the audio system then starts one of the player's voices, it
writes 20 to port 0xc of the voice. The game does the same when the player plays as Luigi.

A later state of a piece, such as the Star Ball's speeds or Bowser's escape, is a variant of the piece. Its `.miniwsf`
sets the last six words of the profile (`PieceState` in driver/galaxy_state.h): the number of the state, a tempo ratio,
a pitch ratio, the children of track 0 that take the pitch, a child that plays quieter and the volume of that child.
Once the piece has started, the driver sets the state of the stage music with the game's `MR::setStageBGMState`, with no
fade. The game's table of states then sets the children of track 0. The driver writes the tempo ratio to the tempo
manager of the sound and sets the pitch ratio of each listed child with the game's `JAISoundParamsMove::movePitch`. In
Super Mario Galaxy 2, the quiet child gets its volume through the stage music, with the game's function. The game moves
the tempo and the pitch over 10 and 30 frames, and the children over up to 180 frames. A variant starts in the state.

The driver calls the audio frame process once a frame and sleeps for a frame between calls. On an error, the low byte of
the status names the step: 1 the header of the block, 2 the game's heaps, 4 the sound files, 5 the audio system, 6 the
wave groups, 7 the start of the sound. Each of the three waits of step 6 gives up after 600 frames.

### Super Mario Galaxy 2's driver (version 2)

Game-mode rips of Super Mario Galaxy 2 contain a third driver for JAudio2, `driver/galaxy2.c`. It loads at the same
address. The first 0x118 bytes of its block match those of the other two blocks. The profile follows:

```
0x118  u32  time-base ticks in one frame of the game (1,012,500: 60 Hz)
0x11C  ...  the sizes that the game's start-up gives, the game's number for the disc's language, and the addresses and
            offsets of the game's functions and variables (58 words, in the order of driver/galaxy2.c's Params)
```

The game's sound code is the same as Super Mario Galaxy's. Its start-up for sound differs. Super Mario Galaxy 2 loads
its files through a file loader: a thread that reads files and mounts archives on request. The driver starts the loader.
Then the game's audio wrapper requests the sound files from the loader and creates the audio system. The game's start-up
makes the same calls. The game's file functions look for a translated file first. They add the folder of the game's
language to each path. The language comes from an object that the system object of the game contains. The driver creates
stand-ins for the two objects. The stand-ins contain only the language of the region of the disc and the audio wrapper.
Like the driver of Super Mario Galaxy, the driver takes the system of the Wii Remote speaker out of the audio system.
The driver also sets the screen-saver threshold to the value that VIInit sets, and it sets the volumes that the game
sets as each scene starts. The audio system loads one wave group itself. The driver then has the audio system read three
of its tables: the parameters of the music, the pieces that play a stream together with a sequence, and the music of the
stages. The game reads them while it loads more waves at start-up. Those waves belong to the sounds that the particle
effects of the game's stationed stages play. The driver loads none of them. It loads the listed wave groups and starts
the sound the way the driver of Super Mario Galaxy does, and it sets a later state of a piece the same way. On an error,
the low byte of the status names the step: 1 the header of the block, 2 the game's heaps, 4 the stand-ins, 5 the audio
system, 6 the wave groups, 7 the start of the sound. Each of step 6's two waits gives up after 600 frames.

### SSD's driver (version 3)

Game-mode rips of WiiWare titles whose sound library is SSD contain the driver `driver/ssd.c`: Line Attack Heroes and
the three Pokémon Fushigi no Dungeon WiiWare games. SSD is a sequencer that plays DSE files (`smdb` songs and `swdb`
wave banks) on AX. Such a set boots as a title, with a process descriptor of version 2. The driver loads at the same
address, and its block has the same place and magic. Its version is 3. Players of WSF 1.13.0 and older refuse such a set
at its process descriptor, with "process descriptor version 2; this player supports version 1". The block:

```
0x00   u32  magic "WSFD"
0x04   u32  version (3)
0x08   u32  status: the same as version 1's
0x0C   32   the path of the song's file in the set, with its NUL
0x2C   16   SSD's sequence parameters at the song's start: four words, as the title passes them
0x3C   u32  the number of wave banks to load, at most 4
0x40   128  the paths of the wave banks' files in the set, 32 bytes each, in the order of loading
0xC0   ...  the title's content of game files, the addresses of the title's functions and the values that the title
            passes to them (24 words), the title's calls of SSD before its music (a count in the last of the 24 words,
            then 8 calls of 5 words: the function, three arguments and a mask of the arguments passed by pointer), and
            SSD's functions for the song (6 words), in the order of driver/ssd.c's Params
```

A `.miniwsf` patches the song's path and its start (a 48-byte `MEM` chunk at 0x8170001C). The set's `FILE` chunks form
the U8 archive that every content of the title reads (see "The emulated system"). The driver repeats what the title does
for sound with the title's functions: it starts the audio interface and AX with the title's arguments, opens the title's
content of game files with the CNT library, and starts SSD with the title's start-up settings: its heap, and its main
thread and its voices where the title sets them. It then makes the title's calls of SSD that come before the music: the
output mode, the effect on the aux bus, the volumes of the output groups and the pause mask. It reads each wave bank and
the song whole through CNT, adds them to SSD and starts the song with the title's parameters. The title's loaders above
SSD don't run: they only read files. AXFX allocates the effect's buffers through the driver, from the OS arena. SSD's
thread plays the song, and a frame callback of the driver sets the status to 2 when the song has stopped. On an error,
the low byte of the status names the step: 1 the header of the block, 2 the content's handle, 3 SSD's start-up, 4 a wave
bank, 5 the song, 6 the start of the song, 7 an allocation that would reach the driver at 0x81700000.

## Tags

The standard PSF tags apply: `title`, `artist`, `game`, `year`, `genre`, `comment`, `copyright`, `length`, `fade`,
`volume`, `_lib`, `_libN`. `wsfby` credits the ripper. The ripper also writes `wsf_sound` with the label of the sound in
the sound archive. For sounds that play together, the tag lists the label of each sound, separated by commas. The ripper
writes `wsf_mode` (`game` or `archive`) so that players and listeners can tell the modes apart.

Three tags arrange a sequence in archive mode. A game can do the same through the handle of the sound. For sounds that
play together, each tag applies to every sound. A game may play one sequence in several arrangements: with some of its
tracks, at another tempo, or with variables that change what it plays. Each arrangement then rips as a separate file. In
archive mode, a player applies the tags after it sets up the sequence and before its first tick. A player ignores a tag
that's malformed or out of range. The other two tags still apply. Game mode ignores all three.

- `wsf_tracks` lists the tracks that play. A player sets the track volume of every other track to 0. Such a track still
  runs. Its notes take voices, and its commands change the variables that other tracks read. The tag replaces the tracks
  that the archive descriptor lists for the sound (see "Tracks that the game silences"). The value is one or more track
  numbers from 0 to 15 and ranges such as `8-14`, separated by commas or white space. Each number is decimal.
- `wsf_tempo` multiplies the tempo of the sequence. The pitch stays the same. The value is a decimal number from 0.25 to
  4, such as `1.1` or `0.9`. A player rounds it to single precision.
- `wsf_var` sets sequence variables. Some sequences play nothing until the game sets one of their variables. The value
  is one or more assignments `N=V`, separated by commas or white space. Line breaks count as white space. A tag on
  several lines therefore works too. N is 0 to 15 for the player variables of the sound, and 16 to 31 for the global
  variables (global variable N − 16). V is −32,768 to 32,767. Each number is decimal, or hex with a `0x` prefix, and may
  have a minus sign. A later assignment to the same variable wins. A player ignores the whole tag if any part of it is
  malformed or out of range.

The ripper also writes `loop_start` and `loop_length` for a sequence that loops: the time to the start of the loop and
the length of one pass. `length` is then `loop_start` plus two passes. A loop that starts before the first sound has
`loop_start=0:00.000` and its whole pass in `loop_length`, and `length` is shorter than two passes. A player can play
another number of passes from these tags. A player that doesn't read them plays the file as `length` and `fade` say.
A sequence whose tracks loop at different lengths, a held sequence and a sequence at the limit get neither tag.

`length`, `loop_start`, `loop_length` and `fade` count time at the output rate of 32,000 Hz. `length` and `loop_start`
count from the first sound: the first sample that isn't 0 on either channel of what the player renders. A player plays
`length` × 32,000 stereo samples from the first sound before the fade.

## Ripping

`wsfrip` builds sets from a Wii disc image, an extracted disc, an unpacked title (see "WiiWare titles") or a sound
archive (`.brsar`). The game partition of the image must be stored decrypted. NKit, RVZ and WIA images store it that
way. An encrypted partition is rejected. `wsfrip --list` shows a game's sound archives. A game with a driver profile is
ripped in game mode. Anything else is ripped in archive mode. `--mode` overrides the choice. A game without a sound
archive of NW4R SND, a start-up archive of JAudio2 or a song of SSD contains nothing that WSF rips. `wsfrip` stops with
an error for it.
`wsfrip --list` says the same. The rips go in a folder next to the input. The folder has the input's name with `_wsf`
added. `-o` names another folder instead. Each sound archive of a game gets a separate folder there, with the name of
the archive. Where two archives of a game have the same name, their folder names start with the names of their parent
folders on the disc. As many parent folders are added as it takes to tell the archives apart: `Sound/BGM/sound.brsar`
and `Sound/SE/sound.brsar` go in `BGM_sound` and `SE_sound`.

Some games keep a sound archive inside an archive of CRI Middleware's file system, a CPK (`.cpk`). The ripper also reads
the sound archives in a game's CPK archives. A CPK may compress a file with CRILAYLA. The ripper decompresses such a
sound archive. A sound archive inside a CPK has the path of the CPK, a slash and its path in the CPK, such as
`data.cpk/SOUND/music.brsar`. `--archive` takes that path. A CPK that lists its files by ID only, without a table of
names, isn't read.

An earlier rip may have left a `.wsflib` of the same name with other contents. That rip may have taken other sounds or
used the other mode. The new `.wsflib` then gets the next free name, such as `<name>_2.wsflib`. The earlier `.wsflib`
stays as it was. A new `.miniwsf` replaces an earlier one of the same name. The other earlier `.miniwsf` files still
play. A `.wsflib` that no `.miniwsf` names any more stays in the folder too. To replace earlier rips, rip into an empty
folder or delete the earlier rips first.

`wsfrip` refuses to write a `.wsflib` whose program would be over 1 GiB. The message states the size of the program. In
archive mode and in game mode for JAudio, a rip of fewer sounds, such as with `--bgm` or `--only`, makes a smaller
library. A game-mode library for NW4R SND keeps the size of the sound archive (see "Game mode"). For an archive over 1
GiB, `--mode archive` rips only the data that the sequences play.

`--only` selects the sequences whose labels match a regular expression. `--bgm` selects the music. The music is the
sequences whose labels contain BGM, in any case, and those that play on a music player. A music player has BGM, MUSIC,
SONG or FANFARE among the words of its name separated by underscores, and not SE. Digits may follow the word. Games name
their players more consistently than their music. The players therefore find music whose labels don't say what it is.
Given both options, `wsfrip` rips the music whose labels match.

The ripper lists and skips the sequences that make no sound. Some have a volume of 0 in the archive. The sound library
multiplies everything that a sound plays by that volume. The game can't make them heard. The length analysis (see "Game
mode") finds the others. Those are placeholders, sequences that only set variables for the game, muted copies of other
sounds, and sequences that play only on paths that depend on what the game sets or on random numbers. A rip always takes
one path. On that path they make no sound. In archive mode, `--var` can set the variables that such a sequence waits for
(see "Tags"). `--no-length` leaves out the analysis. Then only the sequences at a volume of 0 are skipped.

### Game mode

The `.wsflib` contains:

- the sections of the game's `main.dol`, with `main` patched to branch to the driver;
- the driver and its parameter block with the game profile and the archive's path;
- the disc header (`sys/boot.bin`) and the sound archive, as `FILE` chunks;
- a process descriptor.

In the archive that the `.wsflib` contains, the `FILE` block keeps only the data that the driver loads for the ripped
sequences. The driver reads the archive's header and its `INFO` block. For each sequence, the driver then loads the
groups that contain the sequence and its bank: their files and their wave data. The sound library rounds the last read
of a group's data up to a multiple of 32 bytes. The archive keeps those bytes too. The rest of the `FILE` block is
zeros. The archive keeps its size and its layout. The game reads the same bytes in the same places as from the whole
archive. The zeros compress well. The `.wsflib` file therefore shrinks. Its program keeps the size of the archive. A
group of no bytes would make the sound library read on to the end of the archive. If the driver loads one, the archive
stays whole. The format doesn't change. Players that play earlier game-mode rips play these too. Rips made with 1.6.1
and older contain the whole archive.

A game can play a piece with other tracks in another state (see "Tracks that the game silences"). The profile then lists
the variants of the piece. As in archive mode, the piece rips once as the game starts it, and once more in each variant
(see "Archive mode" below). In game mode, a variant sets only the tracks that play. Its `.miniwsf` passes those tracks
to the driver. The driver silences the others as the sound starts. Game mode leaves out a variant with effects, sends, a
tempo or variables.

Each `.miniwsf` selects one sequence. The length of the sequence comes from playing it on WSF's model of the sound
player (see "Archive mode") with the game's effects. A looping sequence gets two loops plus a 7-second fade, and the
loop tags. A sequence that ends gets its length at its last sound and a 1-second fade. The output of the effects counts
as sound. The analysis waits for a second without sound before it ends a sequence with effects. A delay's echo can come
back after a quiet gap. Any silence before the sequence ends is cut. Music plays on to 3,600 seconds: a loop longer than
10 minutes still gets two loops and the fade. A sound effect stops at 600 seconds. A sequence still playing at its limit
gets a length of 600 seconds and the fade, and the ripper prints a warning. Sound means a sample louder than 8 of 32,767
(-72 dB).

A note of 9,600 ticks or more (200 beats at the default timebase) is a held note. A sound that plays until the game
stops it sets such lengths on its notes. The game then stops the sound first.

A sequence loops when its main track jumps back to a command it has already played, or reaches the end of a loop that
repeats forever. A jump back inside a subroutine doesn't count. The exception is a subroutine that the track can't leave
while it holds a held note or a note of length 0 on a looping wave at its sustain level. The pass of a track is what the
track plays from the command it jumps back to until the jump. A pass of an outer loop includes the passes of the loops
inside it. A pass changes the sound when the track plays a note, changes a setting of the track or the player, or opens
a track. A tie that continues a note at the same key and velocity changes nothing. A pass that changes nothing is idle.
A track that only polls or counts a variable makes idle passes. An idle pass is never a loop. Any other pass of the
first track is a loop. A pass of a later track is a loop if the track played a note during it and is the main track. A
pass that played no note is a loop too while the track holds a held note or a note of length 0 on a looping wave at its
sustain level and every other track still playing rests. A track rests when it will never continue, or when its last
pass was idle and it has changed nothing since. A track is the main track when no earlier track still playing has loops
that would count. The loops of the first track count unless its last pass was idle. The loops of a later track count
only if its last pass played a note and wasn't idle. A track that will never continue has no more loops. It waits
forever, waits out a held note, or waits for its notes to end while one of them never will: a note of length 0 on a
looping wave. Two loops count together only if they come from the same track and go back to the same command. A loop of
another track, or one that goes back elsewhere, starts the count again. Loops that go round before the first sound don't
count. A track may change a value over and over while a note fades in, or before another track starts. A loop that
completed without a sound ends the sequence at its last sound instead. After the second loop of the main track, the fade
waits for the other tracks. Each other track still playing must have made two passes that changed the sound. A track
whose last pass was idle, that waits forever or that plays at a volume of 0 doesn't hold the fade back. The fade starts
where the last of them loops. A track that loops at another length than the main track then plays its second pass in
full. A track can also repeat its part in a counted loop that lasts longer than the limit of the analysis, 600 seconds,
such as 127 passes of the whole piece. When the analysis reaches the limit with tracks in counted loops, it plays the
sequence again with the outermost counted loop of each such track endless. The passes of those loops then count as
loops. A track can also play its part without a loop while another track opens it again in every loop. Each time such a
track starts its part again after an open, it makes a pass that changed the sound. The first open isn't a pass. An open
keeps the wait of the track. The pass then comes when that wait runs out. Two opens during one wait make one pass.

A track can't change the sound while its notes sound in four cases: when it waits for its notes of length 0 to end (on
looping waves, they never do), when it waits out a held note, when it waits forever, and when it makes still passes
while none of its notes has length left to run out. A length taken from a variable left at its default of -1 makes a
track wait forever. A still pass is idle and draws no random number. It also leaves every variable that a track reads
with the value that the pass before left. When no track can change the sound, or the tempo is 0, the sequence becomes
steady once nothing else changes: no note's envelope is in its attack, hold, decay or release, no track's volume or pan
is moving, and no wave starts or stops. A steady sequence loops when every running wave has looped twice since the sound
last changed. A steady sequence that has made no sound since then ended at its last sound instead. If no track will
change the sound before the game stops the sequence, the sequence has ended when its last note has. A track that makes
still passes with notes in them will still change the sound. Once its notes end, its next pass starts a new one.

A sequence that stays busy without a sound for 180 seconds ended where it fell silent. An example is one whose music has
ended while a track that plays no notes runs on. The ripper skips a sequence that never makes a sound. For a game whose
AX microcode rejects the model's command lists, the model plays the sequence without the DSP. In place of the microcode,
it follows the position of each voice. A wave that doesn't loop then ends when it would on the DSP. Without the DSP, a
note in use counts as sound.

Game profiles (function addresses) are specific to each game and version. They're matched by game ID and the SHA-1 of
`main.dol`. Version 1 supports Wii Sports and Wii Play (both USA, revision 1), and WarioWare: Smooth Moves, Mario Kart
Wii, Wii Music and Animal Crossing: City Folk (all USA). The driver loads the group of the archive that contains the
sequence of a sound. It also loads the group with the bank of the sound when that's another group. The last group in the
table of the archive contains the files that no other group contains. That group can't be loaded. A sound whose sequence
or bank only that group contains is skipped.

A profile also contains a signature of each of its functions but `main`. A signature is the function's length up to its
first `blr`, its first word and an FNV-1a hash of its words. In each word, the fields that the linker fills in are
cleared: branch targets, and the immediates of `addis` and of the loads, stores and adds that don't address the stack.
Another release or revision of a game may link the same functions at other addresses. Its game ID starts with the same
three characters. For such a `main.dol`, the ripper looks for the functions of the profile of that game by their
signatures. It then derives a profile from the addresses it finds. A function that matches in several places takes the
offset of the nearest function that matched in one. A release's `main` can differ from the USA one. The ripper takes it
from the start-up code instead: `__start` calls `main` and then branches to `exit`. In the library builds from 2008,
`SoundArchivePlayer::Setup` first checks the flag of the sound system. The driver sets that flag. For such a build, the
ripper takes the address of the flag from the code of `Setup` that it found. `Setup` calls a function that reads the
flag relative to `r13`, and the start-up code sets `r13`.

An effect profile is derived the same way, from signatures of the functions that the driver calls for the effects. A
function that matches in several places may be in a library where no other function of the profile matches in one. The
profile then names an anchor in that library: a function that matches in one place. The driver doesn't call the anchors.
A loose `main.dol` has no game ID. It gets only a profile made for it.

### Game mode for JAudio2 games

Only game mode plays JAudio2. wsfrip refuses a JAudio2 game that has no driver profile, and it refuses `--mode archive`
and `--archive` for every JAudio2 game. wsfrip takes a disc as a JAudio2 game when the disc has a JAudio2 profile. A
disc that contains a start-up archive and has no profile for NW4R SND counts as a JAudio2 game too. The sound archives
of NW4R SND on the disc, such as the archive of the Home Button menu, aren't ripped then.

wsfrip finds the start-up archive (`.baa`) of a JAudio2 game and the RARC archives beside it by their headers. A `.szs`
file that contains a start-up archive compressed with Yaz0 counts too. A profile can name the sound files in place of
the RARC archives. The profile of New Play Control! Donkey Kong Jungle Beat names the game's sequence archive, chord
archive and chord database. Super Mario Galaxy's profile names the game's sequence archive, chord archive, music-effect
archive and remix archive. Super Mario Galaxy 2's profile names those four and five more. The game's audio wrapper also
requests the sounds of the Wii Remote speaker and a table of instrument lists. The driver has the audio system read
three tables of music. The `.wsflib` contains these files as `FILE` chunks. It also contains the AW files of the wave
groups that the game's audio set-up loads, and those of every group that a ripped sound plays. The wave systems of the
archive name the AW files. Each sound first plays with only the groups of the set-up loaded. The waves that its notes
look up determine its groups. A `.miniwsf` loads at most 64 groups. If a sound can't start with its groups loaded, the
ripper lists it and skips it. The groups may not fit in the game's wave memory beside the groups of the set-up. The
length analysis finds such a sound. `--no-length` leaves out that check too. The ripper then keeps every sound.

The length comes from playing the sound with its groups while the game's sequence parser is watched. A track that jumps
back to a command it has played, twice to the same command, makes the sound loop. A looping sound gets two loops plus a
7-second fade, and the loop tags. A sound that ends gets its length at its last sound and a 1-second fade. One that
stays busy without a sound for 180 seconds ended at its last sound. The limit is 600 seconds for a sound effect and
3,600 seconds for music. A sound at its limit gets 600 seconds and the fade. `--bgm` picks the sounds whose labels
contain BGM, or those of a section that the name table of the archive calls BGM.

### Game mode for Jac games

An early JAudio1, such as the one in New Play Control! Pikmin, has no sound table. The game calls the sound library
through C functions (Jac, Jaf, Jaq and Jam). Only game mode plays such a game. The game's profile names the bank file
and the sequence archive on the disc and contains the address of the sequence index in `main.dol`. The bank file
contains the instrument banks and the wave systems. The number of each wave system is its place in the list of the file.
The index is a BARC: a 32-byte header, then a 32-byte entry for each file of the sequence archive. An entry contains the
name of the file in up to 14 bytes, and its offset and size in the archive at 0x18 and 0x1C. Files 0 and 1 are the
sequence of the sound effects and the events of the system. The other files that aren't empty are pieces of music. The
ID of a piece is 0x80000000 | the number of the file. The label of the piece is the name of the file without the
extension. A piece plays group 0 of the wave system with the number of the piece.

A profile can name one piece that plays in parts. The profile then lists the parts that the game plays: the number of
each part and the wave group that the game loads for the part. The parts of that piece are ripped in its place. The
label of a part adds `-` and the number of the part to the label of the piece. The ID of a part is the ID of the piece |
the number of the part << 8. The `.wsflib` contains the bank file, the sequence archive and the AW files of the groups
that the sound library loads at start-up and that a ripped sound plays. Every piece and part is music for `--bgm`. The
length analysis watches the loop over a track's commands and the jump command. The parent and the children of a track
make up the tracks of the sound. The rules for the length of a sound are those for JAudio2.

A profile can also contain the game's catalogue of sound effects in `main.dol`. A row of the catalogue contains the
number of an effect, its name and how the game starts it: as an effect of the system, as one of the player, or as an
action of an event of a type. A table contains the first entry of each event type in a table of actions. The entry of an
action names the effect that it plays. The effects follow the pieces. The ID of an effect is 0x80000000 | the kind <<
24 | the number << 8 | the file that plays it. The kind is 1 for the system, 2 for the player, 3 for an event and 4 for
the formation. The number of an event is its type << 12 | the action. The file is 0, the effects sequence, or 1 for the
effect of an event. The name in the catalogue labels an effect. Actions of events of different types can play the same
effect. The first row that plays an effect names it. The game creates an event of one type with an effect that sounds at
once. A rip plays the effects of that type on an event of a quiet type, by the same entry of the table of actions. The
profile also lists the effects that the game's code plays itself, labelled by their kind and number in hexadecimal
(`system-19`, `player-800c`), and the sound of the formation (`formation`). It leaves out the effects of the catalogue
that play no sequence. Every effect plays the wave groups that the game loads for its effects.

### Game mode for New Play Control! Pikmin 2

The game's sound library is a later JAudio1. Its start-up archive (`PSound.aaf`) contains the sound table, the
instrument banks and the wave systems. The profile names the game's sound files: the start-up archive, the sequence
archive, the archives of the conductors and the key, and the lists of music and track maps that the sound layer reads.
The `.wsflib` contains them as `FILE` chunks, with the AW files of the groups of the global scene and of every group
that a ripped sound plays. The game's name table (`PSound.asn`) names the sounds.

The game's sound layer starts a piece of music by the file name of the sequence. The sounds of the rips are the game's
48 pieces of music, their variants and the effects of the sound table. The pieces are the files of the sequence archive
other than the effects sequence. The sequences of the sound table aren't ripped: the sound layer supplies their data,
and the pieces take their place. A piece plays group 0 and the group of the scene in which the game plays it. Wave
discovery finds the groups of the 14 pieces that the game never plays. A cave's piece plays with the first conductor of
its family. Each other conductor that the game's lists of cave floors name gets a variant of its piece, with the group
that the name of the conductor encodes. A boss's music starts at the part at which the boss starts it. Each other part
gets a variant that starts there. l_boss has no variant at part 0, where a track jumps to itself without end. The game
plays tracks 10 and 11 of l_boss in full. Its directors mute tracks 14 and 15 until the fight turns them on, and the
rips keep them muted. Track 15 contains notes only in parts 4 and 11. It plays while a captain stands within 300 units
of the boss. Those two parts get another variant each, with the track on. The label of a variant is the name of its
conductor without the extension, or the name of the piece, a hyphen and the number of the part, with `-near` for a
variant with track 15 on. An effect plays with the groups of the global scene. An effect without a name is labelled
`se<category>-<index>`. `--bgm` picks the pieces and their variants.

Three effects play only some of the times that the game starts them: `PSSE_EN_FROG_VOICE`, `PSSE_EN_OOPAN_BOUND2` and
`PSSE_EN_OOPAN_VOICE_DOWN`. Each one draws a random number and ends at once on some draws. The generator of the sound
library starts from the same state at each boot. From that state, the first draw ends all three. Before a rip of one of
them starts, the driver draws the numbers that come before the first draw on which it plays: 3 for `PSSE_EN_FROG_VOICE`,
and 1 for each of the other two. Each of the three plays the same sound on every draw that doesn't end it. The profile
lists the counts (`JAudioProfile::random_starts`).

The length analysis is the one for JAudio2, with the rules of JAudio1's sequence parser. A cave's piece never repeats:
its conductor picks the phrases at random. The polls of the game in the root track hold back every loop, and the piece
plays to the limit.

### Game mode for SSD titles

Only game mode plays SSD. A title whose files contain songs of SSD (`smdb` files, the big-endian DSE of the Wii) rips
with SSD's driver (see "SSD's driver (version 3)"). Four titles have a driver profile: Line Attack Heroes and the three
Pokémon Fushigi no Dungeon WiiWare games. The profiles of Line Attack Heroes and of Ikuzo! Arashi no Bōkendan come from
their code. The profiles of Mezase! Hikari no Bōkendan and Susume! Honō no Bōkendan come from Arashi no Bōkendan's, by
the signatures of its functions, as for another release of a game (see "Game mode"). The profile names the two titles by
their game IDs. The signatures of the functions that start SSD and its songs keep the constants that `li` loads. A
derived title's functions are therefore found only where its code makes the same calls. The values that each title
passes SSD come from ntdlib's setup of the title (`rvl/snd/ssd_setups.h`), found by the SHA-1 of its main program. The
length analysis plays each song on as many voices as the setup gives SSD, from the setup's start. `wsfrip` stops with an
error for an SSD title without a profile, and for `--mode archive`, `--archive` and the options of archive mode.

The ripper finds the title's DSE files by their headers: `smdb` songs, `swdb` wave banks and `sedb` effect banks. The
titles keep them inside packs. The ripper reads the packs and decompresses the files in them. Each song gets the wave
banks that SSD loads for it. Every song is music, and `--bgm` selects them all. `--only` matches the name of the song's
file without its extension. The effect banks aren't ripped.

The `.wsflib` contains the title's main program with `main` patched, the driver with the profile, and a process
descriptor of version 2. The wave banks and every song of the rip are `FILE` chunks. A `FILE` chunk's path is the file's
name, without its folders. A `.miniwsf` names its song and the values that the title passes as it starts a song: the
flags 0x104 and a volume of 127 with no fade (126 in Line Attack Heroes). `title` and `wsf_sound` are the name of the
song's file without its extension.

SSD runs one tick in each AX frame of 3 ms. ntdlib's model of DSE plays each song on SSD's rules, a tick to a frame, and
decides whether it loops, ends or never sounds. It gives a loop's pass. The player then plays the song's rip. Its output
gives the first sound, and the last sound of a song that ends. A loop gets two passes from the first sound and a 7 s
fade. A song that ends gets its length at its last sound and a 1 s fade. A song that never sounds is listed and
skipped.

### Archive mode

The `.wsflib` contains the sound archive and AX's microcode as `FILE` chunks. It also contains an archive descriptor.
Each `.miniwsf` selects one sequence with a `SND ` chunk, or the sequences of a piece that plays as several (see below).
Lengths come from the same analysis as in game mode.

A piece whose channels are four sequences with the labels of Mega Man 9's music rips as one `.miniwsf` (see "Sounds
that play together"). The four labels are one name followed by `_S1`, `_S2`, `_TR` and `_NO`. The `.miniwsf` lists the
four sounds in that order. Its title is the name, and its file has the number of the `_S1` sequence. `--only` picks such
a piece by its name or by any of the four labels. `--bgm` picks it when any of the four is music. The length analysis
measures each of the four alone, with the effects of the first. The piece gets the latest end of the four, and a fade
when any of them loops. A sequence that never makes a sound doesn't count. A piece is skipped when none of its
sequences makes a sound, or when the data of one isn't in the archive. A set with such a piece gets version 2 of the
archive descriptor. Players of WSF 1.5.0 and older refuse it.

The pieces of the Forecast Channel and the News Channel come from a table of labels in the ripper. Each row contains the
name of a piece, its base and its layer. A row without a layer makes a piece of the base alone. An archive makes the
pieces whose labels it contains. A sequence can be in more than one piece. Each base is in two. A sequence that is in a
piece makes no rip of its own. The rips of the pieces go in the order of their first sounds. Rips with the same first
sound keep table order. `--only` and `--bgm` pick these pieces as they pick Mega Man 9's.

A game can play a piece in other states: the Photo Channel 1.1's moods, the Mii Channel's scenes and the states of Wii
Music's main menu. The profile then lists the variants of the piece. The piece rips once as the game starts it, and once
more in each variant. The name of a variant follows the label in the title and the file name of the rip. The text of
`--suffix` follows the name of the variant. A variant can have effects, sends and an arrangement. The length analysis
plays each rip with the effects of its variant and in its arrangement. The `.miniwsf` of a variant with effects or sends
contains an archive descriptor with them. The mood effect requires version 3 (see "Archive descriptor"). The arrangement
of a variant goes in the tags of its rip: `wsf_tracks`, and `wsf_tempo` and `wsf_var` where the arrangement sets them.
The tracks of the variant replace those that the profile lists for the piece (see "Tracks that the game silences").
`--tracks`, `--tempo` and `--var` set the arrangement of every rip. The ripper then leaves out the variants that have
an arrangement.

The archive in the `.wsflib` contains only the data that the ripped sequences play: the file of each sequence, and the
file and wave data of its bank. The archive of a game can contain hundreds of megabytes of sound effects and voices that
a rip of its music doesn't play. The header, the `SYMB` block and the `INFO` block of the archive keep their sizes. The
`FILE` block contains the kept files group by group. Each starts at a multiple of 32 bytes. A file that several groups
contain is kept once: the first copy in its list of places that is inside the archive. Banks in a group often share a
wave archive, and the new archive then contains one copy of it. The groups and items of the `INFO` block record the new
places. The other items start at the end of the archive. The ripper reads each kept file back from the new archive and
checks that it's the same. The archive keeps RSAR's format. Players older than 1.4.1 play it too. Rips made with 1.2.0
to 1.4.0 keep the layout of the whole archive. Zeros take the place of the data that they don't play.

A sound archive doesn't contain AX's microcode. For a game, the ripper takes the microcode from the game's `main.dol`.
For a loose `.brsar`, it takes the microcode from the `main.dol` that `--microcode` names or that's given with the
archive. Otherwise it uses a `main.dol` in the folder of the archive. `--microcode` also takes the game's extracted disc
or unpacked title. The ripper then uses the disc's `main.dol` or the title's main program. A `main.dol` compressed with
the SDK's CX library is decompressed first (see "WiiWare titles"). The ripper takes the build of NW4R SND from the same
`main.dol`. The model plays the archive as that build would. A loose `.brsar` therefore requires the `main.dol` of the
game it comes from. With another game's `main.dol`, a rip can sound different. The ripper prints a notice that archive
mode uses WSF's model of the sound player in the SDK. On a loose `.brsar`, the notice also says that a game with a
driver profile gives exact rips when the game itself is ripped. On a game with a profile, it says to leave out
`--mode archive`. Sequences whose data isn't all in the archive are listed and skipped. Wave sounds aren't ripped.

`--tracks`, `--tempo` and `--var` rip the sequences in an arrangement (see "Tags"). `wsfrip` writes them as the tags
`wsf_tracks`, `wsf_tempo` and `wsf_var`. `--var` can be given more than once. The length analysis plays the arrangement
too. `--tracks` replaces the tracks that the game plays of a sound (see "Tracks that the game silences"). The tracks
that the game plays go in the archive descriptor rather than a tag. `--suffix` adds a text to the title and the file
name of each rip. Rips of one sound in several arrangements can then share a folder and its `.wsflib`. In the file name,
spaces and punctuation in the text become underscores. The same happens to the spaces and punctuation of a label. The
four options work in archive mode only. On a game with a driver profile, they require `--mode archive`.

Tags written by `wsfrip`: `title` (the label of the sound or the name of the piece, the name of a variant and the text
of `--suffix`), `wsf_sound` (the label of the sound, or the labels of the piece separated by commas), `game`, `length`
and `fade`, `loop_start` and `loop_length` for a loop, `wsf_mode`, `wsfby`, `utf8=1`, and optionally `wsf_tracks`,
`wsf_tempo`, `wsf_var`, `artist`, `year` and `copyright`.

`game` is the text of `--game`, or else the title in the disc header or in the banner of a title. The rips of a loose
sound archive take the file name of the archive without the extension. `artist`, `year` and `copyright` come only from
the options. No tag value comes from a table in the code of the ripper. Whoever makes a set adds the other tags by hand.

### WiiWare titles

`wsfrip` rips a WiiWare game, or another title for the Wii's NAND, from a folder with the title's TMD and its decrypted
contents. The TMD is the file in the folder whose name ends in `.tmd`. A WAD unpacker that decrypts the contents writes
such a folder. The NAND of a Wii keeps the TMD (`title.tmd`) and the contents of each installed title in one:
`title/<the title ID's first 8 hex digits>/<its last 8>/content`. WiiWare games are under `title/00010001`. Channels are
under `title/00010002`. A WAD contains the contents encrypted, and `wsfrip` rejects it.

The file of each content is named after 8 hex digits, with the extension `.app`. A WAD unpacker names a content after
its index in the TMD. The NAND names it after its content ID. The ripper uses the naming under which more files contain
their contents. A file contains its content when it has the size and the SHA-1 in the TMD. Up to 63 bytes of padding may
follow. A file that doesn't contain its content is rejected as encrypted or damaged. The folder may leave out contents.
The NAND keeps the shared contents of a title, such as the files of the Home Button menu, in another folder.

A title may compress a content with the SDK's CX library: LZ77 (type 0x10) or LZ77 with longer copies (type 0x11). The
ripper decompresses such contents. Every title but the System Menu boots the SDK's NAND Boot Program. That program loads
the title's main program from content 1. A compressed main program is decompressed first. The ripper does the same. AX's
microcode and the build of NW4R SND come from the main program. For a disc, they come from its `main.dol`. A title
whose content 1 isn't a DOL boots its main program itself. The boot content is then the main program. A title has no
file named `main.dol`. A sound archive taken out of a title therefore rips with the title's folder, or the title's main
program, given with `--microcode`.

The ripper reads the title's U8 archives: the contents that are U8 archives, compressed or not. Their files make one
tree, like a disc's files. When two archives contain a file at the same path, the files of each archive go in a folder
named after its content instead, such as `content5` for content 5. A sound archive that the title stores compressed is
decompressed: with LZ77, or with Huffman coding of bytes (type 0x28). The sound archives of the Home Button menu are
compressed with Huffman coding. Archives inside the archives aren't read.

The game ID is the last 4 bytes of the title ID, read as characters. The title is the English name in the banner,
content 0. The name has two lines, and the title joins them with one space. Without an English name in a banner, the
title is the game ID. `wsfrip` rips a title in archive mode, apart from a title whose music plays on SSD (see "Game mode
for SSD titles"). The format boots a title in game mode with a process descriptor of version 2.

## Copyright

A `.wsflib` contains copyrighted game code and data, including the game's DSP program in both modes. Rips are for
personal use.
