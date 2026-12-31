
#include "graphics.h"

#ifndef HOST_PREVIEW
#include <3ds.h>
#else
#define BIT(n) (1U<<(n))
enum {
 KEY_A=BIT(0),KEY_B=BIT(1),KEY_SELECT=BIT(2),KEY_START=BIT(3),
 KEY_DRIGHT=BIT(4),KEY_DLEFT=BIT(5),KEY_DUP=BIT(6),KEY_DDOWN=BIT(7),
 KEY_R=BIT(8),KEY_L=BIT(9),KEY_X=BIT(10),KEY_Y=BIT(11),
 KEY_ZL=BIT(14),KEY_ZR=BIT(15),KEY_TOUCH=BIT(20)
};
#endif

enum { M_BUTTONS, M_TOUCH, M_SENSORS, M_SCREEN, M_AUDIO };
static const char *modeNames[]={"BUTTONS & STICKS","TOUCHSCREEN","MOTION SENSORS","SCREEN & PIXELS","AUDIO TEST"};
static const char *tabNames[]={"BUTTONS","TOUCH","SENSORS","SCREEN","AUDIO"};
static const char *patternNames[]={"RED","GREEN","BLUE","WHITE","BLACK","GRADIENT"};
static const Color patternColors[]={0xFF0000,0x00FF00,0x0000FF,0xFFFFFF,0x000000,0x808080};

typedef struct { uint32_t key; const char *name; } KeyInfo;
static const KeyInfo keys[]={
 {KEY_A,"A"},{KEY_B,"B"},{KEY_X,"X"},{KEY_Y,"Y"},
 {KEY_DUP,"UP"},{KEY_DDOWN,"DOWN"},{KEY_DLEFT,"LEFT"},{KEY_DRIGHT,"RIGHT"},
 {KEY_L,"L"},{KEY_R,"R"},{KEY_ZL,"ZL"},{KEY_ZR,"ZR"},
 {KEY_START,"START"},{KEY_SELECT,"SELECT"}
};
#define NKEYS 14
#define PI_F 3.14159265358979323846f
#define AUDIO_RATE 32000
#define AUDIO_SAMPLES 32000
#define EXIT_HOLD_MS 1000

static int mode=M_BUTTONS;
static bool running=true;
static uint32_t held,down,tested;
static uint64_t nowMs,exitSince;
static bool exitHolding;
static int padX,padY,csX,csY;
static int padMinX,padMaxX,padMinY,padMaxY,csMinX,csMaxX,csMinY,csMaxY;
static float slider;
static int battery=-1,ptmLevel=-1;
static bool charging,irReady,isNew,accelReady,gyroReady;
static bool wifiKnown,wifi;
static int volume=-1;

static int tx,ty;
static bool touching,touchSeen,stroke,suppressTouch;
static uint8_t ink[320*240];
static uint8_t coverage[12][16];
static int covered;

static int accel[3],gyro[3];
static float smoothA[3]={0,0,-512};
static bool accelSampled;
static float roll,pitch,zeroRoll,zeroPitch;
#define GHIST 140
static int gyroHist[GHIST][3];
static int gyroIndex;

static int pattern;
static bool screenActive;

static bool audioReady,audioTried,audioPlaying;
static int audioChannel=-1;
static uint32_t audioTested;
static uint64_t audioStart;
static int32_t audioError;
static const char *audioNames[]={"LEFT","RIGHT","BOTH"};

static void audioInit(void);
static void audioPlay(int channel);
static void audioStop(void);

static float synthRaw(int i){
    float t=(float)i/AUDIO_RATE;
    float v=0;
    const float starts[3]={0,.16f,.32f};
    const float freqs[3]={523.251f,659.255f,783.991f};
    for(int n=0;n<3;n++){
        float u=t-starts[n];
        if(u>=0)v+=.18f*fminf(1,u/.012f)*expf(-u*4.5f)*sinf(2*PI_F*freqs[n]*u);
    }
    float tail=(float)(AUDIO_SAMPLES-1-i)/(AUDIO_RATE*.08f);
    return v*clampf(tail,0,1);
}

static float synth(int i){
    static float cache[AUDIO_SAMPLES];
    static bool ready;
    if(!ready){
        for(int n=0;n<AUDIO_SAMPLES;n++)cache[n]=synthRaw(n);
        ready=true;
    }
    return cache[i];
}

