# Builds the Windows game from this source and what tools/extract_assets.py takes from baserom.us.z64.
# Use tools/build.sh, which checks the ROM and runs this in the right shell.

BUILD_DIR := build/us_pc
EXE := $(BUILD_DIR)/sm64.us.f3dex2e.exe
PYTHON := python3
CPP := cpp -P
CXX := g++

default: all

ifeq ($(filter clean distclean,$(MAKECMDGOALS)),)
# The lists of files below need the assets, so they have to be there first. NOEXTRACT=1 skips that.
NOEXTRACT ?= 0
ifeq ($(NOEXTRACT),0)
DUMMY != $(PYTHON) tools/extract_assets.py >&2 || echo FAIL
ifeq ($(DUMMY),FAIL)
  $(error Failed to extract assets)
endif
endif
DUMMY != CC=$(CC) $(MAKE) -C tools -j1 >&2 || echo FAIL
ifeq ($(DUMMY),FAIL)
  $(error Failed to build tools)
endif
endif

# --- Flags ---

DEFINES := -DVERSION_US -D_LANGUAGE_C -DNON_MATCHING -DAVOID_UB
BACKEND := -DRAPI_GL=1 -DWAPI_SDL2=1 -DAAPI_SDL2=1 -DCAPI_SDL2=1 -DHAVE_SDL2=1 $(shell sdl2-config --cflags)
INCLUDES := -I include -I $(BUILD_DIR) -I $(BUILD_DIR)/include -I src -I .
COMMON_FLAGS := $(INCLUDES) $(BACKEND) $(DEFINES) -DF3DEX_GBI_2E -DBETTERCAMERA -DEXT_OPTIONS_MENU
# Identical code on every PC, so the same seed always gives the same layout. Never use -march=native, -ffast-math or -Ofast.
CFLAGS := -O2 -m64 -march=x86-64 -mfpmath=sse -ffp-contract=off $(COMMON_FLAGS) -fno-strict-aliasing -fwrapv
CC_CHECK := $(CC) -fsyntax-only -fsigned-char $(COMMON_FLAGS) -Wall -Wextra -Wno-format-security
LDFLAGS := -m64 -march=x86-64 -lpthread -lglew32 -lglu32 -lopengl32 $(shell sdl2-config --static-libs) \
           -lsetupapi -luser32 -limm32 -lole32 -loleaut32 -lshell32 -lwinmm -lversion -static -no-pie
# WINDOWS_CONSOLE=1 shows what the game prints
ifeq ($(WINDOWS_CONSOLE),1)
  LDFLAGS += -mconsole
endif

# --- Files ---

SRC_DIRS := src src/engine src/game src/audio src/menu src/buffers actors levels bin data assets \
            src/pc src/pc/gfx src/pc/audio src/pc/controller src/pc/fs src/rando
C_FILES := $(foreach dir,$(SRC_DIRS),$(wildcard $(dir)/*.c)) \
           $(wildcard levels/*/leveldata.c) $(wildcard levels/*/script.c) $(wildcard levels/*/geo.c)
SKYBOXES := $(wildcard textures/skyboxes/*.png)
GENERATED_C_FILES := $(BUILD_DIR)/assets/mario_anim_data.c $(BUILD_DIR)/assets/demo_data.c \
                     $(patsubst textures/skyboxes/%.png,$(BUILD_DIR)/bin/%_skybox.c,$(SKYBOXES))
LIB_C_FILES := $(wildcard lib/src/*.c)
GODDARD_C_FILES := $(wildcard src/goddard/*.c) $(wildcard src/goddard/dynlists/*.c)

RES_FILE := $(BUILD_DIR)/src/pc/sm64-rando.res.o
O_FILES := $(C_FILES:%.c=$(BUILD_DIR)/%.o) $(GENERATED_C_FILES:.c=.o) $(BUILD_DIR)/sound/sound_data.o \
           $(LIB_C_FILES:%.c=$(BUILD_DIR)/%.o) $(GODDARD_C_FILES:%.c=$(BUILD_DIR)/%.o)

# Pictures become lists of numbers that the C files include
PICTURES := $(filter-out levels/ending/cake%,$(wildcard actors/*/*.png levels/*/*.png levels/*/*/*.png levels/*/*/*/*.png)) \
            $(filter-out $(SKYBOXES),$(wildcard textures/*/*.png))
PICTURE_FILES := $(PICTURES:%.png=$(BUILD_DIR)/%.inc.c) $(BUILD_DIR)/levels/ending/cake.inc.c
TEXT_FILES := $(addprefix $(BUILD_DIR)/,include/text_strings.h include/text_menu_strings.h include/text_options_strings.h \
              text/us/define_courses.inc.c text/us/define_text.inc.c)

