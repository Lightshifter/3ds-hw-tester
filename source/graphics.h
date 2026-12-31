#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <math.h>
#include "fonts.h"

typedef uint32_t Color;
#define BG       0x0A1422
#define PANEL    0x122238
#define PANEL2   0x192D45
#define BORDER   0x263D55
#define WHITE    0xF4F8FC
#define MUTED    0xA9BED0
#define DIM      0x7890A6
#define TEAL     0x38DDC0
#define EMERALD  0x22D985
#define GOLD     0xFFC653
#define CORAL    0xFF716F
#define BLUE     0x72B7FF
#define HISTORY  200

typedef struct { int w; Color px[400*240]; } Canvas;
static Canvas top = { .w=400 }, bottom = { .w=320 };

static int clampi(int v,int a,int b){return v<a?a:(v>b?b:v);}
static float clampf(float v,float a,float b){return v<a?a:(v>b?b:v);}
static Color mix(Color a,Color b,int alpha){
    if(alpha<=0)return a;
    if(alpha>=255)return b;
    int r=(((a>>16)&255)*(255-alpha)+((b>>16)&255)*alpha+127)/255;
    int g=(((a>>8)&255)*(255-alpha)+((b>>8)&255)*alpha+127)/255;
    int bl=((a&255)*(255-alpha)+(b&255)*alpha+127)/255;
    return (Color)((r<<16)|(g<<8)|bl);
}
static void blend(Canvas *c,int x,int y,Color col,int a){
    if(x<0||y<0||x>=c->w||y>=240)return;
    Color *p=&c->px[y*400+x];
    *p=mix(*p,col,a);
}
static void rect(Canvas *c,int x,int y,int w,int h,Color col){
    int x0=clampi(x,0,c->w),x1=clampi(x+w,0,c->w);
    int y0=clampi(y,0,240),y1=clampi(y+h,0,240);
    for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++)c->px[j*400+i]=col;
}
static void roundrect(Canvas *c,int x,int y,int w,int h,int r,Color col){
    if(w<=0||h<=0)return;
    if(r*2>w)r=w/2;
    if(r*2>h)r=h/2;
    for(int j=0;j<h;j++){
        float dy=0;
        if(j<r)dy=r-(j+.5f);else if(j>=h-r)dy=j+.5f-(h-r);
        if(dy==0){rect(c,x,y+j,w,1,col);continue;}
        rect(c,x+r,y+j,w-2*r,1,col);
        for(int k=0;k<2*r;k++){
            int i=k<r?k:w-2*r+k;
            float dx=i<r?r-(i+.5f):i+.5f-(w-r);
            float dist=sqrtf(dx*dx+dy*dy);
            float cov=clampf(r-dist+.5f,0,1);
            if(cov>0)blend(c,x+i,y+j,col,(int)(cov*255));
        }
    }
}
static void card(Canvas *c,int x,int y,int w,int h){
    roundrect(c,x,y,w,h,7,BORDER);
    roundrect(c,x+1,y+1,w-2,h-2,6,PANEL);
}
static const Glyph *glyph(int f,unsigned char ch){
    if(ch<32||ch>126)ch='?';
    return &fonts[f].glyphs[ch-32];
}
static int textw(int f,const char *s){
    int w=0;for(;*s;s++)w+=glyph(f,(unsigned char)*s)->advance;return w;
}
/* y is the top of capital letters, giving consistent visual alignment. */
static void text(Canvas *c,int f,int x,int y,Color col,const char *s){
    int baseline=y-glyph(f,'H')->y;
    for(;*s;s++){
        const Glyph *g=glyph(f,(unsigned char)*s);
        for(int j=0;j<g->h;j++)for(int i=0;i<g->w;i++){
            int a=font_pixels[g->offset+j*g->w+i];
            if(a)blend(c,x+g->x+i,baseline+g->y+j,col,a);
        }
        x+=g->advance;
    }
}
static void right(Canvas *c,int f,int x,int y,Color col,const char *s){text(c,f,x-textw(f,s),y,col,s);}
static void center(Canvas *c,int f,int x,int y,Color col,const char *s){text(c,f,x-textw(f,s)/2,y,col,s);}
static void line(Canvas *c,int x0,int y0,int x1,int y1,Color col,bool thick){
    int dx=abs(x1-x0),sx=x0<x1?1:-1;
    int dy=-abs(y1-y0),sy=y0<y1?1:-1;
    int err=dx+dy;
    for(;;){
        blend(c,x0,y0,col,255);
        if(thick)blend(c,x0,y0+1,col,150);
        if(x0==x1&&y0==y1)break;
        int e=2*err;
        if(e>=dy){err+=dy;x0+=sx;}
        if(e<=dx){err+=dx;y0+=sy;}
    }
}
static void fmt(char *out,size_t n,const char *f,...){
    va_list ap;va_start(ap,f);vsnprintf(out,n,f,ap);va_end(ap);
}
#define FMT(buf,...) fmt(buf,sizeof(buf),__VA_ARGS__)


#define CYAN 0x00F0FF
#define INK  0x07111D

static void disc(Canvas *c,int cx,int cy,int r,Color col){
    for(int y=-r;y<=r;y++){
        int half=(int)sqrtf((float)(r*r-y*y));
        rect(c,cx-half,cy+y,half*2+1,1,col);
    }
}
static void ring(Canvas *c,int cx,int cy,int r,Color col){
    int steps=r*7+8;
    for(int i=0;i<steps;i++){
        float a=6.2831853f*i/steps;
        blend(c,cx+(int)lroundf(cosf(a)*r),cy+(int)lroundf(sinf(a)*r),col,255);
    }
}
static void frame(Canvas *c,int x,int y,int w,int h,Color col){
    rect(c,x,y,w,1,col);rect(c,x,y+h-1,w,1,col);
    rect(c,x,y,1,h,col);rect(c,x+w-1,y,1,h,col);
}
static bool inside(int x,int y,int bx,int by,int bw,int bh){
    return x>=bx&&y>=by&&x<bx+bw&&y<by+bh;
}
static void button(Canvas *c,int x,int y,int w,int h,const char *label,bool active,Color accent){
    roundrect(c,x,y,w,h,6,active?accent:BORDER);
    roundrect(c,x+1,y+1,w-2,h-2,5,active?accent:PANEL2);
    center(c,F_BOLD,x+w/2,y+(h-10)/2,active?INK:WHITE,label);
}
static void bar(Canvas *c,int x,int y,int w,int h,float v,Color col){
    roundrect(c,x,y,w,h,h/2,BORDER);
    int fill=(int)lroundf(w*clampf(v,0,1));
    if(fill>0)roundrect(c,x,y,fill,h,h/2,col);
}
