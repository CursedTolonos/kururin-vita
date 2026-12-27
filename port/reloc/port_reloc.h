// The relocated build (docs/vita.md): the GBA's memory as ordinary arrays of the program instead of
// the GBA's own addresses, for systems that cannot map those (the PS Vita). Force-included
// (-include) into every file of such a build, with PORT_RELOC defined.
//
// - the arrays are defined in the generated gba_symbols.S, with every GBA data symbol a label
//   inside them (port/tools/gen_port_tables.py --reloc);
// - literal GBA addresses in src/*.c become GBA_xxx(offset) in a generated copy of each file
//   (port/tools/relocate_src.py); the I/O registers go through REG_BASE (include/gba/io_reg.h);
// - the pointers in the ROM's data are moved once, at load (port/src/rom.c).
#ifndef PORT_RELOC_H
#define PORT_RELOC_H

#ifndef __ASSEMBLER__
extern unsigned char gPortEwram[], gPortIwram[], gPortIo[], gPortPltt[], gPortVram[], gPortOam[], gPortRom[],
    gPortSram[];

#define GBA_EWRAM(ofs) ((unsigned int)gPortEwram + (ofs))
#define GBA_IWRAM(ofs) ((unsigned int)gPortIwram + (ofs))
#define GBA_IO(ofs) ((unsigned int)gPortIo + (ofs))
#define GBA_PLTT(ofs) ((unsigned int)gPortPltt + (ofs))
#define GBA_VRAM(ofs) ((unsigned int)gPortVram + (ofs))
#define GBA_OAM(ofs) ((unsigned int)gPortOam + (ofs))
#define GBA_ROM(ofs) ((unsigned int)gPortRom + (ofs))
#define GBA_SRAM(ofs) ((unsigned int)gPortSram + (ofs))
#endif

#endif
