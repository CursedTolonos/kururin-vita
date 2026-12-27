// Direct Vita rooms. All participants run the same game and ROM.
#include "port.h"
#include <SDL.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/kernel/rng.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#define PORTNO 34718
#define HALF_DELAY 4
#define DELAY (2*HALF_DELAY)
#define X SCE_CTRL_CROSS
#define O SCE_CTRL_CIRCLE
#define START SCE_CTRL_START
#define UP SCE_CTRL_UP
#define DOWN SCE_CTRL_DOWN
#define LEFT SCE_CTRL_LEFT
#define RIGHT SCE_CTRL_RIGHT
#define SQ SCE_CTRL_SQUARE
#define TRI SCE_CTRL_TRIANGLE
extern SDL_Renderer *OnlineRenderer(void);
static SDL_Renderer *screen;
static int listener=-1, peers[4]={-1,-1,-1,-1}, count, me;
static unsigned frame, lastButtons;
static unsigned char ticket[10];
static const char alphabet[]="0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static char code[17];
static int disconnected;
static struct {
    unsigned sent,resent,received,waits,peak,players,frames;
    const char *status;
} stats;
static unsigned repeatAt;
static int touched,tx,ty;
static void pollTouch(void){
    static int held;
    SceTouchData data={0};
    touched=0;
    if(sceTouchPeek(SCE_TOUCH_PORT_FRONT,&data,1)<=0)return;
    if(!data.reportNum){held=0;return;}
    if(!held){tx=data.report[0].x/2;ty=data.report[0].y/2;touched=1;}
    held=1;
}
static int inside(int x,int y,int w,int h){
    return touched && tx>=x && tx<x+w && ty>=y && ty<y+h;
}
static int running;
typedef uint16_t Row[12];
typedef Row Batch[4];
static Batch history[DELAY+1];
static int initNet(void){
    static int ok;
    static unsigned char pool[512*1024] __attribute__((aligned(64)));
    if(ok) return 1;
    if(sceSysmoduleIsLoaded(SCE_SYSMODULE_NET)!=0 && sceSysmoduleLoadModule(SCE_SYSMODULE_NET)<0) return 0;
    SceNetInitParam p={pool,sizeof pool,0};
    if(sceNetInit(&p)<0) return 0;
    sceNetCtlInit();
    return ok=1;
}
static void closefd(int *fd){
    if(*fd>=0) sceNetSocketClose(*fd);
    *fd=-1;
}
static void stopDirect(void);
static void pumpDirect(void);
static void unmapRoom(void);
void OnlineClose(void){
    running=0; disconnected=0;
    closefd(&listener);
    for(int i=0;i<4;i++) closefd(&peers[i]);
    stopDirect();
    unmapRoom();
    count=me=0;
    memset(ticket,0,sizeof ticket);
}
static unsigned buttons(void){
    SceCtrlData p={0};
    SDL_PumpEvents();
    sceCtrlPeekBufferPositive(0,&p,1);
    return p.buttons;
}
static unsigned key(void){
    pumpDirect();
    SDL_Delay(12);
    unsigned b=buttons(), k=b&~lastButtons;
    pollTouch();
    unsigned dirs=b&(UP|DOWN|LEFT|RIGHT);
    unsigned now=SDL_GetTicks();
    if(!dirs || (dirs&k))repeatAt=now+330;
    else if((int32_t)(now-repeatAt)>=0){k|=dirs;repeatAt=now+100;}
    lastButtons=b;
    return k;
}
static int nonblock(int fd){
    int on=1;
    sceNetSetsockopt(fd,SCE_NET_IPPROTO_TCP,SCE_NET_TCP_NODELAY,&on,4);
    return sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&on,4)>=0;
}
static int pending(int r){
    int e=((unsigned)r>>16)==0x8041 ? r&255 : (-r)&255;
    return e==35 || e==36 || e==37 || (r==-1 && *sceNetErrnoLoc()==SCE_NET_EAGAIN);
}
static int transfer(int fd,void *buf,int bytes,int sending,unsigned timeout){
    unsigned start=SDL_GetTicks();
    char *p=buf;
    while(bytes){
        int n=sending?sceNetSend(fd,p,bytes,0):sceNetRecv(fd,p,bytes,0);
        if(n>0){ bytes-=n; p+=n; continue; }
        if(!n || (!pending(n) && !(sending && !running && ((n&255)==57 || n==-57)))) return 0;
        if(SDL_GetTicks()-start>=timeout) return 0;
        unsigned b=buttons();
        if((!running && (b&O)) || ((b&(START|SCE_CTRL_SELECT))==(START|SCE_CTRL_SELECT))) return 0;
        SDL_Delay(2);
    }
    return 1;
}
static int openSocket(unsigned char *ip){
    int fd=sceNetSocket("kururin",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,0);
    if(fd<0) return -1;
    SceNetSockaddrIn a={0};
    a.sin_len=sizeof a; a.sin_family=SCE_NET_AF_INET; a.sin_port=sceNetHtons(PORTNO);
    if(!nonblock(fd)) goto fail;
    if(ip){
        memcpy(&a.sin_addr,ip,4);
        int rc=sceNetConnect(fd,(SceNetSockaddr*)&a,sizeof a);
        if(rc<0 && !pending(rc)) goto fail;
    }else{
        int on=1;
        sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_REUSEADDR,&on,4);
        if(sceNetBind(fd,(SceNetSockaddr*)&a,sizeof a)<0 || sceNetListen(fd,4)<0) goto fail;
    }
    return fd;
