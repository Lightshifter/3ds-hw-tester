
#include "source/main.c"
#include <assert.h>

static void audioInit(void){audioTried=true;audioReady=true;}
static void audioStop(void){audioPlaying=false;}
static void audioPlay(int ch){audioChannel=ch;audioPlaying=true;audioStart=nowMs;audioTested|=1U<<ch;}

static uint32_t prev;
static void input(uint32_t k,int x,int y){
    held=k;down=k&~prev;prev=k;
    recordControls();handleInput(x,y);
}
static void tapAt(int x,int y){input(KEY_TOUCH,x,y);input(0,0,0);}
static void tab(int i){tapAt(3+i*63+20,220);}
static void press(uint32_t k){input(k,0,0);input(0,0,0);}

static void output(const char *name){
    render();
    char path[128];snprintf(path,sizeof(path),"build/%s.ppm",name);
    FILE *f=fopen(path,"wb");assert(f);
    fprintf(f,"P6\n400 488\n255\n");
    for(int y=0;y<488;y++)for(int x=0;x<400;x++){
        unsigned char p[3]={5,8,12};
        Canvas *c=NULL;int xx=x,yy=y;
        if(y<240)c=&top;
        else if(y>=248&&x>=40&&x<360){c=&bottom;xx=x-40;yy=y-248;}
        if(c){Color v=c->px[yy*400+xx];p[0]=(unsigned char)(v>>16);p[1]=(unsigned char)(v>>8);p[2]=(unsigned char)v;}
        fwrite(p,1,3,f);
    }
    fclose(f);
}

int main(void){
    isNew=irReady=accelReady=gyroReady=true;
    battery=78;slider=.65f;wifiKnown=wifi=true;volume=40;
    press(KEY_START);press(KEY_SELECT);assert(running);
    press(KEY_B);press(KEY_DUP);press(KEY_L);press(KEY_ZR);
    padX=-156;padY=156;csX=156;csY=-156;recordControls();
    padX=72;padY=95;csX=-110;csY=-48;
    input(KEY_A|KEY_ZL|KEY_DRIGHT,0,0);
    output("buttons");
    input(0,0,0);

    input(KEY_TOUCH,3+63+20,220);
    assert(mode==M_TOUCH);
    input(KEY_TOUCH,3+63+20,220);
    assert(covered==0);
    input(0,0,0);
    for(int i=0;i<=100;i++){
        float a=i*2*PI_F/100;
        input(KEY_TOUCH,160+(int)(110*cosf(a)),120+(int)(80*sinf(a)));
    }
    input(0,0,0);
    input(KEY_TOUCH,0,0);input(KEY_TOUCH,319,239);
    assert(ink[0]&&ink[239*320+319]);
    output("touch");
    input(0,0,0);
    press(KEY_Y);assert(covered==0&&!ink[0]);
    press(KEY_B);assert(mode==M_BUTTONS);

    tab(M_SENSORS);assert(mode==M_SENSORS);
    accel[0]=145;accel[1]=-110;accel[2]=-478;updateTilt();
    gyro[0]=850;gyro[1]=-420;gyro[2]=230;
    for(int i=0;i<GHIST;i++)for(int a=0;a<3;a++)
        gyroHist[i][a]=(int)(1200*sinf(i*.08f+a*1.7f));
    output("sensors");
    tapAt(30,184);assert(fabsf(zeroRoll-roll)<.001f);
    tapAt(200,184);assert(zeroRoll==0&&zeroPitch==0);

    tab(M_SCREEN);assert(mode==M_SCREEN&&!screenActive);
    output("screen-menu");
    tapAt(100,170);assert(screenActive&&pattern==0);
    for(int p=0;p<6;p++){
        assert(pattern==p);
        render();
        for(int s=0;s<2;s++){
            Canvas *c=s?&bottom:&top;
            for(int y=0;y<240;y++)for(int x=0;x<c->w;x++){
                if(p<5)assert(c->px[y*400+x]==patternColors[p]);
            }
        }
        if(p==5)output("gradient");
        press(KEY_A);
    }
    assert(pattern==0);
    press(KEY_B);assert(!screenActive&&mode==M_SCREEN);

    tab(M_AUDIO);assert(mode==M_AUDIO&&audioReady);
    for(int i=0;i<3;i++){tapAt(30+i*105,90);assert(audioPlaying&&audioChannel==i);}
    nowMs=100;audioStart=0;
    output("audio");
    tapAt(100,165);assert(!audioPlaying);
    audioReady=false;audioError=(int32_t)0xD880A7FA;
    output("audio-unavailable");
    tapAt(100,170);assert(audioReady);
    float peak=0;
    for(int i=0;i<AUDIO_SAMPLES;i++)peak=fmaxf(peak,fabsf(synth(i)));
    assert(peak>.1f&&peak<1);
    assert(fabsf(synth(0))<.001f&&fabsf(synth(AUDIO_SAMPLES-1))<.001f);

    tab(M_BUTTONS);
    nowMs=1000;input(KEY_SELECT|KEY_START,0,0);assert(running);
    nowMs=1500;input(KEY_SELECT|KEY_START,0,0);assert(running);
    input(0,0,0);assert(!exitHolding);
    nowMs=2000;input(KEY_SELECT|KEY_START,0,0);
    nowMs=3000;input(KEY_SELECT|KEY_START,0,0);assert(!running);
    input(0,0,0);running=true;
    tapAt(285,15);assert(!running);
    puts("Preview and interaction checks passed.");
    return 0;
}
