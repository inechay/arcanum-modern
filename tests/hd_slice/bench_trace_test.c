// Synthetic Linux test. Run in an empty temporary directory.
#undef NDEBUG
#include <assert.h>
#include <SDL3/SDL.h>
#include <stdatomic.h>
static _Atomic uint64_t ticks;
#define SDL_GetTicksNS() ticks
#define ARC_BENCH
#define ARC_BENCH_BUILD "test"
#include "bench_trace.c"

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
}

int main(void)
{
    char csv[1024];
    assert(SDL_setenv_unsafe("ARC_BENCH", "0", 1) == 0);
    start("trace.csv");
    assert(!s.writer && !fopen("trace.csv", "rb"));
    assert(SDL_setenv_unsafe("ARC_BENCH", "1", 1) == 0);
    ticks = UINT32_MAX-1;
    start("trace.csv");
    assert(s.writer);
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
    assert(fclose(s.file) == 0);
    s.file = fopen("/dev/full", "w");
    assert(s.file && setvbuf(s.file, NULL, _IONBF, 0) == 0);
    SDL_SetAtomicInt(&s.consumed, MAX_ROWS-1);
    drain();
    assert(SDL_GetAtomicInt(&s.io_error));
    fclose(s.file);
    puts("PASS: opt-in, independent loop/present IDs, clock/ring wrap, empty/drop/error and caps");
}