fail:
    closefd(&fd);
    return -1;
}
// Four address bytes, five fresh session bytes and a typo check. Codes are not private.
static unsigned char check(void){
    unsigned c=37;
    for(int i=0;i<9;i++) c=(c*31+ticket[i])&255;
    return c;
}
static void encode(void){
    ticket[9]=check();
    unsigned bits=0,n=0,j=0;
    for(int i=0;i<10;i++){
        bits=(bits<<8)|ticket[i]; n+=8;
        while(n>=5){n-=5; code[j++]=alphabet[(bits>>n)&31];}
    }
    code[16]=0;
}
static int decode(void){
    unsigned bits=0,n=0,j=0;
    for(int i=0;i<16;i++){
        const char *q=strchr(alphabet,code[i]);
        if(!code[i] || !q) return 0;
        bits=(bits<<5)|(unsigned)(q-alphabet); n+=5;
        if(n>=8){n-=8;ticket[j++]=bits>>n;}
    }
    return ticket[9]==check() && ticket[0] && ticket[0]<224;
}
// Simple 5x7 type for the 960x544 overlay.
static const unsigned char font[][5]={
{62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},
{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30},
{126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},
{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},
{127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
{127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},
{63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},{7,8,112,8,7},
{97,81,73,69,67},{0,96,96,0,0},{8,8,8,8,8},{32,16,8,4,2},{0,0,0,0,0}};
#define WHITE 0xf3f7ff
#define MINT 0x57f4c5
#define INK 0x101938
#define GOLD 0xffce68
#define FADE 0xb4c5eb
static void box(int x,int y,int w,int h,unsigned col){
    SDL_Rect r={x,y,w,h};
    SDL_SetRenderDrawColor(screen,col>>16,col>>8,col,255);
    SDL_RenderFillRect(screen,&r);
}
static void label(int x,int y,int s,unsigned col,const char *t){
    static const char chars[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.-/ ";
    SDL_Rect pixels[128];
    int used=0;
    SDL_SetRenderDrawColor(screen,col>>16,col>>8,col,255);
    for(;*t;t++,x+=6*s){
        const char *q=strchr(chars,*t);
        if(!q)continue;
        for(int i=0;i<5;i++){
            unsigned bits=font[q-chars][i];
            for(int j=0;j<7;){
                if(!(bits&(1u<<j))){j++;continue;}
                int first=j++;
                while(j<7 && (bits&(1u<<j)))j++;
                pixels[used++]=(SDL_Rect){x+i*s,y+first*s,s,(j-first)*s};
                if(used==128){SDL_RenderFillRects(screen,pixels,used);used=0;}
            }
        }
    }
    if(used)SDL_RenderFillRects(screen,pixels,used);
}
static void page(const char *title,const char *hint){
    box(0,0,960,544,INK);
    box(0,0,960,8,MINT);
    label(52,42,3,MINT,"KURURIN  /  VERSUS");
    label(802,42,3,FADE,"V1.14");
    label(52,90,6,WHITE,title);
    box(52,470,856,2,0x354570);
    label(52,493,3,FADE,hint);
}
static void message(const char *title,const char *hint){
    page(title,"O  BACK");
    label(52,244,3,GOLD,hint);
    SDL_RenderPresent(screen);
    lastButtons=buttons();
    while(!(key()&(O|X))) {}
}
static void showCode(int length){
    char str[20]; int p=0;
    for(int i=0;i<16;i++){
        if(i && !(i%4)) str[p++]=' ';
        str[p++]=i<length?code[i]:'-';
    }
    str[p]=0;
    label(54,164,6,GOLD,str);
}
static int enterCode(void){
    int pos=0,n=0;
    int cursor=0,bad=0;
    for(;;){
        page("ENTER CODE","X TYPE   L/R EDIT   SQUARE ERASE   O BACK");
        showCode(n);
        int x0=54+36*(cursor+cursor/4);
        box(x0,212,30,5,bad?0xff7878:MINT);
        if(bad)label(530,106,3,0xff9090,"CHECK CODE AND RETYPE");
        for(int i=0;i<32;i++){
            int x=54+(i%8)*107,y=232+(i/8)*56;
            box(x,y,100,51,i==pos?MINT:0x233359);
            label(x+40,y+11,4,i==pos?INK:WHITE,(char[]){alphabet[i],0});
        }
        SDL_RenderPresent(screen);
        unsigned k=key();
        if(inside(52,153,684,68)){
            for(int i=0;i<16;i++)
                if(inside(50+36*(i+i/4),153,36,68) && i<=n)cursor=i;
        }
        if(inside(54,232,856,224)){pos=(ty-232)/56*8+(tx-54)/107;k|=X;}
        if(inside(491,474,245,70))k|=SQ;
        if(inside(736,474,224,70))k|=O;
        if(k&O) return 0;
        if(k&LEFT) pos=(pos+31)%32;
        if(k&RIGHT) pos=(pos+1)%32;
        if(k&UP) pos=(pos+24)%32;
        if(k&DOWN) pos=(pos+8)%32;
        if((k&SCE_CTRL_LTRIGGER)&&cursor>0)cursor--;
        if((k&SCE_CTRL_RTRIGGER)&&cursor<n&&cursor<15)cursor++;
        if((k&SQ)&&n){
            if(cursor==n)cursor--;
            memmove(code+cursor,code+cursor+1,n-cursor-1);
            n--;bad=0;continue;
        }
        if(k&X){
            code[cursor]=alphabet[pos];
            if(cursor==n)n++;
            if(cursor<15)cursor++;
            if(n==16){
                if(decode())return 1;
                bad=1;
            }
        }
    }
}
static void diagnostics(void){
    char line[64];
    for(;;){
        page("CONNECTION REPORT","O BACK     NO CODES OR ADDRESSES SAVED");
        label(52,166,4,GOLD,stats.status?stats.status:"NO UDP SESSION YET");
        snprintf(line,sizeof line,"PLAYERS  %u      FRAMES  %u",stats.players,stats.frames);
        label(52,228,3,WHITE,line);
        snprintf(line,sizeof line,"RECORDS SENT  %u     RECEIVED  %u",stats.sent,stats.received);
        label(52,281,3,WHITE,line);
        snprintf(line,sizeof line,"RETRANSMISSIONS  %u",stats.resent);
        label(52,334,3,WHITE,line);
        snprintf(line,sizeof line,"WAITS OVER 16 MS  %u    MAX  %u MS",stats.waits,stats.peak);
        label(52,387,3,WHITE,line);
        SDL_RenderPresent(screen);
        unsigned k=key();
        if((k&(O|SCE_CTRL_SELECT))||inside(0,470,960,74))return;
    }
}
#include "router.h"
static void status(const char *title,const char *detail){
    page(title,"O  CANCEL");
    label(52,258,4,MINT,detail);
    SDL_RenderPresent(screen);
}
static int host(void){
    if(sceKernelGetRandomNumber(ticket+4,5)<0) return 0;
    encode();
    if(listener<0)listener=openSocket(NULL);
    if(listener<0) return 0;
    count=1;
    unsigned redraw=1;
    for(;;){
        if(router.kind && (int32_t)(router.until-SDL_GetTicks())<5000) return -2;
        if(redraw){
            char s[48];
            page("YOUR ROOM CODE","START  BEGIN MATCH      O  CLOSE ROOM");
            showCode(16);
            snprintf(s,sizeof s,"%d / 4 PLAYERS",count);
            label(54,262,5,MINT,s);
            label(54,335,3,WHITE,count==1?"WAITING FOR A FRIEND":"PRESS START WHEN EVERYONE IS HERE");
            label(54,401,3,FADE,"SHARE ONLY WITH FRIENDS. CODE INCLUDES IP.");
            SDL_RenderPresent(screen);
            redraw=0;
        }
        unsigned k=key();
        if(k&O) return -1;
        // A guest has nothing to send between greeting and start.
        for(int i=1;i<count;){
            char c;
            int n=sceNetRecv(peers[i],&c,1,0);
            if(n<0 && pending(n)){i++;continue;}
            closefd(&peers[i]);
            peers[i]=peers[--count]; peers[count]=-1; redraw=1;
        }
        if((k&START)&&count>1) break;
        if(count==4) continue;
        SceNetSockaddrIn remote;
        unsigned len=sizeof remote;
        int fd=sceNetAccept(listener,(SceNetSockaddr*)&remote,&len);
        if(fd<0) continue;
        unsigned char hello[12],ack=0x4b;
        if(nonblock(fd) && transfer(fd,hello,12,0,1500) && !memcmp(hello,"K2",2)
           && !memcmp(hello+2,ticket,10) && transfer(fd,&ack,1,1,500)){
            peers[count++]=fd; redraw=1;
        }else closefd(&fd);
    }
    closefd(&listener);
    for(int i=1;i<count;i++){
        unsigned char start[2]={i,count};
        if(!transfer(peers[i],start,2,1,2000)) return 0;
    }
    return 1;
}
static int join(void){
    status("CONNECTING","LOOKING FOR THE HOST");
    peers[0]=openSocket(ticket);
    if(peers[0]<0) return 0;
    unsigned char hello[12]={'K','2'},ack,start[2];
    memcpy(hello+2,ticket,10);
    if(!transfer(peers[0],hello,12,1,10000) || !transfer(peers[0],&ack,1,0,10000) || ack!=0x4b) return 0;
    status("IN THE ROOM","WAITING FOR THE HOST TO START");
    if(!transfer(peers[0],start,2,0,300000)) return 0;
    me=start[0];count=start[1];
    return me>0 && me<count && count<=4;
}
#include "direct.h"
int OnlineMatchActive(void){ return running; }
int OnlineLobby(void){
    OnlineClose();
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START);
    screen=OnlineRenderer();
    if(!screen) return 0;
    Port_AudioPause(true);
    lastButtons=buttons();
    repeatAt=SDL_GetTicks()+330;
    int sel=0,other=0;
    while(1){
        page(other?"OTHER MODES":"PLAY TOGETHER","X OPEN     SELECT DETAILS     O BACK");
        const char *names[]={"CREATE A ROOM","JOIN A ROOM","EXCHANGE CODES","OTHER MODES"};
        const char *older[]={"HOST ONLINE","HOST ON WI-FI","JOIN WITH CODE","BACK"};
        const char *hint[]={"SHARE YOUR ROOM CODE WITH FRIENDS","ENTER THE CODE FROM YOUR FRIEND",
                            "TRY THIS IF JOINING WITH ONE CODE FAILS","MORE WAYS TO PLAY TOGETHER"};
        for(int i=0;i<4;i++){
            box(52,155+i*65,856,56,sel==i?MINT:0x233359);
            label(78,168+i*65,4,sel==i?INK:WHITE,other?older[i]:names[i]);
        }
        label(52,435,3,FADE,other?"HOST ONLINE REQUESTS TEMPORARY ROUTER ACCESS":hint[sel]);
        SDL_RenderPresent(screen);
        unsigned k=key();
        if(k&SCE_CTRL_SELECT){diagnostics();continue;}
        if(inside(52,155,856,260)){sel=(ty-155)/65;k|=X;}
        if(inside(190,470,330,74)){diagnostics();continue;}
        if(inside(542,470,390,74))k|=O;
        if(k&O){if(other){other=sel=0;continue;}break;}
        if(k&UP) sel=(sel+3)%4;
        if(k&DOWN) sel=(sel+1)%4;
        if(!(k&X)) continue;
        if(sel==3){other=!other;sel=0;continue;}
        if(!initNet()){stats.status="NETWORK INIT FAILED";message("WI-FI UNAVAILABLE","CHECK YOUR NETWORK CONNECTION");continue;}
        int result;
        if(!other){
            memset(&stats,0,sizeof stats);
            stats.status="LOBBY CANCELLED";
            result=sel==2?directLobby():oneCode(sel==0);
            if(result == 1){
                stats.players=count;
                int nearby=0;
                for(int i=0;i<direct.n;i++)nearby+=privateEndpoint(&direct.p[i].addr);
                stats.status=me?(nearby?"GUEST / LOCAL WI-FI":"GUEST / INTERNET"):
                    !nearby?"HOST / INTERNET":nearby==direct.n?"HOST / LOCAL WI-FI":"HOST / MIXED";
            }else if(!result)stats.status="CONNECTION FAILED";
            else if(result==-2)stats.status="ROOM EXPIRED";
        }
        else if(sel==2){
            if(!enterCode()) continue;
            result=join();
        }else{
            status("OPENING ROOM",sel==0?"CHECKING YOUR ROUTER":"CHECKING WI-FI");
            listener=openSocket(NULL);
            if(listener<0){message("ROOM UNAVAILABLE","CLOSE OTHER ROOMS AND TRY AGAIN");continue;}
            int ok=address(sel==0);
            if(ok<=0){
                OnlineClose();
                if(!ok)message(sel==0?"HOSTING BLOCKED":"CHECK WI-FI",
                    sel==0?"TRY EXCHANGE CODES OR HOST ON WI-FI":"CONNECT BOTH VITAS TO THE SAME WI-FI");
                continue;
            }
            result=host();
        }
        if(result==1){
            memset(history,0,sizeof history);
            frame=0;running=1;
            break;
        }
        OnlineClose();
        if(result==-2) message("ROOM EXPIRED","HOST AGAIN TO GET A NEW CODE");
        if(!result && !(buttons()&O)) message("CANNOT CONNECT","CHECK CODES OR TRY ANOTHER CONNECTION MODE");
    }
    Port_AudioPause(false);
    return running?(count<<8)|me:0;
}
// Validate indices used in the original menus before handing records to the game.
static int valid(const Row p,int id){
    if((p[0]>>8)>10 || (p[0]&255)>2) return 0;
    if(id==0){
        if(p[0]==0x901) for(int i=0;i<4;i++) if(((p[6]>>(i*4))&15)>4) return 0;
        if((p[0]==0xa01 || p[0]==0xa02) && p[2]>2) return 0;
        if((p[0]>>8)==2 && p[0]!=0x201 && (p[2]<1||p[2]>2||p[3]>3)) return 0;
        if((p[0]>>8)==3 && (p[2]<1||p[2]>2||p[3]>10||p[4]>10)) return 0;
        if((p[0]>>8)==4 && (!(p[1]&255)||(p[1]&255)>11||(p[1]>>8)>4)) return 0;
        if(p[0]==0x502 && ((p[7]&255)!=12||(p[7]>>8)>=55)) return 0;
    }
    if((p[0]>>8)==5 && ((p[1]&15)>14 || (p[1]&112)>32)) return 0;
    return 1;
}
// Clients send immediately. The host collects four frames later, then everyone
// consumes the same batch after four more frames. Both transports deliver ordered records.
int OnlineExchange(const void *src,void *dst){
    if(disconnected) return 0;
    if(!running) return -1;
    if((buttons()&(START|SCE_CTRL_SELECT))==(START|SCE_CTRL_SELECT)) goto lost;
    Batch *now=&history[frame%(DELAY+1)];
    memcpy((*now)[me],src,sizeof(Row));
    if(me){
        if(!roomIO(0,(*now)[me],sizeof(Row),1,6000)) goto lost;
    }else if(frame>=HALF_DELAY){
        Batch *b=&history[(frame-HALF_DELAY)%(DELAY+1)];
        for(int i=1;i<count;i++)
            if(!roomIO(i,(*b)[i],sizeof(Row),0,6000) || !valid((*b)[i],i)) goto lost;
        for(int i=1;i<count;i++)
            if(!roomIO(i,b,count*sizeof(Row),1,6000)) goto lost;
    }
    memset(dst,0,sizeof(Batch));
    if(frame>=DELAY){
        if(me){
            if(!roomIO(0,dst,count*sizeof(Row),0,6000)) goto lost;
            for(int i=0;i<count;i++) if(!valid(((Row*)dst)[i],i)) goto lost;
        }else memcpy(dst,history[(frame-DELAY)%(DELAY+1)],count*sizeof(Row));
    }
    frame++;
    if(direct.active)stats.frames=frame;
    return ((1<<count)-1)|(me?0:128);
lost:
    if(direct.active && !direct.failed)stats.status="LINK ENDED";
    OnlineClose();
    disconnected=1;
    return 0;
}









