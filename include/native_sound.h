#pragma once
#include <stdint.h>
struct MusicPlayerInfo;
void m4aSoundInit(void);
void m4aSoundMain(void);
void m4aSoundVSync(void);
void m4aSoundVSyncOff(void);
void m4aSoundVSyncOn(void);
void m4aSoundMode(uint32_t);
void m4aSongNumStart(uint16_t);
void m4aSongNumStartOrChange(uint16_t);
void m4aSongNumStartOrContinue(uint16_t);
void m4aMPlayStop(struct MusicPlayerInfo *);
int NativePlayerActive(struct MusicPlayerInfo *);
extern unsigned nativeMaxChannels;
