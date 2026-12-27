// The headless test builds' config.c: no kururin.ini, no keys, no gamepads (see SDL.h here)
#include "../../src/port.h"

void Port_LoadConfig(const char *path) { (void)path; }
uint16_t Port_KeyboardBits(void) { return 0; }
uint16_t Port_GamepadBits(void *controller) { (void)controller; return 0; }
uint16_t Port_KeyBits(int32_t key) { (void)key; return 0; }
uint16_t Port_GamepadButtonBits(int button) { (void)button; return 0; }
