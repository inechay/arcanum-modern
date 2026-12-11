#ifndef TIG_BENCH_TRACE_H
#define TIG_BENCH_TRACE_H

#include <stdbool.h>

// Main-thread probes. Zero loop ID means outside main_loop; zero present ID means loop entry.
enum { BENCH_PATH_LOOP, BENCH_PATH_TIG };
#ifdef ARC_BENCH
void bench_start(int width, int height, unsigned flags);
void bench_loop(void);
void bench_leave_loop(void);
void bench_present(unsigned path, bool success);
void bench_stop(void);
#else
#define bench_start(w, h, flags) ((void)0)
#define bench_loop() ((void)0)
#define bench_leave_loop() ((void)0)
#define bench_present(path, result) ((void)(result))
#define bench_stop() ((void)0)
#endif
#endif
