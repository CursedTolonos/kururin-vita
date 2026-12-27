# Headless 32-bit Linux builds for testing the relocated memory and the network link (docs/vita.md):
#
#   make -f port/reloc.mk             port/build/test/kururin_fixed (the PC port as it is: the GBA's
#                                     memory at its own addresses) and kururin_reloc (the relocated
#                                     build the Vita uses)
#   make -f port/reloc.mk check ROM=baserom.gba    both on every input, RAM and screen compared
#
# They need a gcc that can build with -m32 but no SDL2 (port/test/nosdl). M32: extra flags for a
# 32-bit libc that is not installed in the system's place.
PORT := $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
ROOT := $(patsubst %/,%,$(dir $(PORT)))
ifeq ($(ROOT),)
ROOT := .
endif
OUT    ?= $(PORT)/build/test
PYTHON ?= python3
CC     := gcc
M32    ?=
ROM    ?= baserom.gba

SEMANTICS := -funsigned-char -fwrapv -fno-strict-aliasing -fno-ipa-icf -fno-common
CFLAGS    := -m32 -O2 -g $(SEMANTICS) $(M32) $(EXTRA)
GAME_CFLAGS := $(CFLAGS) -std=gnu17 -DPLATFORM_PC -iquote $(ROOT)/include -w
PORT_CFLAGS := $(CFLAGS) -std=gnu11 -Wall -Wextra -Wno-unused-parameter -I$(PORT)/test/nosdl -iquote $(PORT)/src
RELOC     := -DPORT_RELOC -include $(PORT)/reloc/port_reloc.h
LDFLAGS   := -m32 $(M32) $(EXTRA) -no-pie
# The relocated build is linked where the Vita loads a program: its addresses are negative as an
# s32 there, and no plain number of the game's is mistaken for one of them in the dumps
FIXED_AT  := -Wl,-Ttext-segment=0x10000000
RELOC_AT  := -Wl,-Ttext-segment=0x81000000 -Wl,-z,noexecstack

C_MODULES := $(shell $(PYTHON) -c "import tomllib; print(' '.join(m['name'] for m in \
	tomllib.load(open('$(ROOT)/kururin.toml', 'rb'))['modules'] if m['kind'] == 'c'))")
GAME      := $(filter-out agb_sram multiboot m4a,$(C_MODULES))
PORT_SRCS := $(filter-out $(PORT)/src/config.c,$(wildcard $(PORT)/src/*.c)) $(PORT)/test/nosdl/config_none.c
HEADERS   := $(wildcard $(ROOT)/include/*.h $(ROOT)/include/*/*.h $(PORT)/src/*.h $(PORT)/reloc/*.h $(PORT)/test/nosdl/*.h)

FIXED_OBJS := $(GAME:%=$(OUT)/fixed/game/%.o) $(patsubst %.c,$(OUT)/fixed/port/%.o,$(notdir $(PORT_SRCS)))
RELOC_OBJS := $(GAME:%=$(OUT)/reloc/game/%.o) $(patsubst %.c,$(OUT)/reloc/port/%.o,$(notdir $(PORT_SRCS)))
TABLE_DEPS := $(PORT)/tools/gen_port_tables.py $(PORT)/reloc/ram_pointers.txt $(ROOT)/kururin.toml \
	$(ROOT)/config/functions.txt $(ROOT)/config/data_pointers.txt
vpath %.c $(PORT)/src $(PORT)/test/nosdl

.PHONY: all check clean
.SECONDARY:
all: $(OUT)/kururin_fixed $(OUT)/kururin_reloc

$(OUT)/fixed/game/%.o: $(ROOT)/src/%.c $(HEADERS) $(PORT)/reloc.mk
	@mkdir -p $(@D)
	@$(CC) $(GAME_CFLAGS) -c $< -o $@
$(OUT)/fixed/port/%.o: %.c $(HEADERS) $(PORT)/reloc.mk
	@mkdir -p $(@D)
	@$(CC) $(PORT_CFLAGS) -c $< -o $@
$(OUT)/fixed/port_tables.c: $(FIXED_OBJS) $(TABLE_DEPS)
	@$(PYTHON) $(PORT)/tools/gen_port_tables.py $(OUT)/fixed $(FIXED_OBJS)
$(OUT)/kururin_fixed: $(FIXED_OBJS) $(OUT)/fixed/port_tables.c
	@echo "ld $@"
	@$(CC) $(PORT_CFLAGS) -Wno-unused $(LDFLAGS) $(FIXED_AT) $(OUT)/fixed/port_tables.c $(FIXED_OBJS) $(OUT)/fixed/gba_symbols.ld -lm -o $@

$(OUT)/reloc/src/%.c: $(ROOT)/src/%.c $(PORT)/tools/relocate_src.py
	@$(PYTHON) $(PORT)/tools/relocate_src.py $(@D) $<
$(OUT)/reloc/game/%.o: $(OUT)/reloc/src/%.c $(HEADERS) $(PORT)/reloc.mk
	@mkdir -p $(@D)
	@$(CC) $(GAME_CFLAGS) $(RELOC) -iquote $(ROOT)/src -c $< -o $@
$(OUT)/reloc/port/%.o: %.c $(HEADERS) $(PORT)/reloc.mk
	@mkdir -p $(@D)
	@$(CC) $(PORT_CFLAGS) $(RELOC) -c $< -o $@
$(OUT)/reloc/port_tables.c: $(RELOC_OBJS) $(TABLE_DEPS) $(HEADERS)
	@$(PYTHON) $(PORT)/tools/relocate_src.py --check-headers $(wildcard $(ROOT)/include/*.h $(ROOT)/include/*/*.h)
	@$(PYTHON) $(PORT)/tools/gen_port_tables.py --reloc $(OUT)/reloc $(RELOC_OBJS)
$(OUT)/kururin_reloc: $(RELOC_OBJS) $(OUT)/reloc/port_tables.c
	@echo "ld $@"
	@$(CC) $(PORT_CFLAGS) $(RELOC) -Wno-unused $(LDFLAGS) $(RELOC_AT) $(OUT)/reloc/port_tables.c $(OUT)/reloc/gba_symbols.S $(RELOC_OBJS) -lm -o $@

check: all
	@$(PYTHON) $(PORT)/test/reloc_test.py $(OUT) $(ROM)

clean:
	rm -rf $(OUT)