static int testedCount(void){
    int n=0;for(int i=0;i<NKEYS;i++)if(tested&keys[i].key)n++;return n;
}
static void resetControls(void){
    tested=0;
    padMinX=padMaxX=padMinY=padMaxY=0;
    csMinX=csMaxX=csMinY=csMaxY=0;
}
static void clearCanvas(void){
    memset(ink,0,sizeof(ink));memset(coverage,0,sizeof(coverage));
    covered=0;stroke=false;
}
static void paint(int x,int y){
    for(int j=-3;j<=3;j++)for(int i=-3;i<=3;i++){
        int px=x+i,py=y+j;
        if(i*i+j*j<=10&&px>=0&&px<320&&py>=0&&py<240)ink[py*320+px]=1;
    }
    int cx=x/20,cy=y/20;
    if(!coverage[cy][cx]){coverage[cy][cx]=1;covered++;}
}
static void paintLine(int x0,int y0,int x1,int y1){
    int dx=abs(x1-x0),sx=x0<x1?1:-1;
    int dy=-abs(y1-y0),sy=y0<y1?1:-1;
    int err=dx+dy;
    for(;;){
        paint(x0,y0);
        if(x0==x1&&y0==y1)break;
        int e=2*err;
        if(e>=dy){err+=dy;x0+=sx;}
        if(e<=dx){err+=dx;y0+=sy;}
    }
}
static void setMode(int m){
    if(mode==M_AUDIO&&m!=M_AUDIO)audioStop();
    mode=m;stroke=false;
    if(m==M_TOUCH)suppressTouch=true;
    if(m==M_SCREEN){pattern=0;screenActive=false;}
    if(m==M_AUDIO&&!audioTried)audioInit();
}
static void batteryString(char *b,size_t n){
    if(battery>=0)fmt(b,n,"%d%%%s",battery,charging?" +":"");
    else if(ptmLevel>=0)fmt(b,n,"%d/5 bars",ptmLevel);
    else fmt(b,n,"N/A");
}
static Color batteryColor(void){
    if(charging)return EMERALD;
    if(battery>=0&&battery<=15)return CORAL;
    if(battery>=0&&battery<=35)return GOLD;
    return CYAN;
}
static void header(void){
    Canvas *c=&top;char b[64];
    rect(c,0,0,400,240,BG);
    roundrect(c,7,6,15,15,4,CYAN);
    rect(c,11,12,7,3,INK);rect(c,13,10,3,7,INK);
    text(c,F_BOLD,28,8,WHITE,"HW TESTER");
    int hx=28+textw(F_BOLD,"HW TESTER")+9;
    rect(c,hx,7,1,13,BORDER);
    text(c,F_BODY,hx+9,9,CYAN,modeNames[mode]);
    batteryString(b,sizeof(b));
    int bw=textw(F_BOLD,b);
    right(c,F_BOLD,392,8,batteryColor(),b);
    int bx=392-bw-23;
    frame(c,bx,8,16,10,MUTED);rect(c,bx+16,11,2,4,MUTED);
    int level=battery>=0?battery:(ptmLevel>=0?ptmLevel*20:0);
    rect(c,bx+2,10,12*level/100,6,batteryColor());
    rect(c,6,27,388,1,BORDER);
}

static Color keyFill(uint32_t k){
    if(held&k)return CYAN;
    if(tested&k)return 0x1D4B50;
    return 0x263A51;
}
static void keyRound(int x,int y,int r,uint32_t k,const char *label){
    if(held&k)disc(&top,x,y,r+2,0xA5FAFF);
    else disc(&top,x,y,r+1,0x3B536B);
    disc(&top,x,y,r,keyFill(k));
    center(&top,F_BOLD,x,y-5,(held&k)?INK:WHITE,label);
}
static void keyRect(int x,int y,int w,int h,uint32_t k,const char *label){
    roundrect(&top,x,y,w,h,4,keyFill(k));
    center(&top,F_SMALL,x+w/2,y+(h-7)/2,(held&k)?INK:WHITE,label);
}
static void stickTarget(Canvas *c,int cx,int cy,int r,int x,int y,bool active){
    disc(c,cx,cy,r,BORDER);disc(c,cx,cy,r-1,INK);
    ring(c,cx,cy,r/2,0x21364B);
    line(c,cx-r+2,cy,cx+r-2,cy,0x294158,false);
    line(c,cx,cy-r+2,cx,cy+r-2,0x294158,false);
    if(!active){center(c,F_SMALL,cx,cy-3,DIM,"N/A");return;}
    float nx=x/156.0f,ny=y/156.0f;
    float mag=sqrtf(nx*nx+ny*ny);
    if(mag>1){nx/=mag;ny/=mag;}
    int px=cx+(int)lroundf(nx*(r-4)),py=cy-(int)lroundf(ny*(r-4));
    Color col=(abs(x)>12||abs(y)>12)?CYAN:TEAL;
    line(c,px-6,py,px+6,py,col,false);
    line(c,px,py-6,px,py+6,col,false);
    ring(c,px,py,4,col);
    disc(c,px,py,1,WHITE);
}
static void drawButtonsTop(void){
    Canvas *c=&top;char b[80];
    card(c,6,32,240,160);

    keyRect(20,37,57,16,KEY_ZL,"ZL");
    keyRect(175,37,57,16,KEY_ZR,"ZR");
    keyRect(14,55,70,16,KEY_L,"L");
    keyRect(168,55,70,16,KEY_R,"R");

    roundrect(c,11,72,230,115,13,0x3A526A);
    roundrect(c,12,73,228,113,12,0x1B2D42);

    /* Circle Pad and D-pad on the left. */
    disc(c,39,99,20,0x0B1725);
    disc(c,39,99,17,0x344A60);
    int px=39+(int)lroundf(clampf(padX/156.0f,-1,1)*9);
    int py=99-(int)lroundf(clampf(padY/156.0f,-1,1)*9);
    disc(c,px,py,10,(abs(padX)>12||abs(padY)>12)?CYAN:0x7890A6);
    ring(c,px,py,6,0x1B2D42);

    rect(c,32,132,14,43,0x0B1725);
    rect(c,17,147,44,13,0x0B1725);
    keyRect(33,131,13,14,KEY_DUP,"");
    keyRect(33,160,13,14,KEY_DDOWN,"");
    keyRect(18,146,14,13,KEY_DLEFT,"");
    keyRect(46,146,14,13,KEY_DRIGHT,"");
    rect(c,33,146,13,13,0x263A51);
    line(c,39,134,36,139,(held&KEY_DUP)?INK:WHITE,false);
    line(c,39,134,42,139,(held&KEY_DUP)?INK:WHITE,false);
    line(c,39,170,36,165,(held&KEY_DDOWN)?INK:WHITE,false);
    line(c,39,170,42,165,(held&KEY_DDOWN)?INK:WHITE,false);
    line(c,22,152,27,149,(held&KEY_DLEFT)?INK:WHITE,false);
    line(c,22,152,27,155,(held&KEY_DLEFT)?INK:WHITE,false);
    line(c,55,152,50,149,(held&KEY_DRIGHT)?INK:WHITE,false);
    line(c,55,152,50,155,(held&KEY_DRIGHT)?INK:WHITE,false);

    roundrect(c,73,81,105,76,5,0x0B1725);
    rect(c,77,85,97,68,0x10283B);
    center(c,F_BOLD,125,101,CYAN,isNew?"NEW 3DS":"3DS");
    FMT(b,"%d / %d",testedCount(),NKEYS);
    center(c,F_MED,125,118,WHITE,b);
    center(c,F_SMALL,125,139,MUTED,"buttons tested");

    keyRect(73,165,49,15,KEY_SELECT,"SELECT");
    keyRect(129,165,49,15,KEY_START,"START");

    /* C-Stick sits above the face buttons. */
    disc(c,208,91,11,0x0B1725);
    int qx=208+(int)lroundf(clampf(csX/156.0f,-1,1)*5);
    int qy=91-(int)lroundf(clampf(csY/156.0f,-1,1)*5);
    disc(c,qx,qy,7,(irReady&&(abs(csX)>12||abs(csY)>12))?CYAN:0x8A9BAD);

    keyRound(208,119,9,KEY_X,"X");
    keyRound(227,138,9,KEY_A,"A");
    keyRound(208,157,9,KEY_B,"B");
    keyRound(189,138,9,KEY_Y,"Y");

    for(int i=0;i<2;i++){
        int y=32+i*82;
        card(c,251,y,143,78);
        text(c,F_SMALL,259,y+7,MUTED,i?"C-STICK":"CIRCLE PAD");
        int x=i?csX:padX,yy=i?csY:padY;
        bool ok=!i||irReady;
        stickTarget(c,283,y+45,27,x,yy,ok);
        if(ok){
            FMT(b,"X %+d",x);text(c,F_BOLD,317,y+28,WHITE,b);
            FMT(b,"Y %+d",yy);text(c,F_BOLD,317,y+45,WHITE,b);
            int mag=(int)lroundf(clampf(sqrtf((float)(x*x+yy*yy))/156.0f,0,1)*100);
            FMT(b,"%d%%",mag);text(c,F_SMALL,317,y+62,CYAN,b);
        }else{
            text(c,F_SMALL,317,y+30,GOLD,"Unavailable");
            text(c,F_SMALL,317,y+44,MUTED,"New 3DS only");
        }
    }

    card(c,6,197,191,38);
    text(c,F_SMALL,14,203,MUTED,"3D SLIDER");
    FMT(b,"%d%%",(int)lroundf(slider*100));
    right(c,F_BOLD,189,202,WHITE,b);
    bar(c,14,220,175,7,slider,CYAN);

    card(c,202,197,192,38);
    text(c,F_SMALL,210,203,MUTED,battery>=0?"BATTERY":"BATTERY (FALLBACK)");
    batteryString(b,sizeof(b));
    right(c,F_BOLD,386,202,batteryColor(),b);
    bar(c,210,220,176,7,(battery>=0?battery:(ptmLevel>=0?ptmLevel*20:0))/100.0f,batteryColor());
}

