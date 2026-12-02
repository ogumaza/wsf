// SPDX-License-Identifier: MIT

/*
 * WSF guest driver for titles whose sound library is SSD, a sequencer that plays DSE files on AX: Line Attack Heroes
 * and the three Pokémon Fushigi no Dungeon WiiWare games. It's compiled for Broadway and stored in every game-mode
 * .wsflib of such a title. The player boots the title's main program: the OS initialisation and the static
 * constructors. The rip patches the title's main to branch here.
 *
 * The driver then does what the title's start-up and sound layer do for one song, with the title's functions. The
 * profile in `driver_params` gives their addresses and the values that the title passes. The ripper fills it in. The
 * steps:
 *   1. the audio interface and AX, with the title's arguments, and AXFX's allocator;
 *   2. the CNT library and a handle on the title's content of game files;
 *   3. SSD's start-up settings and SSD's start-up, then the title's other calls of SSD before the music: volumes,
 *      the effect on the aux bus, the output mode;
 *   4. the wave banks and the song, each read whole through CNT and added to SSD;
 *   5. the song's start with the title's sequence parameters.
 * SSD's thread then plays the song. AX's frame interrupt wakes it. The driver's thread suspends itself. A frame
 * callback of the driver, called after SSD's, reports the end of the song.
 *
 * The title's loaders above SSD don't run: the pack manager of the Pokémon games and Line Attack Heroes' sound
 * manager. They only read files. AXFX allocates the effect's buffers through the driver's allocator, from the OS arena.
 * The title allocates them from the title's heaps. Where a buffer is doesn't change a sample.
 *
 * The block's version is 3. A player of WSF 1.13.0 or older refuses this driver's rips at their process descriptor,
 * whose version is 2.
 *
 * Build with driver/build.py (clang). The result is committed as src/rip/ssd_driver_blob.h. Building WSF itself
 * requires no PowerPC toolchain.
 */

#include "guest.h"

#define PARAMS_MAGIC 0x57534644u /* 'WSFD' */
#define PARAMS_VERSION 3u

/* The lengths of the paths in the block, with their NUL. */
#define PATH_SIZE 32u
#define MAX_BANKS 4u
#define MAX_CALLS 8u

/* The words of SSD's sequence parameters that a start passes. */
#define START_WORDS 4u

/* The room for SSD's start-up settings, a CNTHandle and a CNTFileInfo. Each is smaller. */
#define OBJECT_WORDS 64u

/* The low-memory word that contains the current thread (OSGetCurrentThread). */
#define CURRENT_THREAD 0x800000e4u

/* The alignment of the files and of every other allocation: a cache line, as DMA and AX require. */
#define ALIGN 32u

/* The top of the OS arena that the player sets: the driver's first byte. */
#define ARENA_TOP 0x81700000u

/* The step that the status reports when the OS arena has no room for an allocation. */
#define STEP_MEMORY 7u

/* A call of the title to an SSD function after SSD's start-up. Bit n of `pointers` passes arg n as a pointer to a byte
   with arg n's value: SSD's function that sets an aux effect reads its level that way. */
struct Call
{
    u32 function;
    u32 args[3];
    u32 pointers;
};

