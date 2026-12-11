// Synthetic Linux test. Run in an empty temporary directory.
#undef NDEBUG
#include <assert.h>
#include <SDL3/SDL.h>
#include <stdatomic.h>
static _Atomic uint64_t ticks;
#define SDL_GetTicksNS() ticks
#define ARC_BENCH_BUILD "test"
#include "bench_trace.c"
#include <tig/tig.h>
#include "ui/iso.h"

// Exercise the real alternate-route owners with deterministic synthetic children.
int tig_timer_now(tig_timestamp_t* value) { *value = 0; return TIG_OK; }
void tig_mouse_ping(void) { ticks += 3; }
void tig_message_ping(void) { ticks += 7; }
void tig_sound_ping(void) { ticks += 11; }
void tig_art_ping(void) { ticks += 13; }
bool gamelib_draw(void) { BENCH_DO(BS_WORLD, ticks += 5); return true; }
void intgame_pc_lens_redraw(void) { ticks += 13; }

static void start(const char* path)
{
    assert(SDL_setenv_unsafe("ARC_BENCH_FILE", path, 1) == 0);
    bench_start(1720, 720, 42);
}

static void contents(const char* path, char* buf, size_t size)
{
    FILE* f = fopen(path, "rb");
    assert(f);
    size_t n = fread(buf, 1, size-1, f);
    assert(feof(f) && fclose(f) == 0);
    buf[n] = 0;
    // The original recorder tests assert the five identity columns, not the work payload.
    for (char* line = buf; *line;) {
        char* end = strchr(line, '\n'); assert(end);
        if (*line != '#') {
            char* col = line;
            for (int i=0; i<5; ++i) { col = strchr(col, ','); assert(col && col < end); ++col; }
            memmove(col-1, end, strlen(end)+1); end = col-1;
        }
        line = end + 1;
    }
}