static void drawNav(void){
    Canvas *c=&bottom;
    for(int i=0;i<5;i++){
        int x=3+i*63;
        bool active=mode==i;
        roundrect(c,x,204,61,33,5,active?CYAN:PANEL2);
        center(c,F_SMALL,x+30,217,active?INK:WHITE,tabNames[i]);
    }
}
static void bottomHeader(const char *title){
    Canvas *c=&bottom;
    rect(c,0,0,320,240,BG);
    text(c,F_BOLD,8,10,WHITE,title);
    roundrect(c,263,4,53,24,5,0x71343F);
    center(c,F_BOLD,289,11,WHITE,"EXIT");
}

static void drawButtonsBottom(void){
    Canvas *c=&bottom;char b[100];
    bottomHeader("CONTROL CHECKLIST");
    card(c,5,32,310,91);
    for(int i=0;i<NKEYS;i++){
        int col=i%7,row=i/7;
        int x=10+col*43,y=38+row*29;
        uint32_t k=keys[i].key;
        roundrect(c,x,y,40,25,4,keyFill(k));
        center(c,F_SMALL,x+20,y+9,(held&k)?INK:WHITE,keys[i].name);
    }
    rect(c,12,102,8,8,CYAN);text(c,F_SMALL,24,103,MUTED,"Pressed");
    rect(c,76,102,8,8,0x1D4B50);text(c,F_SMALL,88,103,MUTED,"Tested");
    rect(c,137,102,8,8,0x263A51);text(c,F_SMALL,149,103,MUTED,"Untested");
    FMT(b,"%d/%d",testedCount(),NKEYS);
    right(c,F_SMALL,307,103,testedCount()==NKEYS?EMERALD:WHITE,b);

    card(c,5,127,310,43);
    text(c,F_SMALL,12,133,MUTED,"STICK RANGE");
    FMT(b,"Pad X %d..%d  Y %d..%d",padMinX,padMaxX,padMinY,padMaxY);
    text(c,F_SMALL,12,145,WHITE,b);
    if(irReady)FMT(b,"C-Stick X %d..%d  Y %d..%d",csMinX,csMaxX,csMinY,csMaxY);
    else FMT(b,"C-Stick, ZL and ZR unavailable");
    text(c,F_SMALL,12,157,WHITE,b);
    button(c,244,137,64,24,"RESET",false,CYAN);

    text(c,F_SMALL,8,178,MUTED,"Hold SELECT + START for 1 second to exit");
    FMT(b,"Wi-Fi: %s",!wifiKnown?"N/A":wifi?"Online":"Offline");
    right(c,F_SMALL,312,178,MUTED,b);
    text(c,F_SMALL,8,190,DIM,"Press every button and move both sticks in full circles.");
}

