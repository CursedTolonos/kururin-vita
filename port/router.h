// Private to online.c. Talk only to the current IPv4 gateway. No public lookup service.
#include <strings.h>
#include <ctype.h>
enum { LEASE_SECONDS=300, MAP_PCP=1, MAP_PMP, MAP_UPNP };
static struct {
    unsigned char local[4], gw[4], nonce[12];
    char gateway[16], lan[16], control[512], service[96], label[32];
    int kind, httpPort, external, cleaning;
    unsigned until;
} router;
static int usable(const unsigned char *a){
    return a[0] && a[0]<224 && a[0]!=127 && a[0]!=10 &&
        !(a[0]==172 && (a[1]&240)==16) && !(a[0]==192 && a[1]==168) &&
        !(a[0]==100 && (a[1]&192)==64) && !(a[0]==169 && a[1]==254) &&
        !(a[0]==198 && (a[1]==18||a[1]==19)) &&
        !(a[0]==192 && a[1]==0 && (a[2]==0||a[2]==2)) &&
        !(a[0]==198 && a[1]==51 && a[2]==100) &&
        !(a[0]==203 && a[1]==0 && a[2]==113);
}
static int waitMore(unsigned end){
    return (int32_t)(end-SDL_GetTicks())>0 && (router.cleaning || !(buttons()&O));
}
static SceNetSockaddrIn endpoint(const void *ip,int port){
    SceNetSockaddrIn a={0};
    a.sin_len=sizeof a; a.sin_family=SCE_NET_AF_INET; a.sin_port=sceNetHtons(port);
    memcpy(&a.sin_addr,ip,4);
    return a;
}
static int datagram(void){
    int fd=sceNetSocket("room-map",SCE_NET_AF_INET,SCE_NET_SOCK_DGRAM,0);
    int on=1;
    if(fd>=0 && sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&on,4)<0) closefd(&fd);
    return fd;
}
static unsigned get16(const unsigned char *p){return 256u*p[0]+p[1];}
static unsigned get32(const unsigned char *p){return get16(p)*65536u+get16(p+2);}
static void put16(unsigned char *p,unsigned n){p[0]=n>>8;p[1]=n;}
static void put32(unsigned char *p,unsigned n){put16(p,n>>16);put16(p+2,n);}
static void mapped(unsigned char *p,const unsigned char *ip){
    p[10]=p[11]=255;memcpy(p+12,ip,4);
}
static int query(const unsigned char *req,int size,unsigned char *reply){
    int fd=datagram(), result=0;
    if(fd<0) return 0;
    SceNetSockaddrIn dest=endpoint(router.gw,5351);
    for(int attempt=0;attempt<(router.cleaning?1:2) && !result;attempt++){
        if(sceNetSendto(fd,req,size,0,(SceNetSockaddr*)&dest,sizeof dest)<0) break;
        unsigned end=SDL_GetTicks()+(router.cleaning?120:300+attempt*300);
        while(waitMore(end)){
            SceNetSockaddrIn from={0}; unsigned len=sizeof from;
            int n=sceNetRecvfrom(fd,reply,256,0,(SceNetSockaddr*)&from,&len);
            if(n>=8 && !memcmp(&from.sin_addr,router.gw,4) && from.sin_port==dest.sin_port &&
                reply[0]==req[0] && reply[1]==(128|req[1])){result=n;break;}
            SDL_Delay(8);
        }
    }
    closefd(&fd);
    return result;
}
static int lease(int kind,int port,unsigned seconds){
    router.kind=kind;router.external=port;
    router.until=SDL_GetTicks()+1000*(seconds>LEASE_SECONDS?LEASE_SECONDS:seconds);
    return port==PORTNO && seconds>=30;
}
static int pcp(unsigned lifetime){
    unsigned char req[60]={2,1}, reply[256];
    put32(req+4,lifetime); mapped(req+8,router.local);
    memcpy(req+24,router.nonce,12);req[36]=6;
    put16(req+40,PORTNO);put16(req+42,lifetime?PORTNO:router.external);
    int n=query(req,sizeof req,reply);
    if(n<60 || reply[3]!=0 || memcmp(req+24,reply+24,13) || get16(reply+40)!=PORTNO || !lifetime) return 0;
    unsigned char prefix[12]={0};prefix[10]=prefix[11]=255;
    if(!lease(MAP_PCP,get16(reply+42),get32(reply+4)) ||
        memcmp(reply+44,prefix,12) || !usable(reply+56)) return 0;
    memcpy(ticket,reply+56,4);
    return 1;
}
static int pmp(unsigned lifetime){
    unsigned char req[12]={0}, reply[256];
    if(lifetime){
        if(query(req,2,reply)!=12 || get16(reply+2) || !usable(reply+8)) return 0;
        memcpy(ticket,reply+8,4);
    }
    req[1]=2; put16(req+4,PORTNO);put16(req+6,lifetime?PORTNO:0);put32(req+8,lifetime);
    int n=query(req,sizeof req,reply);
    return lifetime && n==16 && !get16(reply+2) && get16(reply+8)==PORTNO &&
        lease(MAP_PMP,get16(reply+10),get32(reply+12));
}
// SSDP locations and control URLs must stay on the gateway. Never follow redirects.
static int location(const char *url,char *path,int *port){
    if(strncasecmp(url,"http://",7)) return 0;
    url+=7;
    size_t n=strlen(router.gateway);
    if(strncmp(url,router.gateway,n)) return 0;
    url+=n;
    int p=80;
    if(*url==':'){
        url++;p=0;
        while(isdigit((unsigned char)*url)){p=p*10+(*url++-'0'); if(p>65535)return 0;}
    }
    if(!p || *url!='/' || strlen(url)>=512) return 0;
    for(const char *s=url;*s;s++) if((unsigned char)*s<=32) return 0;
    strcpy(path,url);*port=p;
    return 1;
}
static int discover(char *path){
    int fd=datagram();
    if(fd<0)return 0;
    static const unsigned char group[4]={239,255,255,250};
    SceNetSockaddrIn dest=endpoint(group,1900);
    const char request[]="M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
       "MAN: \"ssdp:discover\"\r\nMX: 1\r\nST: upnp:rootdevice\r\n\r\n";
    int ok=0;
    for(int i=0;i<2&&!ok;i++){
        sceNetSendto(fd,request,sizeof request-1,0,(SceNetSockaddr*)&dest,sizeof dest);
        unsigned end=SDL_GetTicks()+1150;
        while(waitMore(end)){
            char msg[2048];SceNetSockaddrIn from={0};unsigned len=sizeof from;
            int n=sceNetRecvfrom(fd,msg,sizeof msg-1,0,(SceNetSockaddr*)&from,&len);
            if(n>0 && !memcmp(&from.sin_addr,router.gw,4)){
                msg[n]=0;
                for(char *s=strtok(msg,"\r\n");s;s=strtok(NULL,"\r\n")){
                    if(strncasecmp(s,"location:",9))continue;
                    s+=9;s+=strspn(s," \t");
                    if(location(s,path,&router.httpPort)){ok=1;break;}
                }
            }
            if(ok)break;
            SDL_Delay(8);
        }
    }
    closefd(&fd);return ok;
}
static char response[49152];
static int http(const char *path,const char *action,const char *body){
    char request[4096], extra[512]={0};
    if(action) snprintf(extra,sizeof extra,"Content-Type: text/xml; charset=\"utf-8\"\r\n"
        "SOAPAction: \"%s#%s\"\r\nContent-Length: %u\r\n",router.service,action,(unsigned)strlen(body));
    int size=snprintf(request,sizeof request,"%s %s HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\n%s\r\n%s",
          action?"POST":"GET",path,router.gateway,router.httpPort,extra,body);
    if(size<0 || size>=(int)sizeof request)return 0;
    int fd=sceNetSocket("room-http",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,0);
    if(fd<0)return 0;
    int sent=0,used=0,rc=0;
    response[0]=0;
    SceNetSockaddrIn dst=endpoint(router.gw,router.httpPort);
    if(!nonblock(fd))goto done;
    int c=sceNetConnect(fd,(SceNetSockaddr*)&dst,sizeof dst);
    if(c<0&&!pending(c))goto done;
    unsigned end=SDL_GetTicks()+(router.cleaning?500:1800);
    while(waitMore(end)){
        if(sent<size){
            int n=sceNetSend(fd,request+sent,size-sent,0);
            if(n>0){sent+=n;continue;}
            if(!pending(n)&&(n&255)!=57 && n!=-57)goto done;
        }else{
            int n=sceNetRecv(fd,response+used,sizeof response-1-used,0);
            if(n>0){
                used+=n;response[used]=0;
                if(used==(int)sizeof response-1)goto done;
                if(strstr(response,"\r\n\r\n") && (strstr(response,"</root>")||strstr(response,"</s:Envelope>")))break;
                continue;
            }
            if(!n)break;
            if(!pending(n))goto done;
        }
        SDL_Delay(6);
    }
    if(strstr(response,"\r\n\r\n"))sscanf(response,"HTTP/%*d.%*d %3d",&rc);
done:
    closefd(&fd);
    return rc;
}
static int field(const char *text,const char *name,char *out,size_t cap){
    char tag[80],endtag[80];
    snprintf(tag,sizeof tag,"<%s>",name);snprintf(endtag,sizeof endtag,"</%s>",name);
    const char *s=strstr(text,tag);
    if(!s)return 0;
    s+=strlen(tag);const char *end=strstr(s,endtag);
    if(!end)return 0;
    while(s<end && isspace((unsigned char)*s))s++;
    while(end>s && isspace((unsigned char)end[-1]))end--;
    if(end<=s || (size_t)(end-s)>=cap)return 0;
    memcpy(out,s,end-s);out[end-s]=0;
    return 1;
}
static int service(void){
    char path[512],url[512];
    if(!discover(path) || http(path,NULL,"")!=200)return 0;
    char *start=response;
    while((start=strstr(start,"<service>"))){
        char *end=strstr(start,"</service>");
        if(!end)return 0;
        *end=0;
        if(field(start,"serviceType",router.service,sizeof router.service) &&
          (!strcmp(router.service,"urn:schemas-upnp-org:service:WANIPConnection:1") ||
           !strcmp(router.service,"urn:schemas-upnp-org:service:WANIPConnection:2") ||
           !strcmp(router.service,"urn:schemas-upnp-org:service:WANPPPConnection:1")) &&
           field(start,"controlURL",url,sizeof url)){
            if(!strncasecmp(url,"http://",7))return location(url,router.control,&router.httpPort);
            for(char *s=url;*s;s++)if((unsigned char)*s<=32)return 0;
            if(*url=='/')strcpy(router.control,url);
            else{
                strrchr(path,'/')[1]=0;
                if(strlen(path)+strlen(url)>=sizeof router.control)return 0;
                strcpy(router.control,path);strcat(router.control,url);
            }
            return 1;
        }
        start=end+10;
    }
    return 0;
}
static int soap(const char *action,const char *args){
    char body[2048];
    int n=snprintf(body,sizeof body,"<?xml version=\"1.0\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
        "<u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>",action,router.service,args,action);
    if(n<0||n>=(int)sizeof body)return 0;
    return http(router.control,action,body);
}
#define MAPKEY "<NewRemoteHost></NewRemoteHost><NewExternalPort>34718</NewExternalPort><NewProtocol>TCP</NewProtocol>"
static int upnp(void){
    char ip[16],err[16],args[768];
    if(!service() || soap("GetExternalIPAddress","")!=200 ||
        !field(response,"NewExternalIPAddress",ip,sizeof ip) ||
        sceNetInetPton(SCE_NET_AF_INET,ip,ticket)!=1 || !usable(ticket)) return 0;
    // 714 means the port has no current entry. Never overwrite another rule.
    if(soap("GetSpecificPortMappingEntry",MAPKEY)!=500 || !field(response,"errorCode",err,sizeof err) ||
        strcmp(err,"714")) return 0;
    snprintf(router.label,sizeof router.label,"Kururin-%02X%02X%02X%02X",router.nonce[0],router.nonce[1],router.nonce[2],router.nonce[3]);
    snprintf(args,sizeof args,MAPKEY "<NewInternalPort>34718</NewInternalPort>"
        "<NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
        "<NewPortMappingDescription>%s</NewPortMappingDescription>"
        "<NewLeaseDuration>%d</NewLeaseDuration>",router.lan,router.label,LEASE_SECONDS);
    return soap("AddPortMapping",args)==200 && lease(MAP_UPNP,PORTNO,LEASE_SECONDS);
}
static void unmapRoom(void){
    if(!router.kind)return;
    router.cleaning=1;
    if((int32_t)(router.until-SDL_GetTicks())>0){
        if(router.kind==MAP_PMP)pmp(0);
        if(router.kind==MAP_PCP)pcp(0);
        if(router.kind==MAP_UPNP){
            char label[64],ip[16],port[8];
            if(soap("GetSpecificPortMappingEntry",MAPKEY)==200 &&
                field(response,"NewPortMappingDescription",label,sizeof label) && !strcmp(label,router.label) &&
                field(response,"NewInternalClient",ip,sizeof ip) && !strcmp(ip,router.lan) &&
                field(response,"NewInternalPort",port,sizeof port) && !strcmp(port,"34718"))
                soap("DeletePortMapping",MAPKEY);
        }
    }
    router.kind=router.cleaning=0;
}
static int address(int internet){
    SceNetCtlInfo info={0};
    memset(&router,0,sizeof router);
    if(sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS,&info)<0 ||
       sceNetInetPton(SCE_NET_AF_INET,info.ip_address,router.local)!=1 || !router.local[0])return 0;
    memcpy(ticket,router.local,4);
    if(!internet || usable(router.local))return 1;
    if(sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_DEFAULT_ROUTE,&info)<0 ||
       sceNetInetPton(SCE_NET_AF_INET,info.default_route,router.gw)!=1 || !router.gw[0] ||
       router.gw[0]>=224 || router.gw[0]==127 || sceKernelGetRandomNumber(router.nonce,12)<0)return 0;
    sceNetInetNtop(SCE_NET_AF_INET,router.local,router.lan,sizeof router.lan);
    sceNetInetNtop(SCE_NET_AF_INET,router.gw,router.gateway,sizeof router.gateway);
    if(pcp(LEASE_SECONDS))return 1;
    unmapRoom();
    if(buttons()&O)return -1;
    if(pmp(LEASE_SECONDS))return 1;
    unmapRoom();
    if(buttons()&O)return -1;
    if(upnp())return 1;
    return buttons()&O?-1:0;
}

