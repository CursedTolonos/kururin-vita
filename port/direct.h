// Optional direct UDP. A binding request only discovers our own address.
// In one-code rooms only the host needs STUN. Exchange Codes remains available.
#define WINDOW 32
typedef struct {
    unsigned when;
    int len;
    unsigned char data[sizeof(Batch)];
} Record;
typedef struct {
    SceNetSockaddrIn addr;
    unsigned char tag[3];
    unsigned last,hello,read,acked,written,lastGap;
    Record in[WINDOW],out[WINDOW];
    int seen,confirmed;
} Peer;
static struct {
    int fd,active,hosting,n,failed,serverCount,single,locked;
    unsigned challenge;
    struct {
        SceNetSockaddrIn addr;
        unsigned char tag[3];
        unsigned value,created;
    } pending[8];
    unsigned char own[10],query[20];
    SceNetSockaddrIn server[2];
    unsigned ping;
    Peer p[4];
} direct;
static int sameAddr(const SceNetSockaddrIn *a,const SceNetSockaddrIn *b){
    return a->sin_port==b->sin_port && a->sin_addr.s_addr==b->sin_addr.s_addr;
}
static void udpTo(SceNetSockaddrIn *to,const void *data,int n){
    sceNetSendto(direct.fd,data,n,0,(SceNetSockaddr*)to,sizeof *to);
}
#include "local_room.h"
static int binding(const unsigned char *b,int n,unsigned char *out){
    if(n<20 || get16(b)!=0x101 || get16(b+2)!=n-20 || memcmp(b+4,direct.query+4,16))return 0;
    for(int i=20;i+4<=n;){
        unsigned kind=get16(b+i),size=get16(b+i+2);i+=4;
        if(size>(unsigned)(n-i))return 0;
        if((kind==0x20||kind==1) && size==8 && b[i+1]==1){
            put16(out+4,get16(b+i+2)^(kind==0x20?0x2112:0));
            for(int j=0;j<4;j++)out[j]=b[i+4+j]^(kind==0x20?b[4+j]:0);
            return usable(out) && get16(out+4)>0;
        }
        i+=(size+3)&~3u;
    }
    return 0;
}
static void pingStun(void){
    if(sceKernelGetRandomNumber(direct.query+8,12)<0){direct.failed=1;return;}
    put16(direct.query,1);put32(direct.query+4,0x2112a442);
    for(int i=0;i<direct.serverCount;i++)udpTo(&direct.server[i],direct.query,20);
    direct.ping=SDL_GetTicks();
}
static int discoverDirect(void){
    direct.fd=datagram();
    if(direct.fd<0)return 0;
    direct.active=1;
    const char *names[]={"stun.cloudflare.com","stun.l.google.com"};
    int rid=sceNetResolverCreate("room",NULL,0);
    if(rid<0)return 0;
    for(int i=0;i<2;i++){
        SceNetInAddr a={0};
        if(sceNetResolverStartNtoa(rid,names[i],&a,2000000,1,0)>=0 && a.s_addr)
            direct.server[direct.serverCount++]=endpoint(&a,i?19302:3478);
    }
    sceNetResolverDestroy(rid);
    if(!direct.serverCount || sceKernelGetRandomNumber(direct.own+6,3)<0)return 0;
    for(int attempt=0;attempt<4;attempt++){
        pingStun();
        unsigned end=direct.ping+1000;
        while(waitMore(end)&&!direct.failed){
            unsigned char buf[1024]; SceNetSockaddrIn from={0};unsigned len=sizeof from;
            int n=sceNetRecvfrom(direct.fd,buf,sizeof buf,0,(SceNetSockaddr*)&from,&len);
            for(int i=0;i<direct.serverCount;i++){
                if(n>=20 && sameAddr(&from,&direct.server[i]) && binding(buf,n,direct.own))return 1;
            }
            SDL_Delay(8);
        }
        if(buttons()&O)return 0;
    }
    return 0;
}
// Room packets use a fixed header, cumulative acknowledgments and an ordered
// receive window. Retransmit missing frames; never skip or apply one twice.
static void emitPeer(Peer *p,int kind,unsigned seq,Record *r){
    unsigned char buf[18+sizeof(Batch)]={'K','D',3,kind};
    memcpy(buf+4,direct.own+6,3);memcpy(buf+7,p->tag,3);
    put32(buf+10,seq);put32(buf+14,p->read);
    if(r){memcpy(buf+18,r->data,r->len);r->when=SDL_GetTicks();}
    udpTo(&p->addr,buf,18+(r?r->len:0));
}
// Verify a return path before allocating a player slot. No guest-side STUN.
static void invitation(const SceNetSockaddrIn *from,const unsigned char *buf,unsigned now){
    int slot=-1;
    if(!from->sin_port || direct.locked || direct.n>=3)return;
    for(int i=0;i<direct.n;i++)
        if(sameAddr(from,&direct.p[i].addr))return;
    for(int i=0;i<8;i++){
        if(!direct.pending[i].value || now-direct.pending[i].created>5000){
            slot=i;continue;
        }
        if(!sameAddr(from,&direct.pending[i].addr) || memcmp(buf+4,direct.pending[i].tag,3))continue;
        if(buf[3]==8 && get32(buf+10)==direct.pending[i].value){
            Peer *p=&direct.p[direct.n++];
            p->addr=*from;memcpy(p->tag,buf+4,3);
            p->seen=p->confirmed=1;p->last=now;
            direct.pending[i].value=0;
            return;
        }
        slot=i;break;
    }
    if(slot<0 || buf[3]!=6)return;
    if(!direct.pending[slot].value || now-direct.pending[slot].created>5000){
        unsigned value;
        if(sceKernelGetRandomNumber(&value,sizeof value)<0 || !value)return;
        direct.pending[slot].value=value;
        direct.pending[slot].created=now;
        direct.pending[slot].addr=*from;
        memcpy(direct.pending[slot].tag,buf+4,3);
    }
    unsigned char reply[18]={'K','D',3,7};
    memcpy(reply+4,direct.own+6,3);memcpy(reply+7,buf+4,3);
    put32(reply+10,direct.pending[slot].value);
    udpTo(&direct.pending[slot].addr,reply,sizeof reply);
}
static void forgetGuest(int i){
    direct.n--;
    if(i!=direct.n)direct.p[i]=direct.p[direct.n];
    memset(&direct.p[direct.n],0,sizeof(Peer));
}
static void stopDirect(void){
    closefd(&localListener);
    if(!direct.active){memset(&direct,0,sizeof direct);return;}
    for(int i=0;i<direct.n;i++)emitPeer(&direct.p[i],4,0,NULL);
    closefd(&direct.fd);
    memset(&direct,0,sizeof direct);
}
static void pumpDirect(void){
    if(!direct.active || direct.failed)return;
    unsigned now=SDL_GetTicks();
    if(localListener>=0 && !running && !direct.locked)answerLocal();
    if(!running && direct.serverCount && now-direct.ping>=12000)pingStun();
    for(int k=0;k<64;k++){
        unsigned char buf[19+sizeof(Batch)]; SceNetSockaddrIn from={0};unsigned flen=sizeof from;
        int n=sceNetRecvfrom(direct.fd,buf,sizeof buf,0,(SceNetSockaddr*)&from,&flen);
        if(n<0)break;
        if(n<18||n>18+(int)sizeof(Batch)||memcmp(buf,"KD\3",3)||memcmp(buf+7,direct.own+6,3))continue;
        if(direct.single && !running && direct.hosting && n==18 && (buf[3]==6||buf[3]==8)){
            invitation(&from,buf,now);continue;
        }
        for(int i=0;i<direct.n;i++){
            Peer *p=&direct.p[i];
            if(!sameAddr(&p->addr,&from)||memcmp(buf+4,p->tag,3))continue;
            unsigned seq=get32(buf+10),ack=get32(buf+14);
            if(direct.single && !direct.hosting && !running && n==18 && buf[3]==7){
                direct.challenge=seq;emitPeer(p,8,seq,NULL);break;
            }
            if(buf[3]==9 && running && n==18){
                if(seq>=p->acked && seq<p->written){
                    Record *missing=&p->out[seq%WINDOW];
                    if(now-missing->when>=20){emitPeer(p,3,seq,missing);stats.resent++;}
                }
                break;
            }
            if(buf[3]<1 || buf[3]>5 || ack>p->written)break;
            if(ack>p->acked)p->acked=ack;
            p->seen=1;p->last=now;
            if(buf[3]==4){
                if(direct.single && direct.hosting && !running && !direct.locked){forgetGuest(i);break;}
                stats.status="PEER DISCONNECTED"; direct.failed=1;return;
            }
            if(buf[3]==(direct.hosting?1:2))p->confirmed=1;
            if(buf[3]==3 && n>18 && (direct.hosting?running:1)){
                if(seq-p->read<WINDOW){
                    if(seq!=p->read && !p->in[p->read%WINDOW].len && now-p->lastGap>=25){
                        emitPeer(p,9,p->read,NULL);p->lastGap=now;
                    }
                    Record *r=&p->in[seq%WINDOW];
                    if(!r->len){r->len=n-18;memcpy(r->data,buf+18,r->len);}
                }else if(seq<p->read)emitPeer(p,5,0,NULL);
            }
            break;
        }
    }
    for(int i=0;i<direct.n;i++){
        Peer *p=&direct.p[i];
        if(!running && now-p->hello>=300){
            if(direct.single && !direct.hosting && !p->confirmed){
                emitPeer(p,6,0,NULL);
                if(direct.challenge)emitPeer(p,8,direct.challenge,NULL);
            }else emitPeer(p,direct.hosting?2:1,0,NULL);
            p->hello=now;
        }
        for(unsigned j=p->acked;j<p->written;j++){
            Record *r=&p->out[j%WINDOW];
            if(now-r->when>=130){emitPeer(p,3,j,r);stats.resent++;}
        }
    }
}
static int directIO(int slot,void *buf,int bytes,int sending,unsigned timeout){
    Peer *p=&direct.p[direct.hosting?slot-1:0];
    unsigned start=SDL_GetTicks();
    while(SDL_GetTicks()-start<timeout){
        pumpDirect();
        if(direct.failed)return 0;
        if(sending){
            if(p->written-p->acked<WINDOW){
                unsigned seq=p->written++;
                Record *r=&p->out[seq%WINDOW];
                r->len=bytes;memcpy(r->data,buf,bytes);
                emitPeer(p,3,seq,r);stats.sent++;
                return 1;
            }
        }else{
            Record *r=&p->in[p->read%WINDOW];
            if(r->len){
                if(r->len!=bytes)return 0;
                unsigned elapsed=SDL_GetTicks()-start;
                if(elapsed>16)stats.waits++;
                if(elapsed>stats.peak)stats.peak=elapsed;
                stats.received++;
                memcpy(buf,r->data,bytes);r->len=0;p->read++;
                return 1;
            }
        }
        if((buttons()&(START|SCE_CTRL_SELECT))==(START|SCE_CTRL_SELECT))return 0;
        SDL_Delay(2);
    }
    stats.status="UDP TIMED OUT";direct.failed=1;
    return 0;
}
static int roomIO(int slot,void *buf,int bytes,int sending,unsigned timeout){
    if(direct.active)return directIO(slot,buf,bytes,sending,timeout);
    return transfer(peers[slot],buf,bytes,sending,timeout);
}
static int addFriend(void){
    if(!enterCode())return -1;
    if(!usable(ticket)||!get16(ticket+4)||!memcmp(ticket,direct.own,6))return 0;
    SceNetSockaddrIn a=endpoint(ticket,get16(ticket+4));
    for(int i=0;i<direct.n;i++)if(sameAddr(&a,&direct.p[i].addr))return 0;
    Peer *p=&direct.p[direct.n++];
    p->addr=a;memcpy(p->tag,ticket+6,3);
    p->last=SDL_GetTicks();
    return 1;
}
static int directLobby(void){
    page("EXCHANGE CODES","X  HOST     TRIANGLE  JOIN     O  BACK");
    label(52,188,3,WHITE,"EACH GUEST SWAPS CODES WITH THE HOST.");
    label(52,245,3,FADE,"CODE SERVICES CAN SEE YOUR INTERNET ADDRESS.");
    label(52,296,3,FADE,"GAME DATA GOES DIRECTLY BETWEEN VITAS.");
    label(52,371,3,GOLD,"ONLY SHARE CODES WITH TRUSTED FRIENDS.");
    SDL_RenderPresent(screen);
    for(;;){
        unsigned k=key();
        if(k&O)return -1;
        if(k&(X|TRI)){direct.hosting=!!(k&X);break;}
    }
    status("GETTING YOUR CODE","CONTACTING THE ROOM CODE SERVICE");
    if(!discoverDirect()){
        stats.status="STUN ADDRESS UNAVAILABLE";
        if(!(buttons()&O))message("COULD NOT GET A CODE","CHECK WI-FI OR TRY HOST ONLINE");
        return -1;
    }
    unsigned begin=SDL_GetTicks();
    for(;;){
        pumpDirect();
        if(direct.failed)return 0;
        int ready=0;
        for(int i=0;i<direct.n;i++){
            Peer *p=&direct.p[i];
            if(SDL_GetTicks()-p->last>60000)return 0;
            if(p->confirmed && SDL_GetTicks()-p->last<3000)ready++;
        }
        if(!direct.hosting && direct.n && direct.p[0].in[0].len){
            unsigned char start[2];
            if(!directIO(0,start,2,0,1000))return 0;
            me=start[0];count=start[1];
            return me>0 && me<count && count<=4;
        }
        if(SDL_GetTicks()-begin>300000)return -2;
        memcpy(ticket,direct.own,9);encode();
        page(direct.hosting?"HOST CODE":"YOUR GUEST CODE",direct.hosting?
            "X  ADD GUEST     START  PLAY     O  BACK":"X  ENTER HOST CODE     O  BACK");
        showCode(16);
        char s[44];snprintf(s,sizeof s,"%d / %d LINKED",ready,direct.n);
        label(52,260,5,MINT,s);
        label(52,348,3,WHITE,direct.hosting?"ENTER EACH GUEST CODE BEFORE STARTING.":"GIVE YOUR CODE TO THE HOST TOO.");
        if(direct.n) label(52,405,3,FADE,ready<direct.n?"CONNECTING DIRECTLY...":direct.hosting?"READY TO PLAY":"WAITING FOR HOST TO START");
        SDL_RenderPresent(screen);
        unsigned k=key();
        if(k&O)return -1;
        if((k&X)&&direct.n<(direct.hosting?3:1)){
            if(!addFriend() && !(buttons()&O)) message("CHECK THE CODE","USE A DIFFERENT PLAYER CODE");
            continue;
        }
        if(direct.hosting && (k&START)&&ready>0 && ready==direct.n){
            count=direct.n+1;
            for(int i=1;i<count;i++){
                unsigned char start[2]={i,count};
                if(!directIO(i,start,2,1,1000))return 0;
            }
            return 1;
        }
    }
}