static void drawTouch(void){
    Canvas *c=&top;char b[100];
    card(c,6,32,250,202);
    center(c,F_SMALL,131,39,MUTED,"TOUCH COVERAGE");
    int ox=11,oy=51;
    /* 240 x 180 preview, 0.75 scale. */
    for(int y=0;y<180;y++)for(int x=0;x<240;x++){
        int sx=x*4/3,sy=y*4/3;
        Color col=0x0C1B2B;
        if(coverage[sy/20][sx/20])col=0x123C4B;
        if(ink[sy*320+sx])col=CYAN;
        if(x%15==0||y%15==0)col=mix(col,0x294158,90);
        c->px[(oy+y)*400+ox+x]=col;
    }
    if(touchSeen){
        int x=ox+tx*3/4,y=oy+ty*3/4;
        line(c,clampi(x-5,ox,ox+239),y,clampi(x+5,ox,ox+239),y,WHITE,false);
        line(c,x,clampi(y-5,oy,oy+179),x,clampi(y+5,oy,oy+179),WHITE,false);
    }

    card(c,261,32,133,202);
    text(c,F_SMALL,271,42,MUTED,touching?"TOUCHING":touchSeen?"LAST TOUCH":"WAITING FOR TOUCH");
    text(c,F_SMALL,271,62,MUTED,"X");
    text(c,F_SMALL,333,62,MUTED,"Y");
    if(touchSeen)FMT(b,"%d",tx);else FMT(b,"--");
    text(c,F_LARGE,271,75,CYAN,b);
    if(touchSeen)FMT(b,"%d",ty);else FMT(b,"--");
    text(c,F_LARGE,333,75,CYAN,b);

    text(c,F_SMALL,271,113,MUTED,"COVERAGE");
    FMT(b,"%d%%",covered*100/192);
    right(c,F_BOLD,384,111,WHITE,b);
    bar(c,271,128,113,6,covered/192.0f,CYAN);

    button(c,271,145,113,25,"Y   CLEAR",false,CYAN);
    button(c,271,176,113,25,"B   BACK",false,CYAN);
    center(c,F_SMALL,327,214,MUTED,"Draw across all edges");

    c=&bottom;
    for(int y=0;y<240;y++)for(int x=0;x<320;x++){
        Color col=0x0A1422;
        if(x%20==0||y%20==0)col=0x172A3D;
        if(x==0||y==0||x==319||y==239)col=0x36536B;
        if(ink[y*320+x])col=CYAN;
        c->px[y*400+x]=col;
    }
    if(touching){
        ring(c,tx,ty,5,WHITE);
    }
}

static void updateTilt(void){
    if(!accelReady)return;
    for(int i=0;i<3;i++){
        if(!accelSampled)smoothA[i]=(float)accel[i];
        else smoothA[i]+=.25f*((float)accel[i]-smoothA[i]);
    }
    accelSampled=true;
    float x=smoothA[0],y=smoothA[1],z=smoothA[2];
    roll=atan2f(x,sqrtf(y*y+z*z))*180/PI_F;
    pitch=atan2f(-y,sqrtf(x*x+z*z))*180/PI_F;
}

static void drawSensorsTop(void){
    Canvas *c=&top;char b[80];
    card(c,6,32,194,202);
    center(c,F_BOLD,103,40,WHITE,"ARTIFICIAL HORIZON");
    int cx=103,cy=137,r=80;
    float rr=roll-zeroRoll,pp=pitch-zeroPitch;
    float a=rr*PI_F/180,ca=cosf(a),sa=sinf(a);
    disc(c,cx,cy,r+3,BORDER);
    for(int y=-r;y<=r;y++)for(int x=-r;x<=r;x++){
        if(x*x+y*y>r*r)continue;
        float d=-x*sa+y*ca+pp*1.25f;
        Color col;
        if(!accelReady)col=INK;
        else if(d<0)col=mix(0x1769A0,0x2B9BC4,clampi((int)(d+100),0,100));
        else col=mix(0x9A6338,0x684329,clampi((int)d,0,100));
        if(accelReady&&fabsf(d)<1.1f)col=WHITE;
        else if(accelReady){
            float along=x*ca+y*sa;
            for(int k=-2;k<=2;k++)if(k&&fabsf(d-k*25)<.65f&&fabsf(along)<(abs(k)%2?20:30))col=0xD7E8F2;
        }
        c->px[(cy+y)*400+cx+x]=col;
    }
    line(c,cx-43,cy,cx-15,cy,GOLD,true);
    line(c,cx-15,cy,cx-8,cy+6,GOLD,true);
    line(c,cx+15,cy,cx+43,cy,GOLD,true);
    line(c,cx+15,cy,cx+8,cy+6,GOLD,true);
    disc(c,cx,cy,3,GOLD);

    card(c,205,32,189,202);
    center(c,F_BOLD,299,40,WHITE,"TILT BUBBLE");
    cx=299;cy=116;r=61;
    disc(c,cx,cy,r+2,BORDER);disc(c,cx,cy,r,INK);
    ring(c,cx,cy,r/3,0x294158);ring(c,cx,cy,2*r/3,0x294158);
    line(c,cx-r,cy,cx+r,cy,0x294158,false);
    line(c,cx,cy-r,cx,cy+r,0x294158,false);
    if(accelReady){
        float bx=rr/45,by=pp/45;
        float m=sqrtf(bx*bx+by*by);
        if(m>1){bx/=m;by/=m;}
        int x=cx+(int)lroundf(bx*(r-11)),y=cy+(int)lroundf(by*(r-11));
        Color col=(fabsf(rr)<3&&fabsf(pp)<3)?EMERALD:CYAN;
        disc(c,x,y,10,col);disc(c,x-3,y-3,3,mix(col,WHITE,150));
        FMT(b,"Roll %+.1f",rr);text(c,F_BOLD,216,190,WHITE,b);
        FMT(b,"Pitch %+.1f",pp);text(c,F_BOLD,216,211,WHITE,b);
        right(c,F_SMALL,384,216,MUTED,"degrees");
    }else center(c,F_BODY,cx,cy-5,GOLD,"Unavailable");
}

