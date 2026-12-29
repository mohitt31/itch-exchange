/* How often, and for how long, does this core get taken away from us?
 *
 * Spins reading CLOCK_MONOTONIC (vDSO, ~20 ns a read) for a fixed time. Any gap
 * between two consecutive reads above the threshold is an interruption: the
 * scheduler tick, an interrupt, kernel work, another task. It prints how many,
 * how long, and what fraction of the time they took.
 *
 * This is the evidence behind a tail number on a machine without isolcpus and
 * nohz_full. If interruptions take 0.2% of the time, they can move p99.9 but not
 * p99, and the harness floor row of bench_book says the same thing from the
 * other side.
 *
 *   gcc -O2 -o jitter tools/jitter_probe.c && taskset -c 39 ./jitter 60 1000
 *                                                     seconds ^   ^ threshold, ns
 */
#define _POSIX_C_SOURCE 199309L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static inline uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

int main(int argc, char **argv) {
    const double secs = argc > 1 ? atof(argv[1]) : 60.0;
    const uint64_t thr = argc > 2 ? strtoull(argv[2], 0, 10) : 1000;
    const uint64_t edges[] = {1000, 2000, 5000, 10000, 20000, 50000, 100000, 1000000, UINT64_MAX};
    const char *names[] = {"<1us",    "1-2us",    "2-5us",   "5-10us", "10-20us",
                           "20-50us", "50-100us", "0.1-1ms", ">1ms"};
    uint64_t count[9] = {0}, total = 0, lost = 0, maxgap = 0, reads = 0;
    const uint64_t start = now_ns(), end = start + (uint64_t)(secs * 1e9);
    uint64_t prev = start;
    for (;;) {
        const uint64_t t = now_ns();
        ++reads;
        const uint64_t g = t - prev;
        if (g > thr) {
            int b = 0;
            while (g >= edges[b]) ++b;
            ++count[b];
            ++total;
            lost += g;
            if (g > maxgap) maxgap = g;
        }
        prev = t;
        if (t >= end) break;
    }
    const double el = (double)(prev - start) / 1e9;
    printf("ran %.1f s, %llu clock reads (%.1f ns each)\n", el, (unsigned long long)reads,
           el * 1e9 / (double)reads);
    printf("interruptions above %llu ns: %llu (%.1f per second), %.4f%% of time lost, largest %.1f us\n",
           (unsigned long long)thr, (unsigned long long)total, (double)total / el,
           100.0 * (double)lost / (el * 1e9), (double)maxgap / 1000.0);
    for (int i = 0; i < 9; ++i)
        if (count[i]) printf("  %-9s %llu\n", names[i], (unsigned long long)count[i]);
    return 0;
}
