# Unit tests for src/rando that run without the game. Use `make rando-test`.
ROOT := ../..
OUT := $(ROOT)/build/rando-test
CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Werror -march=x86-64 -mfpmath=sse -ffp-contract=off \
          -DVERSION_US=1 -DNON_MATCHING=1 -DAVOID_UB=1 -D_LANGUAGE_C=1 \
          -I$(ROOT)/include -I$(ROOT) -I$(ROOT)/src -I.
TESTS := settings run rng address warps colors progress coins stars bubbles arms

run: $(TESTS:%=$(OUT)/test_%.exe)
	@fail=0; for t in $^; do $$t $(OUT) || fail=1; done; exit $$fail

$(OUT)/test_settings.exe: test_settings.c $(ROOT)/src/rando/rando_settings.c

$(OUT)/test_run.exe: test_run.c $(ROOT)/src/rando/rando_run.c $(ROOT)/src/rando/rando_settings.c

$(OUT)/test_rng.exe: test_rng.c $(ROOT)/src/rando/rando_rng.c

$(OUT)/test_address.exe: test_address.c $(ROOT)/src/rando/rando_address.c $(ROOT)/src/rando/rando_rng.c

$(OUT)/test_warps.exe: test_warps.c $(ROOT)/src/rando/rando_warps.c $(ROOT)/src/rando/rando_rng.c $(ROOT)/src/rando/rando_settings.c

$(OUT)/test_colors.exe: test_colors.c $(ROOT)/src/rando/rando_colors.c $(ROOT)/src/rando/rando_rng.c

$(OUT)/test_progress.exe: test_progress.c $(ROOT)/src/rando/rando_progress.c $(ROOT)/src/rando/rando_run.c $(ROOT)/src/rando/rando_settings.c

$(OUT)/test_progress.exe: LDFLAGS := -Wl,--wrap=rando_write_atomic

$(OUT)/test_stars.exe: test_stars.c $(ROOT)/src/rando/rando_stars.c $(ROOT)/src/rando/rando_run.c $(ROOT)/src/rando/rando_settings.c

$(OUT)/test_arms.exe: test_arms.c $(ROOT)/src/rando/rando_arms.c

$(OUT)/test_bubbles.exe: test_bubbles.c
$(OUT)/test_bubbles.exe: CFLAGS += -w -DF3DEX_GBI_2E

$(OUT)/test_coins.exe: test_coins.c $(ROOT)/src/rando/rando_coins.c $(ROOT)/src/rando/rando_progress.c $(ROOT)/src/rando/rando_run.c $(ROOT)/src/rando/rando_settings.c

$(OUT)/test_%.exe: check.h Makefile $(wildcard $(ROOT)/src/rando/*.h)
	@mkdir -p $(OUT)
	gcc $(CFLAGS) $(filter %.c,$^) -o $@ $(LDFLAGS) -lm

.PHONY: run