static void sensorRow(Canvas *c,int y,int axis,bool isGyro){
    char b[64];
    bool ok=isGyro?gyroReady:accelReady;
    int v=isGyro?gyro[axis]:accel[axis];
    const char *names[]={"X","Y","Z"};
    const Color cols[]={CORAL,EMERALD,BLUE};
    int x=isGyro?166:10;
    text(c,F_BOLD,x+5,y,cols[axis],names[axis]);
    if(ok)FMT(b,"%+d",v);else FMT(b,"N/A");
    right(c,F_BOLD,x+65,y,WHITE,b);
    if(ok){
        if(!isGyro)FMT(b,"%+.2fg",v/512.0f);
        else {
            const char *axes[]={"roll","pitch","yaw"};
            FMT(b,"%s",axes[axis]);
        }
    }else FMT(b,"--");
    right(c,F_SMALL,x+139,y+2,MUTED,b);
    int bx=x+5,by=y+14,bw=134;
    rect(c,bx,by,bw,3,BORDER);
    if(ok){
        float n=clampf(v/(isGyro?3000.0f:512.0f),-1,1);
        int len=(int)lroundf(fabsf(n)*(bw/2));
        if(n<0)rect(c,bx+bw/2-len,by,len,3,cols[axis]);
        else rect(c,bx+bw/2,by,len,3,cols[axis]);
    }
    rect(c,bx+bw/2,by-1,1,5,MUTED);
}

static void drawSensorsBottom(void){
    Canvas *c=&bottom;
    bottomHeader("MOTION SENSORS");
    card(c,5,31,153,91);card(c,161,31,154,91);
    text(c,F_SMALL,15,37,CYAN,"ACCELEROMETER");
    text(c,F_SMALL,171,37,CYAN,"GYROSCOPE");
    for(int i=0;i<3;i++){
        sensorRow(c,51+i*23,i,false);
        sensorRow(c,51+i*23,i,true);
    }
    card(c,5,126,310,40);
    line(c,11,146,309,146,BORDER,false);
    const Color cols[]={CORAL,EMERALD,BLUE};
    if(gyroReady){
        for(int a=0;a<3;a++)for(int i=1;i<GHIST;i++){
            int v0=gyroHist[(gyroIndex+i-1)%GHIST][a];
            int v1=gyroHist[(gyroIndex+i)%GHIST][a];
            int x0=10+(i-1)*300/(GHIST-1),x1=10+i*300/(GHIST-1);
            int y0=146-(int)(clampf(v0/3000.0f,-1,1)*16);
            int y1=146-(int)(clampf(v1/3000.0f,-1,1)*16);
            line(c,x0,y0,x1,y1,cols[a],false);
        }
    }else center(c,F_SMALL,160,142,GOLD,"Gyroscope unavailable");
    button(c,5,171,152,27,"SET LEVEL",false,CYAN);
    button(c,163,171,152,27,"RESET LEVEL",false,CYAN);
}

static Color patternPixel(int p,int x,int y,int w){
    if(p<5)return patternColors[p];
    int band=y/48;
    int v=x*255/(w-1);
    switch(band){
        case 0:return (Color)(v<<16|v<<8|v);
        case 1:return (Color)(v<<16);
        case 2:return (Color)(v<<8);
        case 3:return (Color)v;
        default:{
            int step=(x*16/w)*17;
            return (Color)(step<<16|step<<8|step);
        }
    }
}
static void fillPattern(Canvas *c,int p){
    if(p<5){rect(c,0,0,c->w,240,patternColors[p]);return;}
    for(int y=0;y<240;y++)for(int x=0;x<c->w;x++)
        c->px[y*400+x]=patternPixel(p,x,y,c->w);
}
static void swatches(Canvas *c,int x,int y,int w,int h,int gap){
    for(int i=0;i<6;i++){
        int xx=x+i*(w+gap);
        if(i==pattern)roundrect(c,xx-2,y-2,w+4,h+4,4,CYAN);
        for(int j=0;j<h;j++)for(int k=0;k<w;k++)
            c->px[(y+j)*400+xx+k]=patternPixel(i,k,j*240/h,w);
        frame(c,xx,y,w,h,BORDER);
    }
}
static void drawScreenMenu(void){
    Canvas *c=&top;
    card(c,6,32,388,202);
    center(c,F_MED,200,45,WHITE,"Dead pixel & backlight test");
    center(c,F_BODY,200,72,MUTED,"Both screens fill completely with each test pattern.");
    swatches(c,22,99,53,65,7);
    for(int i=0;i<6;i++)center(c,F_SMALL,22+i*60+26,174,MUTED,patternNames[i]);
    center(c,F_BOLD,200,201,CYAN,"A  Next pattern       B  Back to menu");

    c=&bottom;
    bottomHeader("SCREEN & PIXELS");
    card(c,5,32,310,112);
    text(c,F_BODY,15,43,WHITE,"Look for dots that stay dark or stay lit.");
    text(c,F_BODY,15,62,WHITE,"Use black to check for backlight bleed.");
    text(c,F_BODY,15,81,WHITE,"Use gradients to check for color banding.");
    text(c,F_SMALL,15,105,MUTED,"RED > GREEN > BLUE > WHITE > BLACK > GRADIENT");
    text(c,F_SMALL,15,124,MUTED,"After the gradient, the test returns to red.");
    button(c,5,153,310,43,"START FULL-SCREEN TEST",true,CYAN);
}

