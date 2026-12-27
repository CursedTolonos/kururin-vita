include port/reloc.mk
CC := arm-vita-eabi-gcc
CFLAGS := -O2 -DKURU_NET $(SEMANTICS) -marm -mcpu=cortex-a9
PORT_CFLAGS := $(CFLAGS) -std=gnu11 -I$(VITASDK)/arm-vita-eabi/include/SDL2 -iquote port/src
GAME_CFLAGS := $(CFLAGS) -std=gnu17 -DPLATFORM_PC -iquote include -w
OBJS := $(filter-out %/divide.o %/config_none.o,$(RELOC_OBJS)) $(OUT)/vita.o $(OUT)/online.o
$(OUT)/reloc/port/main.o: PORT_CFLAGS += -Dmain=game_main
$(OUT)/vita.o $(OUT)/online.o: $(OUT)/%.o: port/%.c
	@mkdir -p $(@D)
	$(CC) $(PORT_CFLAGS) $(RELOC) $(REPLAY_FLAGS) -c $< -o $@
vita: $(OBJS)
	python3 port/tools/gen_port_tables.py --nm arm-vita-eabi-nm --reloc $(OUT)/reloc $(OBJS)
	$(CC) $(PORT_CFLAGS) $(RELOC) $(OUT)/reloc/port_tables.c $(OUT)/reloc/gba_symbols.S $(OBJS) mp2k/libnativeaudio.a -lstdc++ $(LIBS) -lSceDisplay_stub -lScePower_stub -lSceNet_stub -lSceNetCtl_stub -Wl,-q -o $(OUT)/game.elf