int main(void)
{
    char csv[4096];
    assert(SDL_setenv_unsafe("ARC_BENCH", "0", 1) == 0);
    start("trace.csv");
    assert(!s.writer && !fopen("trace.csv", "rb"));
    assert(SDL_setenv_unsafe("ARC_BENCH", "1", 1) == 0);
    ticks = UINT32_MAX-1;
    start("trace.csv");
    assert(s.writer && s.sync_mono && s.sync_sdl == ticks);
    bench_present(BENCH_PATH_TIG, true); // before main
    for (int i=0; i<2; ++i) {
        ++ticks;
        bench_loop();
        if (!i) continue; // pause path, no present
        bench_present(BENCH_PATH_TIG, true);
        bench_present(BENCH_PATH_TIG, true);
    }
    bench_leave_loop();
    bench_present(BENCH_PATH_TIG, true);
    bench_stop();
    contents("trace.csv", csv, sizeof(csv));
    assert(strstr(csv,"valid=1") && strstr(csv,"build=test config=1720x720 flags=0x2a"));
    assert(strstr(csv,"4294967294,0,1,1,1\n4294967295,1,0,0,-1\n4294967296,2,0,0,-1\n"
        "4294967296,2,2,1,1\n4294967296,2,3,1,1\n4294967296,0,4,1,1\n# end\n"));
    start("trace.csv"); // refuse to truncate even our own previous run
    assert(!s.writer);
    start(".");
    assert(!s.writer);
    start("empty.csv");
    bench_stop();
    contents("empty.csv", csv, sizeof(csv));
    assert(strstr(csv,"valid=0") && strstr(csv,"success\n# end\n"));
    ticks = UINT64_MAX;
    start("failed.csv");
    bench_present(BENCH_PATH_TIG, false);
    ticks = 0; // reversed/wrapped clock is a dropped record, not a huge interval
    bench_loop();
    bench_stop();
    contents("failed.csv", csv, sizeof(csv));
    assert(strstr(csv,"valid=0 drops=00000000000000000001 failed_presents=00000000000000000001"));
    assert(strstr(csv,",0,1,1,0\n# end\n"));

    for (int mode=0; mode<3; ++mode) {
        const char* path = mode==0 ? "timed.csv" : mode==1 ? "idle.csv" : "bad-timed.csv";
        ticks = 1; start(path);
        bench_loop(); bench_present(BENCH_PATH_TIG, mode != 2);
        ticks = 1 + WINDOW_NS;
        if (mode != 1) { bench_loop(); bench_present(BENCH_PATH_TIG, false); }
        for (int i=0; i<2000 && SDL_GetThreadState(s.writer)!=SDL_THREAD_COMPLETE; ++i) SDL_Delay(1);
        assert(SDL_GetThreadState(s.writer)==SDL_THREAD_COMPLETE); // no stop/exit needed
        bench_loop(); bench_present(BENCH_PATH_TIG, false);
        contents(path, csv, sizeof(csv));
        if (mode==2) {
            assert(strstr(csv,"valid=0 drops=00000000000000000000 failed_presents=00000000000000000001"));
            assert(strstr(csv,"success\n1,1,0,0,-1\n1,1,1,1,0\n# end\n"));
        } else {
            assert(strstr(csv,"valid=1 drops=00000000000000000000 failed_presents=00000000000000000000"));
            assert(strstr(csv,"success\n1,1,0,0,-1\n1,1,1,1,1\n# end\n"));
        }
        bench_stop();
    }

    // A nested world draw and direct map present split a live outer scroll span.
    ticks = 0; start("nested.csv"); bench_loop();
    ticks = 1; BENCH_BEGIN(outer, BS_SCROLL);
    ticks = 2; BENCH_BEGIN(inner, BS_WORLD); bench_rect(false, 3, 2); bench_world(BW_DRAWN);
    bench_tick(42);
    ticks = 4; BENCH_END(inner);
    ticks = 5; assert(BENCH_PRESENT(BENCH_PATH_MAP, (ticks = 7, true)));
    const Record* a = slot(1);
    assert(a->ns==7 && a->work.entry==5 && a->path==BENCH_PATH_MAP && a->work.ticks==1);
    assert(a->work.rects[0]==1 && a->work.area[0]==6 && a->work.world[BW_DRAWN]==1 && a->work.payload==0);
    assert(a->work.ns[BS_OTHER]==1 && a->work.ns[BS_SCROLL]==2 && a->work.ns[BS_WORLD]==2 && a->work.ns[BS_PRESENT]==2);
    ticks = 10; BENCH_END(outer); bench_leave_loop();
    ticks = 12; assert(!BENCH_PRESENT(BENCH_PATH_MOVIE, (ticks = 14, false)));
    const Record* b = slot(2);
    assert(!b->loop && b->path==BENCH_PATH_MOVIE && !b->work.rects[0] && !b->work.ticks);
    assert(b->work.ns[BS_SCROLL]==3 && b->work.ns[BS_OTHER]==2 && b->work.ns[BS_PRESENT]==2);
    assert(BENCH_PRESENT(BENCH_PATH_MOVIE_END, true) && slot(3)->path==BENCH_PATH_MOVIE_END);
    bench_stop();

    ticks = 0; start("modal.csv"); bench_loop();
    BENCH_BEGIN(late, BS_LATE); ticks += 2;
    tig_ping(); assert(iso_redraw()); // modal/F7, not the top-level main-loop call sites
    ticks += 3; BENCH_END(late);
    assert(BENCH_PRESENT(BENCH_PATH_TIG, (ticks += 7, true)));
    const Record* modal = slot(1);
    assert(modal->path==BENCH_PATH_TIG && modal->work.ns[BS_SERVICES]==34 && modal->work.ns[BS_ISO]==13);
    assert(modal->work.ns[BS_WORLD]==5 && modal->work.ns[BS_LATE]==5 && modal->work.ns[BS_PRESENT]==7);
    uint64_t sum = 0;
    for (int j=0; j<BS_COUNT; ++j) sum += modal->work.ns[j];
    assert(sum==64 && sum==modal->ns);
    bench_stop();

    // Deterministic lack of a consumer, then slot reuse and row budget.
    ticks = 0;
    memset(&s, 0, sizeof(s));
    s.file = tmpfile();
    assert(s.file);
    for (int i=0; i<=SLOTS; ++i) record(BENCH_PATH_TIG, 1);
    assert(s.drops == 1 && slot(0)->present == 1);
    drain();
    record(BENCH_PATH_TIG, 1);
    assert(slot(0)->present == SLOTS+2);
    SDL_SetAtomicInt(&s.published, MAX_ROWS);
    SDL_SetAtomicInt(&s.consumed, MAX_ROWS);
    ticks = 1;
    record(BENCH_PATH_TIG, 1);
    assert(s.drops == 2 && SDL_GetAtomicInt(&s.published) == MAX_ROWS);
    s.written = BYTE_BUDGET - 1;
    assert(!write_row(slot(0)) && s.written == BYTE_BUDGET - 1);
    assert(fclose(s.file) == 0);
    s.file = fopen("/dev/full", "w");
    assert(s.file && setvbuf(s.file, NULL, _IONBF, 0) == 0);
    SDL_SetAtomicInt(&s.consumed, MAX_ROWS-1);
    drain();
    assert(SDL_GetAtomicInt(&s.io_error));
    fclose(s.file);
    puts("PASS: opt-in, independent loop/present IDs, clock/ring wrap, empty/drop/error and caps");
}
