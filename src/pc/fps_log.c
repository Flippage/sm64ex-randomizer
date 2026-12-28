#include <stdio.h>
#include <time.h>

#include "cliopts.h"
#include "fps_log.h"

static unsigned int sSteps;
static unsigned int sDrawn;

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1000000.0;
}

void fps_log_step(void) {
    sSteps++;
}

void fps_log_drawn(void) {
    static double start, last, longest;
    if (!gCLIOpts.FpsLog) return;

    const double now = now_ms();
    if (start == 0.0) {
        start = last = now;
        sSteps = sDrawn = 0;
        return;
    }
    sDrawn++;
    if (now - last > longest) longest = now - last;
    last = now;

    if (now - start >= 1000.0) {
        const double seconds = (now - start) / 1000.0;
        printf("fps: drawn %.1f steps %.1f longest %.1f ms\n", sDrawn / seconds, sSteps / seconds, longest);
        fflush(stdout);
        start = now;
        longest = 0.0;
        sSteps = sDrawn = 0;
    }
}