static void drawSpeaker(Canvas *c,int cx,int cy,bool active,const char *label){
    Color col=active?CYAN:0x365069;
    if(active){
        ring(c,cx,cy,48,0x12606D);
        ring(c,cx,cy,55,0x10404F);
    }
    roundrect(c,cx-34,cy-53,68,106,12,col);
    roundrect(c,cx-32,cy-51,64,102,10,INK);
    disc(c,cx,cy-29,12,col);disc(c,cx,cy-29,8,PANEL2);
    disc(c,cx,cy+13,25,col);disc(c,cx,cy+13,20,PANEL2);
    disc(c,cx,cy+13,9,active?CYAN:0x526B82);
    center(c,F_BOLD,cx,cy+64,active?CYAN:MUTED,label);
}
static void drawAudioTop(void){
    Canvas *c=&top;char b[100];
    card(c,6,32,388,202);
    bool l=audioPlaying&&(audioChannel==0||audioChannel==2);
    bool r=audioPlaying&&(audioChannel==1||audioChannel==2);
    drawSpeaker(c,67,126,l,"LEFT");
    drawSpeaker(c,333,126,r,"RIGHT");
    if(!audioReady){
        center(c,F_MED,200,76,GOLD,"Audio unavailable");
        center(c,F_BODY,200,108,WHITE,"Run DSP1 / Luma DSP dump");
        center(c,F_BODY,200,124,WHITE,"for audio test");
        FMT(b,"Error 0x%08lX",(unsigned long)(uint32_t)audioError);
        center(c,F_SMALL,200,151,MUTED,b);
        center(c,F_SMALL,200,177,MUTED,"Other tests remain available.");
        return;
    }
    center(c,F_MED,200,47,WHITE,audioPlaying?audioNames[audioChannel]:"STEREO TEST");
    center(c,F_SMALL,200,70,MUTED,audioPlaying?"Playing sine chime":"Ready to play");
    line(c,128,130,272,130,BORDER,false);
    int prevX=128,prevY=130;
    float elapsed=audioPlaying?(float)(nowMs-audioStart)/1000.0f:0;
    for(int i=0;i<=144;i++){
        int idx=clampi((int)(elapsed*AUDIO_RATE)+i*8-576,0,AUDIO_SAMPLES-1);
        float v=audioPlaying?synth(idx):0;
        int x=128+i,y=130-(int)lroundf(v*150);
        if(i)line(c,prevX,prevY,x,y,audioPlaying?CYAN:BORDER,false);
        prevX=x;prevY=y;
    }
    center(c,F_SMALL,200,181,MUTED,"C5  >  E5  >  G5");
    if(volume>=0)FMT(b,"Volume %d%%",volume*100/63);else FMT(b,"Volume N/A");
    center(c,F_BODY,200,204,WHITE,b);
}
static void drawAudioBottom(void){
    Canvas *c=&bottom;
    bottomHeader("AUDIO TEST");
    if(!audioReady){
        card(c,5,33,310,105);
        center(c,F_BOLD,160,46,GOLD,"DSP audio could not start");
        center(c,F_BODY,160,70,WHITE,"Run DSP1 / Luma DSP dump for audio test");
        center(c,F_SMALL,160,94,MUTED,"Expected firmware: sdmc:/3ds/dspfirm.cdc");
        center(c,F_SMALL,160,113,MUTED,"Then tap RETRY.");
        button(c,5,151,310,43,"RETRY AUDIO",false,CYAN);
        return;
    }
    text(c,F_BODY,10,36,MUTED,"Listen for a clean chime from each speaker.");
    for(int i=0;i<3;i++){
        int x=5+i*105;
        bool active=audioPlaying&&audioChannel==i;
        button(c,x,57,100,76,audioNames[i],active,CYAN);
        center(c,F_SMALL,x+50,137,(audioTested&(1U<<i))?EMERALD:DIM,
               (audioTested&(1U<<i))?"Played":"Not played");
    }
    button(c,5,153,310,28,"STOP",false,CYAN);
    center(c,F_SMALL,160,189,MUTED,"Unplug headphones to test the built-in speakers.");
}

static void render(void){
    if(mode==M_SCREEN&&screenActive){
        fillPattern(&top,pattern);fillPattern(&bottom,pattern);
    }else{
        header();
        switch(mode){
            case M_BUTTONS:drawButtonsTop();drawButtonsBottom();break;
            case M_TOUCH:drawTouch();break;
            case M_SENSORS:drawSensorsTop();drawSensorsBottom();break;
            case M_SCREEN:drawScreenMenu();break;
            case M_AUDIO:drawAudioTop();drawAudioBottom();break;
        }
        if(mode!=M_TOUCH)drawNav();
    }
    if(exitHolding){
        float p=clampf((float)(nowMs-exitSince)/EXIT_HOLD_MS,0,1);
        Canvas *cs[2]={&top,&bottom};
        for(int i=0;i<2;i++){
            Canvas *c=cs[i];int x=c->w/2-100;
            card(c,x,91,200,58);
            center(c,F_BOLD,c->w/2,102,WHITE,"Exiting...");
            bar(c,x+15,126,170,9,p,CORAL);
        }
    }
}

