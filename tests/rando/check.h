#ifndef RANDO_CHECK_H
#define RANDO_CHECK_H

/* Tiny test helpers: count failures, print where, exit non-zero at the end. */
#include <stdio.h>
#include <string.h>

static int sChecks, sFailures;

#define CHECK_EQ(got, want) do {                                                        \
        long long g_ = (long long) (got), w_ = (long long) (want);                      \
        sChecks++;                                                                      \
        if (g_ != w_) {                                                                 \
            if (sFailures++ < 20)                                                       \
                printf("%s:%d: %s is %lld, expected %lld\n", __FILE__, __LINE__, #got, g_, w_); \
        }                                                                               \
    } while (0)

#define CHECK(cond) CHECK_EQ(!!(cond), 1)

#define CHECK_STR(got, want) do {                                                       \
        const char *g_ = (got), *w_ = (want);                                           \
        sChecks++;                                                                      \
        if (strcmp(g_, w_) != 0) {                                                      \
            sFailures++;                                                                \
            printf("%s:%d: %s is \"%s\", expected \"%s\"\n", __FILE__, __LINE__, #got, g_, w_); \
        }                                                                               \
    } while (0)

static inline int check_report(const char *name) {
    printf("%s %s: %d checks, %d failed\n", sFailures ? "FAIL" : "PASS", name, sChecks, sFailures);
    return sFailures != 0;
}

#endif
