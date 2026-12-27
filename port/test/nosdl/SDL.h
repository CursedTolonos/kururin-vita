// A stand-in for SDL2 in the headless test builds (port/reloc.mk): the names port/src uses, so that
// they build without a 32-bit SDL2. Nothing here opens a window or a sound device (every attempt
// fails), so these builds only run with --headless.
#ifndef NOSDL_H
#define NOSDL_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef uint8_t Uint8;
typedef uint32_t Uint32;
typedef uint64_t Uint64;
typedef int32_t SDL_Keycode;
typedef struct { int value; } SDL_atomic_t;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_GameController SDL_GameController;
typedef struct SDL_Joystick SDL_Joystick;
typedef Uint32 SDL_AudioDeviceID;
typedef struct {
    int freq, format, channels, samples;
    void (*callback)(void *, Uint8 *, int);
} SDL_AudioSpec;
typedef struct {
    Uint32 type;
    struct { int repeat; struct { SDL_Keycode sym; int mod; } keysym; } key;
    struct { int button; } cbutton;
    struct { int which; } cdevice;
    struct { int event; } window;
} SDL_Event;
enum {
    SDL_INIT_VIDEO, SDL_INIT_EVENTS, SDL_INIT_GAMECONTROLLER, SDL_INIT_AUDIO, SDL_WINDOW_RESIZABLE,
    SDL_WINDOW_FULLSCREEN_DESKTOP, SDL_WINDOWPOS_CENTERED, SDL_DISABLE, SDL_ENABLE, SDL_TRUE,
    SDL_PIXELFORMAT_XBGR8888, SDL_TEXTUREACCESS_STREAMING, SDL_MESSAGEBOX_ERROR, AUDIO_S16SYS, KMOD_ALT,
    SDL_QUIT = 0x100, SDL_KEYDOWN, SDL_CONTROLLERBUTTONDOWN, SDL_CONTROLLERDEVICEADDED,
    SDL_CONTROLLERDEVICEREMOVED, SDL_WINDOWEVENT, SDL_WINDOWEVENT_FOCUS_LOST, SDL_WINDOWEVENT_FOCUS_GAINED,
    SDL_WINDOWEVENT_EXPOSED, SDLK_F11, SDLK_RETURN, SDLK_ESCAPE
};
#define SDL_HINT_RENDER_SCALE_QUALITY ""
#define NONE(type, name, ...) static inline type name { return __VA_ARGS__; }
NONE(int, SDL_Init(Uint32 f), (void)f, -1)
NONE(int, SDL_InitSubSystem(Uint32 f), (void)f, -1)
static inline void SDL_Quit(void) {}
NONE(const char *, SDL_GetError(void), "this test build has no SDL: use --headless")
NONE(SDL_Window *, SDL_CreateWindow(const char *t, int x, int y, int w, int h, Uint32 f), (void)t, (void)x, (void)y, (void)w, (void)h, (void)f, NULL)
NONE(SDL_Renderer *, SDL_CreateRenderer(SDL_Window *w, int i, Uint32 f), (void)w, (void)i, (void)f, NULL)
NONE(SDL_Texture *, SDL_CreateTexture(SDL_Renderer *r, Uint32 f, int a, int w, int h), (void)r, (void)f, (void)a, (void)w, (void)h, NULL)
NONE(int, SDL_ShowCursor(int t), (void)t, 0)
NONE(int, SDL_SetHint(const char *a, const char *b), (void)a, (void)b, 0)
NONE(int, SDL_RenderSetLogicalSize(SDL_Renderer *r, int w, int h), (void)r, (void)w, (void)h, 0)
NONE(int, SDL_RenderSetIntegerScale(SDL_Renderer *r, int b), (void)r, (void)b, 0)
NONE(int, SDL_UpdateTexture(SDL_Texture *t, const void *r, const void *p, int n), (void)t, (void)r, (void)p, (void)n, 0)
NONE(int, SDL_SetRenderDrawColor(SDL_Renderer *r, int a, int b, int c, int d), (void)r, (void)a, (void)b, (void)c, (void)d, 0)
NONE(int, SDL_RenderClear(SDL_Renderer *r), (void)r, 0)
NONE(int, SDL_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const void *a, const void *b), (void)r, (void)t, (void)a, (void)b, 0)
static inline void SDL_RenderPresent(SDL_Renderer *r) { (void)r; }
NONE(int, SDL_SetWindowFullscreen(SDL_Window *w, Uint32 f), (void)w, (void)f, 0)
static inline void SDL_SetWindowTitle(SDL_Window *w, const char *t) { (void)w, (void)t; }
NONE(Uint32, SDL_GetWindowFlags(SDL_Window *w), (void)w, 0)
NONE(int, SDL_WaitEventTimeout(SDL_Event *e, int ms), (void)e, (void)ms, 0)
NONE(int, SDL_PollEvent(SDL_Event *e), (void)e, 0)
NONE(SDL_GameController *, SDL_GameControllerOpen(int i), (void)i, NULL)
static inline void SDL_GameControllerClose(SDL_GameController *c) { (void)c; }
NONE(SDL_Joystick *, SDL_GameControllerGetJoystick(SDL_GameController *c), (void)c, NULL)
NONE(int, SDL_JoystickInstanceID(SDL_Joystick *j), (void)j, -1)
NONE(int, SDL_ShowSimpleMessageBox(Uint32 f, const char *t, const char *m, SDL_Window *w), (void)f, (void)t, (void)m, (void)w, 0)
NONE(char *, SDL_GetBasePath(void), NULL)
static inline void SDL_free(void *p) { free(p); }
static inline Uint64 SDL_GetPerformanceCounter(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (Uint64)t.tv_sec * 1000000000u + (Uint64)t.tv_nsec;
}
NONE(Uint64, SDL_GetPerformanceFrequency(void), 1000000000u)
NONE(Uint32, SDL_GetTicks(void), (Uint32)(SDL_GetPerformanceCounter() / 1000000u))
static inline void SDL_Delay(Uint32 ms) {
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 };
    nanosleep(&t, NULL);
}
NONE(SDL_AudioDeviceID, SDL_OpenAudioDevice(const char *d, int c, const SDL_AudioSpec *w, SDL_AudioSpec *h, int a), (void)d, (void)c, (void)w, (void)h, (void)a, 0)
static inline void SDL_CloseAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int p) { (void)d, (void)p; }
static inline void SDL_LockAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline void SDL_UnlockAudioDevice(SDL_AudioDeviceID d) { (void)d; }
NONE(int, SDL_AtomicGet(SDL_atomic_t *a), __atomic_load_n(&a->value, __ATOMIC_SEQ_CST))
NONE(int, SDL_AtomicSet(SDL_atomic_t *a, int v), __atomic_exchange_n(&a->value, v, __ATOMIC_SEQ_CST))
NONE(int, SDL_AtomicAdd(SDL_atomic_t *a, int v), __atomic_fetch_add(&a->value, v, __ATOMIC_SEQ_CST))
#endif