static void handleInput(int x,int y){
    bool touchNow=(held&KEY_TOUCH)!=0;
    bool tap=(down&KEY_TOUCH)!=0;
    x=clampi(x,0,319);y=clampi(y,0,239);

    if((held&(KEY_SELECT|KEY_START))==(KEY_SELECT|KEY_START)){
        if(!exitHolding){exitHolding=true;exitSince=nowMs;}
        else if(nowMs-exitSince>=EXIT_HOLD_MS)running=false;
    }else exitHolding=false;

    if(suppressTouch){
        if(touchNow){touchNow=false;tap=false;}
        else suppressTouch=false;
    }
    if(mode==M_TOUCH){
        if(down&KEY_B){setMode(M_BUTTONS);touching=false;return;}
        if(down&KEY_Y){clearCanvas();return;}
        touching=touchNow;
        if(touchNow){
            if(stroke)paintLine(tx,ty,x,y);else paint(x,y);
            tx=x;ty=y;touchSeen=true;stroke=true;
        }else stroke=false;
        return;
    }
    touching=touchNow;
    if(mode==M_SCREEN&&screenActive){
        if(down&KEY_B){screenActive=false;return;}
        if(down&KEY_A)pattern=(pattern+1)%6;
        return;
    }
    if(mode==M_SCREEN&&(down&KEY_A)){screenActive=true;pattern=0;return;}

    if(!tap)return;
    if(inside(x,y,263,4,53,24)){running=false;return;}
    for(int i=0;i<5;i++){
        if(inside(x,y,3+i*63,204,61,33)){setMode(i);return;}
    }
    switch(mode){
        case M_BUTTONS:
            if(inside(x,y,244,137,64,24))resetControls();
            break;
        case M_SENSORS:
            if(inside(x,y,5,171,152,27)&&accelReady){zeroRoll=roll;zeroPitch=pitch;}
            if(inside(x,y,163,171,152,27)){zeroRoll=0;zeroPitch=0;}
            break;
        case M_SCREEN:
            if(inside(x,y,5,153,310,43)){screenActive=true;pattern=0;}
            break;
        case M_AUDIO:
            if(!audioReady){
                if(inside(x,y,5,151,310,43))audioInit();
            }else{
                for(int i=0;i<3;i++)if(inside(x,y,5+i*105,57,100,76))audioPlay(i);
                if(inside(x,y,5,153,310,28))audioStop();
            }
            break;
    }
}

static void recordControls(void){
    for(int i=0;i<NKEYS;i++)if((held|down)&keys[i].key)tested|=keys[i].key;
    if(padX<padMinX)padMinX=padX;
    if(padX>padMaxX)padMaxX=padX;
    if(padY<padMinY)padMinY=padY;
    if(padY>padMaxY)padMaxY=padY;
    if(csX<csMinX)csMinX=csX;
    if(csX>csMaxX)csMaxX=csX;
    if(csY<csMinY)csMinY=csY;
    if(csY>csMaxY)csMaxY=csY;
}

#ifndef HOST_PREVIEW
static bool mcuReady,ptmReady,acReady,ndspReady;
static s16 *audioData[3];
static ndspWaveBuf waves[3];

static uint64_t clockMs(void){
    return (uint64_t)((double)svcGetSystemTick()*1000.0/(double)SYSCLOCK_ARM11);
}

static void audioShutdown(void){
    if(ndspReady){
        for(int i=0;i<3;i++)ndspChnWaveBufClear(i);
        ndspExit();
        ndspReady=false;
    }
    for(int i=0;i<3;i++){
        if(audioData[i]){linearFree(audioData[i]);audioData[i]=NULL;}
    }
    audioReady=false;audioPlaying=false;
}

static void audioInit(void){
    if(audioReady)return;
    audioTried=true;
    Result rc=ndspInit();
    if(R_FAILED(rc)){audioError=rc;audioReady=false;return;}
    ndspReady=true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspSetMasterVol(1.0f);
    memset(waves,0,sizeof(waves));
    for(int ch=0;ch<3;ch++){
        audioData[ch]=linearMemAlign(AUDIO_SAMPLES*2*sizeof(s16),0x80);
        if(!audioData[ch]){
            audioError=(int32_t)0xD86007F3;
            audioShutdown();
            return;
        }
    }
    for(int i=0;i<AUDIO_SAMPLES;i++){
        s16 v=(s16)lroundf(clampf(synth(i),-1,1)*32767);
        audioData[0][i*2]=v; audioData[0][i*2+1]=0;
        audioData[1][i*2]=0; audioData[1][i*2+1]=v;
        audioData[2][i*2]=v; audioData[2][i*2+1]=v;
    }
    for(int ch=0;ch<3;ch++){
        DSP_FlushDataCache(audioData[ch],AUDIO_SAMPLES*2*sizeof(s16));
        ndspChnReset(ch);
        ndspChnSetInterp(ch,NDSP_INTERP_LINEAR);
        ndspChnSetRate(ch,AUDIO_RATE);
        ndspChnSetFormat(ch,NDSP_FORMAT_STEREO_PCM16);
        float mixLevels[12]={0};
        mixLevels[0]=ch==1?0:1;
        mixLevels[1]=ch==0?0:1;
        ndspChnSetMix(ch,mixLevels);
        waves[ch].data_pcm16=audioData[ch];
        waves[ch].nsamples=AUDIO_SAMPLES;
        waves[ch].looping=false;
    }
    audioError=0;audioReady=true;
}