SOUND := $(BUILD_DIR)/sound
SOUND_BANKS := $(wildcard sound/sound_banks/*.json)
SAMPLES := $(patsubst %.aiff,$(BUILD_DIR)/%.aifc,$(wildcard sound/samples/*/*.aiff))
SEQUENCES := $(wildcard sound/sequences/us/*.m64) $(patsubst %.s,$(BUILD_DIR)/%.m64,$(wildcard sound/sequences/*.s))
ENDIAN_BITWIDTH := $(BUILD_DIR)/endian-and-bitwidth

DUMMY != mkdir -p $(sort $(dir $(O_FILES) $(PICTURE_FILES) $(TEXT_FILES) $(SAMPLES) $(SEQUENCES:sound/%=$(SOUND)/%)))

# --- Targets ---

all: $(EXE)

clean:
	$(RM) -r build
	$(MAKE) -s -C tools clean

# Also takes out everything that came from the ROM
distclean: clean
	$(PYTHON) tools/extract_assets.py --clean

rando-test:
	$(MAKE) -C tests/rando
	$(PYTHON) tests/rando/check_layouts.py --seeds 20

$(EXE): $(RES_FILE) $(O_FILES)
	$(CXX) -static-libgcc -static-libstdc++ -o $@ $^ $(LDFLAGS)

$(RES_FILE): src/pc/sm64-rando.rc src/pc/sm64-rando.manifest
	windres $< -o $@

# The first build makes everything that C files include. After that their .d files say what each one needs.
$(O_FILES): | $(PICTURE_FILES) $(TEXT_FILES) $(BUILD_DIR)/include/level_headers.h

$(BUILD_DIR)/%.o: %.c
	@$(CC_CHECK) -MMD -MP -MT $@ -MF $(BUILD_DIR)/$*.d $<
	$(CC) -c $(CFLAGS) -o $@ $<

$(BUILD_DIR)/%.o: $(BUILD_DIR)/%.c
	@$(CC_CHECK) -MMD -MP -MT $@ -MF $(BUILD_DIR)/$*.d $<
	$(CC) -c $(CFLAGS) -o $@ $<

# --- Pictures ---

$(BUILD_DIR)/%: %.png
	tools/n64graphics -i $@ -g $< -f $(lastword $(subst ., ,$@))

$(BUILD_DIR)/%.inc.c: $(BUILD_DIR)/%
	hexdump -v -e '1/1 "0x%X,"' $< > $@
	echo >> $@

$(BUILD_DIR)/levels/ending/cake.inc.c: levels/ending/cake.png
	tools/skyconv --type cake --split $< $(@D)

$(BUILD_DIR)/bin/%_skybox.c: textures/skyboxes/%.png
	tools/skyconv --type sky --split $< $(@D)

# --- Texts ---

$(BUILD_DIR)/include/text_menu_strings.h: include/text_menu_strings.h.in text/charmap_menu.txt
	tools/textconv text/charmap_menu.txt $< $@

$(BUILD_DIR)/include/%.h: include/%.h.in text/charmap.txt
	tools/textconv text/charmap.txt $< $@

$(BUILD_DIR)/text/us/%.inc.c: text/%.inc.c text/us/courses.h text/us/dialogs.h text/charmap.txt
	$(CPP) $(DEFINES) $< -o - -I text/us/ | tools/textconv text/charmap.txt - $@

# --- Animations, demos and levels ---

$(BUILD_DIR)/assets/mario_anim_data.c: $(wildcard assets/anims/*.inc.c)
	$(PYTHON) tools/mario_anims_converter.py > $@

$(BUILD_DIR)/assets/demo_data.c: assets/demo_data.json $(wildcard assets/demos/*.bin)
	$(PYTHON) tools/demo_data_converter.py $< $(DEFINES) > $@

$(BUILD_DIR)/include/level_headers.h: levels/level_headers.h.in
	$(CPP) -I . $< | $(PYTHON) tools/output_level_headers.py > $@

# --- Sounds ---

$(BUILD_DIR)/%.table: %.aiff
	tools/aiff_extract_codebook $< > $@

$(BUILD_DIR)/%.aifc: $(BUILD_DIR)/%.table %.aiff
	tools/vadpcm_enc -c $^ $@

$(ENDIAN_BITWIDTH): tools/determine-endian-bitwidth.c
	$(CC) -c $(CFLAGS) -o $@.dummy2 $< 2>$@.dummy1; true
	grep -o 'msgbegin --endian .* --bitwidth .* msgend' $@.dummy1 | head -n1 | cut -d' ' -f2-5 > $@
	@rm -f $@.dummy1 $@.dummy2

$(SOUND)/sound_data.ctl: $(SOUND_BANKS) $(SAMPLES) $(ENDIAN_BITWIDTH)
	$(PYTHON) tools/assemble_sound.py $(SOUND)/samples sound/sound_banks $@ $(SOUND)/sound_data.tbl $(DEFINES) $$(cat $(ENDIAN_BITWIDTH))

$(SOUND)/sound_data.tbl: $(SOUND)/sound_data.ctl
	@true

$(SOUND)/sequences.bin: $(SOUND_BANKS) sound/sequences.json $(SEQUENCES) $(ENDIAN_BITWIDTH)
	$(PYTHON) tools/assemble_sound.py --sequences $@ $(SOUND)/bank_sets sound/sound_banks sound/sequences.json $(SEQUENCES) $(DEFINES) $$(cat $(ENDIAN_BITWIDTH))

$(SOUND)/bank_sets: $(SOUND)/sequences.bin
	@true

$(SOUND)/sequences/%.m64: sound/sequences/%.s
	as -I include -I $(BUILD_DIR) --defsym AVOID_UB=1 -o $(@:.m64=.o) $<
	objcopy -j .rodata $(@:.m64=.o) -O binary $@

$(SOUND)/sound_data.o: $(addprefix $(SOUND)/,sound_data.ctl.inc.c sound_data.tbl.inc.c sequences.bin.inc.c bank_sets.inc.c)

.PHONY: default all clean distclean rando-test
.SECONDARY:
.DELETE_ON_ERROR:
MAKEFLAGS += --no-builtin-rules

-include $(O_FILES:.o=.d)

print-%: ; $(info $* is a $(flavor $*) variable set to [$($*)]) @true