// Host shares one code. Incoming UDP must be allowed by the host network.
static int oneCode(int hosting){
    int local=0;
    direct.single=1;
    direct.hosting=hosting;
    if(hosting){
        status("GETTING YOUR CODE","CONTACTING THE ROOM CODE SERVICE");
        if(!discoverDirect()){
            stats.status="STUN ADDRESS UNAVAILABLE";
        if(!(buttons()&O))message("COULD NOT GET A CODE","CHECK WI-FI AND TRY AGAIN");
            return -1;
        }
        memcpy(ticket,direct.own,9);encode();
        listenLocal();
    }else{
        if(!enterCode())return -1;
        if(!usable(ticket)||!get16(ticket+4))return 0;
        direct.fd=datagram();
        if(direct.fd<0)return 0;
        direct.active=1;
        if(sceKernelGetRandomNumber(direct.own+6,3)<0)return 0;
        Peer *p=&direct.p[0];
        status("CONNECTING","CHECKING LOCAL WI-FI");
        local=findLocal(&p->addr);
        if(local<0)return -1;
        if(!local)p->addr=endpoint(ticket,get16(ticket+4));
        memcpy(p->tag,ticket+6,3);
        direct.n=1;p->last=SDL_GetTicks();
    }
    unsigned begin=SDL_GetTicks();
    for(;;){
        pumpDirect();
        if(direct.failed)return 0;
        unsigned now=SDL_GetTicks();
        if(now-begin>=300000)return -2;
        if(hosting){
            for(int i=direct.n-1;i>=0;i--)
                if(now-direct.p[i].last>=10000)forgetGuest(i);
            page("YOUR ROOM CODE","START  BEGIN MATCH     O  CLOSE ROOM");
            showCode(16);
            char line[36];
            snprintf(line,sizeof line,"%d / 4 PLAYERS",direct.n+1);
            label(54,249,4,MINT,line);
            unsigned left=(300000-(now-begin)+999)/1000;
            snprintf(line,sizeof line,"%uM %02uS",left/60,left%60);
            label(665,250,4,FADE,line);
            for(int j=0;j<4;j++)box(54+215*j,298,199,9,j==0?GOLD:j<=direct.n?MINT:0x354570);
            label(54,334,3,WHITE,direct.n?"PRESS START WHEN EVERYONE IS HERE":"ASK FRIENDS TO JOIN A ROOM WITH THIS CODE");
            int nearby=0;
            for(int i=0;i<direct.n;i++)nearby+=privateEndpoint(&direct.p[i].addr);
            snprintf(line,sizeof line,"LOCAL %d   /   INTERNET %d",nearby,direct.n-nearby);
            label(54,401,3,FADE,direct.n?line:"PRIVATE CODE  /  CONTAINS YOUR IP");
        }else{
            Peer *p=&direct.p[0];
            if(p->in[0].len){
                unsigned char start[2];
                if(!directIO(0,start,2,0,1000))return 0;
                me=start[0];count=start[1];
                return me>0 && me<count && count<=4;
            }
            if(local && !p->confirmed && !direct.challenge && now-begin>2500){
                local=0;
                p->addr=endpoint(ticket,get16(ticket+4));
                p->hello=0;
            }
            if(now-p->last>20000){
                stats.status="NO HOST REPLY";
                message("NO HOST REPLY","CHECK CODE OR TRY EXCHANGE CODES");
                return -1;
            }
            page(p->confirmed?"IN THE ROOM":"CONNECTING","O  CANCEL");
            label(52,244,4,MINT,p->confirmed?"WAITING FOR HOST TO START":"LOOKING FOR THE ROOM");
            label(52,180,3,GOLD,local?"LOCAL WI-FI":"OVER THE INTERNET");
            if(!p->confirmed){
                box(52,312,856,10,0x354570);
                box(52,312,(now-begin)%20000*856/20000,10,MINT);
            }
        }
        SDL_RenderPresent(screen);
        unsigned k=key();
        if(k&O)return -1;
        if(hosting && direct.n && (k&START)){
            direct.locked=1;
            closefd(&localListener);
            count=direct.n+1;
            for(int i=1;i<count;i++){
                unsigned char start[2]={i,count};
                if(!directIO(i,start,2,1,1000))return 0;
            }
            return 1;
        }
    }
}