static void audioStop(void){
    if(audioReady)for(int i=0;i<3;i++)ndspChnWaveBufClear(i);
    audioPlaying=false;
}
static void audioPlay(int ch){
    if(!audioReady||ch<0||ch>2)return;
    audioStop();
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    waves[ch].offset=0;
    waves[ch].status=NDSP_WBUF_FREE;
    ndspChnWaveBufAdd(ch,&waves[ch]);
    audioChannel=ch;audioPlaying=true;audioStart=nowMs;
    audioTested|=1U<<ch;
}

static void pollSystem(void){
    u8 v=0;
    battery=-1;ptmLevel=-1;
    if(mcuReady&&R_SUCCEEDED(MCUHWC_GetBatteryLevel(&v))&&v<=100)battery=v;
    else if(ptmReady&&R_SUCCEEDED(PTMU_GetBatteryLevel(&v))&&v<=5)ptmLevel=v;
    charging=false;
    if(ptmReady&&R_SUCCEEDED(PTMU_GetBatteryChargeState(&v)))charging=v!=0;
    u32 w=0;
    wifiKnown=acReady&&R_SUCCEEDED(ACU_GetWifiStatus(&w));
    wifi=w!=0;
    volume=-1;
    if(R_SUCCEEDED(HIDUSER_GetSoundVolume(&v)))volume=clampi(v,0,63);
}

static void present(Canvas *c,gfxScreen_t screen){
    u8 *fb=gfxGetFramebuffer(screen,GFX_LEFT,NULL,NULL);
    if(!fb)return;
    for(int x=0;x<c->w;x++){
        u8 *p=fb+x*240*3;
        for(int y=239;y>=0;y--){
            Color col=c->px[y*400+x];
            *p++=(u8)(col&255);
            *p++=(u8)((col>>8)&255);
            *p++=(u8)((col>>16)&255);
        }
    }
}

int main(void){
    gfxInitDefault();
    gfxSet3D(false);
    mcuReady=R_SUCCEEDED(mcuHwcInit());
    ptmReady=R_SUCCEEDED(ptmuInit());
    acReady=R_SUCCEEDED(acInit());
    bool detected=false;
    if(R_SUCCEEDED(APT_CheckNew3DS(&detected)))isNew=detected;
    else isNew=true;
    if(isNew)irReady=R_SUCCEEDED(irrstInit());

    accelReady=R_SUCCEEDED(HIDUSER_EnableAccelerometer());
    gyroReady=R_SUCCEEDED(HIDUSER_EnableGyroscope());

    nowMs=clockMs();
    pollSystem();
    uint64_t lastPoll=nowMs;
    uint32_t previous=0;

    while(running&&aptMainLoop()){
        nowMs=clockMs();
        hidScanInput();
        held=hidKeysHeld();
        down=hidKeysDown();
        if(irReady){
            irrstScanInput();
            held|=irrstKeysHeld();
            circlePosition cs={0};
            hidCstickRead(&cs);
            csX=cs.dx;csY=cs.dy;
        }else{csX=0;csY=0;}
        down|=held&~previous;
        previous=held;

        circlePosition cp={0};
        hidCircleRead(&cp);
        padX=cp.dx;padY=cp.dy;
        float s=osGet3DSliderState();
        slider=isfinite(s)?clampf(s,0,1):0;

        if(accelReady){
            accelVector a={0};hidAccelRead(&a);
            accel[0]=a.x;accel[1]=a.y;accel[2]=a.z;
            updateTilt();
        }
        if(gyroReady){
            angularRate g={0};hidGyroRead(&g);
            gyro[0]=g.x;gyro[1]=g.y;gyro[2]=g.z;
            gyroHist[gyroIndex][0]=g.x;
            gyroHist[gyroIndex][1]=g.y;
            gyroHist[gyroIndex][2]=g.z;
            gyroIndex=(gyroIndex+1)%GHIST;
        }
        if(nowMs-lastPoll>=1000){pollSystem();lastPoll=nowMs;}

        touchPosition pos={0};
        if(held&KEY_TOUCH)hidTouchRead(&pos);
        recordControls();
        handleInput(pos.px,pos.py);

        if(audioReady&&audioPlaying&&nowMs-audioStart>100){
            u8 status=waves[audioChannel].status;
            if(status==NDSP_WBUF_DONE||status==NDSP_WBUF_FREE||nowMs-audioStart>1500)
                audioPlaying=false;
        }
        if(!running)break;

        /* Full-screen patterns only need redrawing when they change. */
        static int lastPattern=-1;
        static bool lastExit=false;
        if(mode==M_SCREEN&&screenActive){
            if(lastPattern!=pattern||exitHolding||lastExit){
                render();
                present(&top,GFX_TOP);present(&bottom,GFX_BOTTOM);
                gfxFlushBuffers();gfxSwapBuffers();
            }
            lastPattern=pattern;
        }else{
            render();
            present(&top,GFX_TOP);present(&bottom,GFX_BOTTOM);
            gfxFlushBuffers();gfxSwapBuffers();
            lastPattern=-1;
        }
        lastExit=exitHolding;
        gspWaitForVBlank();
    }
    audioShutdown();
    if(accelReady)HIDUSER_DisableAccelerometer();
    if(gyroReady)HIDUSER_DisableGyroscope();
    if(irReady)irrstExit();
    if(acReady)acExit();
    if(ptmReady)ptmuExit();
    if(mcuReady)mcuHwcExit();
    gfxExit();
    return 0;
}
#endif