struct Params
{
    u32 magic;
    u32 version;
    u32 status;                   /* written by the driver */
    char song[PATH_SIZE];         /* the song's file in the set; patched by each .miniwsf */
    u32 start[START_WORDS];       /* SSD's sequence parameters at the song's start; patched by each .miniwsf */
    u32 bank_count;               /* the wave banks to load, at most MAX_BANKS */
    char banks[MAX_BANKS][PATH_SIZE]; /* their files in the set */
    u32 content;                  /* the title's content of game files, for CNTInitHandle */
    /* the title's start-up */
    u32 ai_init;              /* void AIInit(u8* stack) */
    u32 ax_init;              /* void AXInit(void), or void AXInitEx(u32 mode) */
    u32 ax_init_mode;         /* the mode that the title passes to AXInitEx, or 0 */
    u32 axfx_set_hooks;       /* void AXFXSetHooks(alloc, free) */
    u32 alloc;                /* void* OSAllocFromMEM1ArenaLo(u32 size, u32 align) */
    u32 suspend_thread;       /* s32 OSSuspendThread(OSThread*) */
    u32 ax_register_callback; /* AXUserCallback AXRegisterCallback(AXUserCallback) */
    /* the CNT library */
    u32 cnt_init;        /* void CNTInit(void) */
    u32 cnt_init_handle; /* s32 CNTInitHandle(s32 content, CNTHandle*, MEMAllocator*) */
    u32 cnt_open;        /* s32 CNTOpen(CNTHandle*, const char* path, CNTFileInfo*) */
    u32 cnt_read;        /* s32 CNTRead(CNTFileInfo*, void* buffer, u32 size) */
    u32 cnt_get_length;  /* u32 CNTGetLength(CNTFileInfo*) */
    /* SSD's start-up: functions of the start-up settings, then the start-up itself */
    u32 clear_settings;   /* void (settings*): clears them */
    u32 set_heap;         /* s32 (settings*, void* heap, u32 size) */
    u32 set_thread;       /* s32 (settings*, s32 mode, s32 priority), or 0 */
    u32 set_voices;       /* s32 (settings*, s32 first, s32 last), or 0 */
    u32 start_ssd;        /* s32 (settings*): 0 once SSD runs */
    u32 heap_size;        /* the heap that the title gives SSD */
    u32 thread_mode;      /* the main thread's mode and priority that the title gives SSD, with set_thread */
    u32 thread_priority;
    u32 voice_first; /* the voices that the title gives SSD, with set_voices */
    u32 voice_last;
    u32 call_count; /* the title's calls after SSD's start-up, at most MAX_CALLS, in its order */
    struct Call calls[MAX_CALLS];
    /* SSD's functions for the song */
    u32 add_bank;     /* s32 (void* bank, s32, s32): adds a wave bank; the title passes 0 and 0 */
    u32 add_song;     /* s32 (void* song): adds a song and returns its ID */
    u32 prepare_song; /* s32 (s32 id, const params*): sets a song's parameters before the start, or 0 */
    u32 start_song;   /* s32 (s32 id, const params*, s32 mode): starts a song */
    u32 start_mode;   /* the mode that the title passes */
    u32 song_playing; /* s32 (s32 id): not 0 while the song plays */
};

__attribute__((section(".params"), used)) volatile struct Params driver_params = {
    .magic = PARAMS_MAGIC,
    .version = PARAMS_VERSION,
};

/* A MEMAllocator for CNT: its function table, then the heap and two parameters. The driver's functions don't use the
   last three. */
static void* allocator_alloc(volatile u32* allocator, u32 size);
static void allocator_free(volatile u32* allocator, void* block);
static const u32 allocator_functions[2] = {(u32)allocator_alloc, (u32)allocator_free};
static volatile u32 allocator[4] __attribute__((aligned(4)));

/* SSD's start-up settings, the CNT handle and file information, and the bytes that the level arguments of the aux
   effect's calls point at. */
static volatile u32 settings[OBJECT_WORDS] __attribute__((aligned(ALIGN)));
static volatile u32 cnt_handle[OBJECT_WORDS] __attribute__((aligned(ALIGN)));
static volatile u32 file_info[OBJECT_WORDS] __attribute__((aligned(ALIGN)));
static volatile u8 call_bytes[MAX_CALLS][3];

/* The song's ID in SSD, and the frame callback that the driver's replaced. */
static volatile u32 song;
static volatile u32 previous_callback;

/* Stops the driver at `step`. The status word reports the step. */
__attribute__((noreturn)) static void fail(u32 step)
{
    driver_params.status = STATUS_ERROR | step;
    for (;;)
    {
    }
}

/* `size` bytes from the OS arena, aligned for DMA. Stops the driver if they would reach the driver. */
static u32 alloc(u32 size)
{
    const u32 aligned = (size + ALIGN - 1) & ~(ALIGN - 1);
    const u32 block = ((fn2)driver_params.alloc)(aligned, ALIGN);
    if (block > ARENA_TOP || aligned > ARENA_TOP - block)
    {
        fail(STEP_MEMORY);
    }

    return block;
}

static void* allocator_alloc(volatile u32* unused, u32 size)
{
    (void)unused;
    return (void*)alloc(size);
}

static void allocator_free(volatile u32* unused, void* block)
{
    (void)unused;
    (void)block;
}

/* AXFX's allocator. The arena doesn't free. AXFX frees only when an effect shuts down. */
static void* axfx_alloc(u32 size)
{
    return (void*)alloc(size);
}

