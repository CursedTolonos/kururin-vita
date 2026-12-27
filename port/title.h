// The title's own small OBJ font is already in VRAM. Render straight into
// the 240x160 picture, before scaling, without consuming the game's OAM.
extern int VitaTitleMode;
static void panel(int x,int y,int w,int h,uint32_t color){
    for(int row=0;row<h;row++)
        for(int col=0;col<w;col++)gPortScreen[(y+row)*240+x+col]=color;
}
static void badge(int x,int y,int w,int h,uint32_t color){
    panel(x+3,y,w-6,h,color);
    panel(x+1,y+1,w-2,h-2,color);
    panel(x,y+3,w,h-6,color);
}
static void typeGame(int cx,int y,const char *text,uint32_t top,uint32_t bottom,int spacing){
    const uint8_t *tiles=(const uint8_t*)(uintptr_t)(VRAM_START+0x10000);
    int left=cx-(int)((strlen(text)-1)*spacing+8)/2;
    for(int pass=0;pass<2;pass++){
        int x=left;
        for(const unsigned char *c=(const unsigned char*)text;*c;c++,x+=spacing){
            if(*c<=32||*c>126)continue;
            const uint8_t *tile=tiles+(*c-32)*32;
            for(int j=0;j<8;j++)for(int i=0;i<8;i++){
                int v=(tile[j*4+i/2]>>((i&1)*4))&15;
                if(v && x+i>=0 && x+i<239)
                    gPortScreen[(y+j+!pass)*240+x+i+!pass]=pass?(j<4?top:bottom):0x641831;
            }
        }
    }
}
static void VitaTitleDraw(void){
    if(!VitaTitleMode)return;
    const uint32_t violet=0x822421,navy=0x591428,cream=0xeaffff,lemon=0x4afaff,sky=0xfff180;
    if(VitaTitleMode==1){
        badge(46,102,88,19,violet);
        badge(47,102,86,17,cream);
        badge(48,103,84,15,0x443eff);
        badge(49,104,82,13,violet);
        typeGame(90,106,"PS VITA",cream,lemon,8);
        for(int x=56;x<=124;x+=68){
            panel(x-2,110,5,1,lemon);
            panel(x,108,1,5,lemon);
            panel(x,110,1,1,cream);
        }
        return;
    }
    badge(9,6,222,149,navy);
    badge(10,7,220,146,cream);
    badge(11,8,218,144,0x447afe);
    badge(13,10,214,140,navy);
    badge(16,13,208,19,violet);
    typeGame(120,18,"KURU KURU KURURIN",cream,lemon,9);
    typeGame(120,38,"PS Vita port by",cream,cream,8);
    typeGame(120,50,"CursedTolonos",lemon,lemon,9);
    typeGame(120,63,"github.com/CursedTolonos",sky,sky,8);
    panel(31,77,178,1,violet);
    typeGame(120,83,"Original game",lemon,lemon,8);
    typeGame(120,95,"Nintendo / Eighting",cream,cream,8);
    typeGame(120,109,"Unofficial fan port",sky,sky,8);
    typeGame(120,120,"Not endorsed by either",sky,sky,8);
    typeGame(120,136,"SELECT / BACK",cream,lemon,8);
}

