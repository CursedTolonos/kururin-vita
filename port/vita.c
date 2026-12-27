#include "port.h"
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <psp2/power.h>
unsigned int _newlib_heap_size_user = 32*1024*1024;
unsigned int sceUserMainThreadStackSize = 1024*1024;
extern int game_main(int,char**);
int VitaHalfRefresh;
int main(int argc,char **argv) {
    scePowerSetArmClockFrequency(444);
    sceIoMkdir("ux0:data/kururin",0777);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    SceCtrlData startup = {0};
    sceCtrlPeekBufferPositive(0, &startup, 1);
    VitaHalfRefresh = (startup.buttons & SCE_CTRL_LTRIGGER) != 0;
    char *args[]={"kururin","--rom","ux0:data/kururin/baserom.gba","--save","ux0:data/kururin/kururin.sav",NULL};
#ifdef VITA_REPLAY
    char *test[]={"kururin","--rom","ux0:data/kururin/baserom.gba","--inputs","ux0:data/kururin/input.txt","--video","ux0:data/kururin/frames.txt","--shot","1700","--shot-dir","ux0:data/kururin",NULL};
    return game_main(11,test);
#endif
    return game_main(5,args);
}
void Port_InstallDivideHandler(void){}
void Port_LoadConfig(const char *path){}
uint16_t Port_KeyboardBits(void){
    SceCtrlData p={0};
    if(sceCtrlPeekBufferPositive(0,&p,1)<=0) return 0;
    const unsigned map[]={SCE_CTRL_CROSS,SCE_CTRL_SQUARE,SCE_CTRL_SELECT,SCE_CTRL_START,
        SCE_CTRL_RIGHT,SCE_CTRL_LEFT,SCE_CTRL_UP,SCE_CTRL_DOWN,SCE_CTRL_RTRIGGER,SCE_CTRL_LTRIGGER};
    unsigned k=0;
    for(int i=0;i<10;i++) if(p.buttons&map[i]) k|=1u<<i;
    if(p.buttons&SCE_CTRL_CIRCLE) k|=2;
    if(p.lx>184) k|=16;
    if(p.lx<72) k|=32;
    if(p.ly<72) k|=64;
    if(p.ly>184) k|=128;
    return k;
}
uint16_t Port_GamepadBits(void *controller){return 0;}
uint16_t Port_KeyBits(int32_t key){return 0;}
uint16_t Port_GamepadButtonBits(int button){return 0;}


#include <psp2/display.h>
// A late game step never triggers a burst of immediate presents.
void VitaWaitFrame(int draw) {
    static unsigned next, displayParity;
    static int started;
    unsigned now = sceDisplayGetVcount();
    if (!started) {
        next = now + 1;
        displayParity = (next & 1u) ^ !draw;
        started = 1;
    }
    if ((int)(now - next) > 0) next = now;
    if (VitaHalfRefresh && (next & 1u) != (displayParity ^ !draw)) ++next;
    while ((int)(next - now) > 0) {
        if (sceDisplayWaitVblankStart() < 0) break;
        now = sceDisplayGetVcount();
    }
    ++next;
}