static void axfx_free(void* block)
{
    (void)block;
}

/* Reads the whole file at `path` through CNT into memory from the arena. Returns its address, or 0. */
static u32 read_file(volatile const char* path)
{
    volatile struct Params* p = &driver_params;
    if ((s32)((fn3)p->cnt_open)((u32)cnt_handle, (u32)path, (u32)file_info) != 0)
    {
        return 0;
    }

    const u32 size = ((fn1)p->cnt_get_length)((u32)file_info);
    const u32 data = alloc(size);
    return data && ((fn3)p->cnt_read)((u32)file_info, data, size) == size ? data : 0;
}

/* AX's frame callback: SSD's, then the driver's check of the song. The status says when the song has ended. */
static void frame_callback(void)
{
    if (previous_callback)
    {
        ((fn0)previous_callback)();
    }
    if (driver_params.status == STATUS_PLAYING && !((fn1)driver_params.song_playing)(song))
    {
        driver_params.status = STATUS_FINISHED;
    }
}

__attribute__((noreturn)) void driver_main(void)
{
    volatile struct Params* p = &driver_params;
    if (p->magic != PARAMS_MAGIC || p->version != PARAMS_VERSION || p->bank_count > MAX_BANKS ||
        p->call_count > MAX_CALLS)
    {
        fail(1);
    }

    /* The audio interface and AX, as the title starts them, and AXFX's allocator. */
    ((fn1)p->ai_init)(0);
    ((fn1)p->ax_init)(p->ax_init_mode);
    ((fn2)p->axfx_set_hooks)((u32)axfx_alloc, (u32)axfx_free);

    /* The title's content of game files. */
    allocator[0] = (u32)allocator_functions;
    ((fn0)p->cnt_init)();
    if ((s32)((fn3)p->cnt_init_handle)(p->content, (u32)cnt_handle, (u32)allocator) != 0)
    {
        fail(2);
    }

    /* SSD, with the title's start-up settings. */
    ((fn1)p->clear_settings)((u32)settings);
    ((fn3)p->set_heap)((u32)settings, alloc(p->heap_size), p->heap_size);
    if (p->set_thread)
    {
        ((fn3)p->set_thread)((u32)settings, p->thread_mode, p->thread_priority);
    }
    if (p->set_voices)
    {
        ((fn3)p->set_voices)((u32)settings, p->voice_first, p->voice_last);
    }
    if ((s32)((fn1)p->start_ssd)((u32)settings) != 0)
    {
        fail(3);
    }

    /* The title's other calls before the music. */
    for (u32 i = 0; i < p->call_count; i++)
    {
        volatile struct Call* call = &p->calls[i];
        u32 args[3];
        for (u32 n = 0; n < 3; n++)
        {
            args[n] = call->args[n];
            if (call->pointers & 1u << n)
            {
                call_bytes[i][n] = (u8)args[n];
                args[n] = (u32)&call_bytes[i][n];
            }
        }
        ((fn3)call->function)(args[0], args[1], args[2]);
    }

    /* The wave banks, then the song. */
    for (u32 i = 0; i < p->bank_count; i++)
    {
        const u32 bank = read_file(p->banks[i]);
        if (!bank || (s32)((fn3)p->add_bank)(bank, 0, 0) < 0)
        {
            fail(4);
        }
    }

    const u32 sequence = read_file(p->song);
    const s32 id = sequence ? (s32)((fn1)p->add_song)(sequence) : -1;
    if (id < 0)
    {
        fail(5);
    }

    /* The song's start, with the title's parameters. */
    song = (u32)id;
    if (p->prepare_song)
    {
        ((fn2)p->prepare_song)(song, (u32)p->start);
    }
    if ((s32)((fn3)p->start_song)(song, (u32)p->start, p->start_mode) != 0)
    {
        fail(6);
    }

    p->status = STATUS_PLAYING;
    previous_callback = ((fn1)p->ax_register_callback)((u32)frame_callback);

    /* SSD's thread plays the song. This thread waits for ever. */
    for (;;)
    {
        ((fn1)p->suspend_thread)(word(CURRENT_THREAD));
    }
}

__attribute__((naked, section(".text.entry"))) void driver_entry(void)
{
    __asm__ volatile("b driver_main");
}
