// Same-subnet discovery for one-code UDP. Broadcast only a per-join random
// question. The reply is a room fingerprint, never the invitation or IP.
#include "sha1.h"
#define ROOM_PORT 34719
static int localListener=-1;
static int privateEndpoint(SceNetSockaddrIn *a){
    const unsigned char *b=(const unsigned char*)&a->sin_addr;
    return a->sin_port && (b[0]==10 || (b[0]==172 && (b[1]&240)==16) ||
        (b[0]==192 && b[1]==168) || (b[0]==169 && b[1]==254) || b[0]==127);
}
static void fingerprint(const unsigned char *question,const unsigned char *room,unsigned char *out){
    unsigned char data[29];
    char hash[41];
    memcpy(data,question,20);memcpy(data+20,room,9);
    Sha1Hex(data,sizeof data,hash);
    memcpy(out,"KR7A",4);memcpy(out+4,hash,16);
}
static void listenLocal(void){
    static const unsigned char any[4]={0};
    SceNetSockaddrIn a=endpoint(any,ROOM_PORT);
    localListener=datagram();
    if(localListener>=0 && sceNetBind(localListener,(SceNetSockaddr*)&a,sizeof a)<0)
        closefd(&localListener);
}
static void answerLocal(void){
    for(int k=0;k<8 && localListener>=0;k++){
        unsigned char q[21],reply[20];SceNetSockaddrIn from={0};unsigned len=sizeof from;
        int n=sceNetRecvfrom(localListener,q,sizeof q,0,(SceNetSockaddr*)&from,&len);
        if(n<0)break;
        if(n!=20 || memcmp(q,"KR7Q",4) || !privateEndpoint(&from))continue;
        fingerprint(q,direct.own,reply);
        udpTo(&from,reply,sizeof reply);
    }
}
// Only the matching host replies with the expected fingerprint. Keep the
// STUN endpoint intact for the internet path if LAN discovery times out.
static int findLocal(SceNetSockaddrIn *found){
    unsigned char q[20]={'K','R','7','Q'},expected[20];
    if(sceKernelGetRandomNumber(q+4,16)<0)return 0;
    fingerprint(q,ticket,expected);
    int on=1;
    if(sceNetSetsockopt(direct.fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_BROADCAST,&on,sizeof on)<0)return 0;
    static const unsigned char all[4]={255,255,255,255};
    SceNetSockaddrIn dest=endpoint(all,ROOM_PORT);
    for(int attempt=0;attempt<3;attempt++){
        if(sceNetSendto(direct.fd,q,sizeof q,0,(SceNetSockaddr*)&dest,sizeof dest)<0)break;
        unsigned begin=SDL_GetTicks();
        while(SDL_GetTicks()-begin<360){
            if(buttons()&O)return -1;
            unsigned char b[21];SceNetSockaddrIn from={0};unsigned len=sizeof from;
            int n=sceNetRecvfrom(direct.fd,b,sizeof b,0,(SceNetSockaddr*)&from,&len);
            if(n==20 && privateEndpoint(&from) && !memcmp(b,expected,20)){
                *found=from;
                return 1;
            }
            SDL_Delay(6);
        }
    }
    return 0;
}
