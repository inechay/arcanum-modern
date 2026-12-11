#include "tig/bench_trace.h"
#include <SDL3/SDL.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

// The producer never waits; published/consumed release ownership of each ring slot.
// At most 96 bytes per numeric row and 512 for the header, column names and end marker.
enum { PAGE_ROWS = 2048, SLOTS = 2 * PAGE_ROWS, MAX_ROWS = (64 * 1024 * 1024 - 512) / 96 };
enum { TRACE_OPEN, TRACE_PROBING, TRACE_SEALED };
#define WINDOW_NS UINT64_C(1800000000000)
typedef struct {
    uint64_t ns, loop, present;
    unsigned path;
    int success; // -1 for a loop; 0/1 for a present return
} Record;
static struct {
    Record page[2][PAGE_ROWS];
    SDL_AtomicInt published, consumed, state, io_error;
    uint64_t start, last, loop_seq, loop, present, drops, failures, lost_writes;
    int width, height;
    unsigned flags;
    FILE* file;
    SDL_Thread* writer;
} s;

static Record* slot(int seq)
{
    return &s.page[(seq / PAGE_ROWS) % 2][seq % PAGE_ROWS];
}

static bool expired(uint64_t now) { return now >= s.start && now - s.start >= WINDOW_NS; }

static void record(unsigned path, int success)
{
    // At the deadline the writer can seal even if the main thread is idle. No hot probe waits.
    if (!SDL_CompareAndSwapAtomicInt(&s.state, TRACE_OPEN, TRACE_PROBING)) return;
    uint64_t now = SDL_GetTicksNS(), present = 0;
    if (expired(now)) {
        SDL_SetAtomicInt(&s.state, TRACE_SEALED);
        return;
    }
    if (success < 0) s.loop = ++s.loop_seq;
    else { present = ++s.present; s.failures += !success; }
    int next = SDL_GetAtomicInt(&s.published);
    if (now < s.last || next >= MAX_ROWS || next - SDL_GetAtomicInt(&s.consumed) >= SLOTS
        || SDL_GetAtomicInt(&s.io_error)) {
        ++s.drops;
    } else {
        s.last = now;
        *slot(next) = (Record){ now, s.loop, present, path, success };
        SDL_SetAtomicInt(&s.published, next + 1);
    }
    SDL_SetAtomicInt(&s.state, TRACE_OPEN);
}

void bench_loop(void) { if (s.writer) record(BENCH_PATH_LOOP, -1); }
void bench_leave_loop(void) { s.loop = 0; }
void bench_present(unsigned path, bool success) { if (s.writer) record(path, success); }

static void drain(void)
{
    int end = SDL_GetAtomicInt(&s.published);
    for (int i = SDL_GetAtomicInt(&s.consumed); i < end; ++i) {
        const Record* r = slot(i);
        if (SDL_GetAtomicInt(&s.io_error)
            || fprintf(s.file, "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%u,%d\n",
                   r->ns, r->loop, r->present, r->path, r->success) < 0) {
            SDL_SetAtomicInt(&s.io_error, 1);
            ++s.lost_writes;
        }
        if ((i + 1) % PAGE_ROWS == 0 || i + 1 == end) SDL_SetAtomicInt(&s.consumed, i + 1);
    }
}

// Fixed-width metadata can be updated in place without moving the bounded CSV rows.
static bool header(bool valid)
{
    return fprintf(s.file, "# v=1 valid=%d drops=%020" PRIu64 " failed_presents=%020" PRIu64
            " io_error=%d build=%.80s config=%dx%d flags=0x%x clock=SDL_GetTicksNS\n",
               valid, s.drops + s.lost_writes, s.failures, SDL_GetAtomicInt(&s.io_error), ARC_BENCH_BUILD, s.width, s.height, s.flags) > 0;
}

static int SDLCALL write_trace(void* unused)
{
    (void)unused;
    while (SDL_GetAtomicInt(&s.state) != TRACE_SEALED) {
        drain();
        if (expired(SDL_GetTicksNS()) && SDL_CompareAndSwapAtomicInt(&s.state, TRACE_OPEN, TRACE_SEALED)) break;
        SDL_Delay(2);
    }
    drain(); // producer can no longer publish or change the segment's counters
    bool valid = SDL_GetAtomicInt(&s.published) && !SDL_GetAtomicInt(&s.io_error) && !s.drops && !s.failures;
    // A truncated/crashed run lacks the commit marker or still has the initial invalid header.
    bool flushed = fputs("# end\n", s.file) >= 0 && fflush(s.file) == 0;
    if (!flushed) SDL_SetAtomicInt(&s.io_error, 1);
    bool signed_off = fseek(s.file, 0, SEEK_SET) == 0 && header(valid && flushed) && fflush(s.file) == 0;
    if (fclose(s.file) != 0 || !signed_off || !flushed || !valid)
        fputs("ARC_BENCH: segment invalid; exclude it from timing comparisons\n", stderr);
    return 0;
}

void bench_start(int width, int height, unsigned flags)
{
    const char* enable = SDL_getenv("ARC_BENCH");
    if (s.writer || !enable || strcmp(enable, "1") != 0) return;
    const char* path = SDL_getenv("ARC_BENCH_FILE");
    memset(&s, 0, sizeof(s));
    s.width = width;
    s.height = height;
    s.flags = flags;
    s.file = fopen(path && *path ? path : "arc-bench.csv", "wbx"); // never overwrite
    if (s.file && header(false) && fputs("ns,loop_id,present_id,path,success\n", s.file) >= 0
        && fflush(s.file) == 0) {
        s.start = s.last = SDL_GetTicksNS();
        s.writer = SDL_CreateThread(write_trace, "bench-writer", NULL);
    }
    if (!s.writer) {
        if (s.file) fclose(s.file);
        fputs("ARC_BENCH: segment invalid; could not start output\n", stderr);
    }
}

void bench_stop(void)
{
    if (!s.writer) return;
    SDL_SetAtomicInt(&s.state, TRACE_SEALED);
    SDL_WaitThread(s.writer, NULL);
    s.writer = NULL;
}
