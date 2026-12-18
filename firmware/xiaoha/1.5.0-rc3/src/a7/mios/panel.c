#define XH_NTM_MENU 1
#define XH_SHARED_DISPLAY 1
#define XH_SCAN_DIAG 1
#define MIOS15 1
/* MiOS v1.2 内置仪表，画布、车况、菜单和消息由原生界面线程提供。 */
typedef unsigned char u8;
typedef signed char i8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned int Color;
typedef float f;
#include "shapes.h"
#ifdef XIAOHA_QEMU
#include "../xiaoha/lab.h"
#endif

enum { MSG, TRIP, NAV, HOME, POWER, MUSIC, PREFS };
enum { WHITE=0xf7f9ff, GREY=0xb3bfce, DIM=0x8f9ba9, GREEN=0x42ee8d,
       MINT=0x49edb6, AMBER=0xffb454, SKY=0x63c2ff, BASE=0x010205 };
static const Color inks[]={AMBER,0x7cdcff,0x49efae,0x57b5ff,0xff454d,0xff942e,0xd789ff};
static const Color tints[]={0xd7732d,0x349cdd,0x07bf7a,0x1d75ee,0xeb202c,0xf56d0a,0xaf3af6};
static const char gears[][3]={"P","A","E","D","S","X1","X2"};
static const u8 card[]={0,1,1,2,1,3,4};
typedef struct {
    u8 *ctx;
    const u8 *s;
    unsigned sel,gear;
    Color ink;
    f motion,boost;
    unsigned last;
    f bloom[3],from[3];
    unsigned ambient,changed;
    u8 option;
    volatile u8 hidden;
    u8 gearSeen,lit;
    u32 shiftAt,fallAt;
    f sport,startSport;
    u8 phase;
    // 利用既有 96 字节状态区尾部的对齐空间，不扩展堆。
    u8 frameMs;
    u16 sleeveMs;
    u32 playMs;
#ifdef XIAOHA_QEMU
    u8 batteryTab;
#ifdef MIOS15
    u8 chargeSoc;
    u16 chargeKm;
#endif
#endif
} Panel;
_Static_assert(sizeof(Panel)<=96,"界面状态越界");
_Static_assert(__builtin_offsetof(Panel,hidden)==65,"开关偏移与按键入口不匹配");
_Static_assert(__builtin_offsetof(Panel,frameMs)==85 && __builtin_offsetof(Panel,playMs)==88,"唱片预览时钟偏移不匹配");
#define V (*(Panel*)0x345894a0)
#define U ((u8*)0x345863c4)
#define C V.ctx
#define I(n) (*(const int*)(V.s+(n)))
#define F(n) (*(const f*)(V.s+(n)))
#define TXT(n) ((const char*)V.s+(n))
#define PIX(x,y) (*(u8**)C + 3*((y)*854+(x)))
#define RGBA(c,a) ((c)>>16),(((c)>>8)&255),((c)&255),(a)
#define fmt ((int(*)(char*,unsigned,const char*,...))0x341b5b4f)
#define native_key ((int(*)(int,int,int,int*))0x345563b5)
#define ext_theme ((void *(*)(void))0x3456bde1)
#define raw_gear ((unsigned(*)(const u8*))0x34551e75)
#define cut_save ((void(*)(void*))0x34548209)
#define clip ((void(*)(void*,f,f,f,f))0x34548293)
#define restore ((void(*)(void*))0x34548235)
static inline int abs_i(int x){return x<0?-x:x;}
static inline f abs_f(f x){return __builtin_fabsf(x);}
static inline f sat(f x){return x<0?0:x>1?1:x;}
// 共用缓动计算，避免每个动画重复展开同一段代码。
__attribute__((noinline)) static f ease(f x){x=sat(x);return x*x*(3-2*x);}
static inline int rnd(f x){return (int)(x+(x<0?-.5f:.5f));}
static inline int page(void){return (V.sel+HOME)%7;}
static inline int hill(void){return I(28)&&!I(32)&&I(136);}
static inline int power(void){return V.gear?rnd(F(776)):0;}
static inline void bind(u8 *ctx,const u8 *s){
    C=ctx;V.s=s;
    V.gear=raw_gear(s);
    V.ink=inks[V.gear];
#ifdef XIAOHA_QEMU
    xh_frame(I(1556),!U[2]&&!I(236));
#endif
}
#ifdef XH_SHARED_DISPLAY
// MiOS 1.5 的三处外部绘制入口都经过这里。先让原函数完整生成本帧输入。
// 外部主题可跳过内置仪表的 bind，因此这里也要驱动同一个接收端。
void ntm_inputs(const u8 *s,unsigned card,f dt,f x,f y){
    ((void(*)(const u8*,unsigned,f,f,f))0x34561d39)(s,card,dt,x,y);
    xh_frame(*(const u32*)(s+1556),0);
    if(XH_BOUND){
        // 只更新主题的浮点显示值，原车快照仍供充电、告警和其他功能使用。
        volatile f *reg=(volatile f*)0x34586fc0;
        reg[5]=(f)XH.saved.soc;
        int km=xh_km(&XH);
        if(km>=0)reg[6]=(f)km;
    }
}
#endif
static inline void blend(u8 *p,Color c,int a){
    for(int k=0;k<3;++k,c>>=8)p[k]+=(((int)(c&255)-p[k])*a+128)>>8;
}
static Color dimmed(Color c,f a){
    Color dest=0;
    blend((u8*)&dest,c,rnd(a*256));
    return dest;
}
static void box(int x,int y,int w,int h,Color c,f a){
    ((void(*)(void*,f,f,f,f,f,f,f,f))0x345483a5)(C,x,y,w,h,RGBA(c,a));
}
static void line(f x,f y,f x2,f y2,Color c,f w,f a){
    ((void(*)(void*,unsigned,f,f,f,f,f,f,f,f,f))0x34549805)(C,1,x,y,x2,y2,RGBA(c,a),w);
}
static void disc(int x,int y,f r,Color col,f a){
    ((void(*)(void*,f,f,f,f,f,f,f))0x3454957d)(C,x,y,r,RGBA(col,a));
}
static void arc(int x,int y,int r,int l,int h,Color col,f w){
    ((void(*)(void*,unsigned,f,f,f,f,f,f,f,f,f,f))0x34549fe9)(C,1,x,y,r,l,h,RGBA(col,1),w);
}
static void text(int x,int y,int size,Color col,const char *s,int align){
    ((void(*)(void*,const char*,unsigned,unsigned,f,f,f,f,f,f,f,f,unsigned,void*))0x3454b9e1)
        (C,s,2,align,x,y,size,RGBA(col,1),0,0,(void*)0);
}
static void mid(int x,int y,int size,Color col,const char *s){text(x,y,size,col,s,1);}
static void left(int x,int y,int size,Color col,const char *s){text(x,y,size,col,s,0);}
static void right(int x,int y,int size,Color col,const char *s){text(x,y,size,col,s,2);}
static int measure(const char *s,int size){
    return rnd(((f(*)(void*,const char*,unsigned,f))0x3454b8c5)(C,s,2,size));
}
static void pair(int x,int y,int size,Color col,const char *n,const char *unit,int align){
    int u=size>=30?17:14;
    int w=measure(n,size),k=measure(unit,u);
    int start=x-(w+6+k)*align/2;
    left(start,y,size,col,n);
    left(start+w+6,y+size/8,u,GREY,unit);
}
static void dec(char *s,int n){fmt(s,24,"%d.%d",n/10,n%10);}
static void watts(int x,int y,int n,int size,Color c,int align){
    char s[24];int v=abs_i(n);
    int kw=U[37]==2||(!U[37]&&v>=1000);
    if(kw){
        int a=(v+5)/10;
        fmt(s,24,"%s%d.%02d",n<0?"-":"",a/100,a%100);
    }else fmt(s,24,"%d",n);
    if(measure(s,size)>140)size=size*4/5;
    pair(x,y,size,c,s,kw?"kW":"W",align);
}
static void fit(int x,int y,const char *s,int px,Color col){
    char out[68];
    int n=0;
    while(n<63 && s[n]){out[n]=s[n];n++;}
    out[n]=0;
    while(n>0 && measure(out,px)>190){
        while(--n>0 && (out[n]&192)==128){}
        out[n]='.';out[n+1]='.';out[n+2]='.';out[n+3]=0;
    }
    mid(x,y,px,col,out);
}

// PRF1 的第 16..19 字节（从零计）为 FL、扩展版本 1、隐藏位图。旧记录没有标记时均显示。
enum { HIDE_SCALE=1, HIDE_GRAPH=2, FLOW_TAG=0x00014c46 };
#define queue_prefs ((void(*)(unsigned))0x3456bcc1)
u32 prefs_crc(u32 *record,u32 size){
    record[4]=FLOW_TAG|((u32)(V.hidden&3)<<24);
    return ((u32(*)(const void*,u32))0x34567e79)(record,size);
}

#ifdef MIOS15
// 1.5 将第 6 位用于原生第七项。扩展开关使用独立的第 7、8 位，
// 只给原生异步队列传入一个保存请求，原生七项的变更位完全保留。
__attribute__((naked)) void prefs_mask(void){
    __asm__ volatile(
        "ubfx r2,r4,#7,#2\n"
        "cbz r2,1f\n"
        "ldrb.w r1,[r3,#0xc4d]\n"
        "eors r1,r2\n"
        "orr.w r1,r1,r2,lsl #2\n"
        "strb.w r1,[r3,#0xc4d]\n"
        "movs r1,#128\n"
        "bx lr\n"
        "1: ands r1,r4,#0x7f\n"
        "bx lr\n");
}
#else
// 在作者原有临界区中更新开关，高两位仅标记对应开关，不增加原六项数组的循环次数。
// r4 为变更掩码，r3 是 0x34588894，r0 为临界区令牌。末条 AND 的条件码供原 IT EQ 使用。
__attribute__((naked)) void prefs_mask(void){
    __asm__ volatile(
        "ubfx r2,r4,#6,#2\n"
        "cbz r2,1f\n"
        "ldrb.w r1,[r3,#0xc35]\n"
        "eors r1,r2\n"
        "strb.w r1,[r3,#0xc35]\n"
        "1: ands r1,r4,#0xff\n"
        "bx lr\n");
}

#endif
// r4 始终指向原程序已完成格式检查、CRC 和双份序号选择的记录。
// 只恢复未被用户更新的位，避免异步读回覆盖已切换的选项。
__attribute__((used,noinline)) static unsigned merge_display(const u32 *record){
    unsigned dirty=*(volatile u8*)0x34589444;
    unsigned word=record[4];
    unsigned saved=(word&0xfcffffffu)==FLOW_TAG?word>>24:0;
#ifdef MIOS15
    // 高两位仅存在于本次开机的内存中，记录格式兼容之前的扩展开关。
    unsigned keep=V.hidden>>2;
    V.hidden=(V.hidden&(keep|12))|(saved&~keep);
#else
    unsigned keep=dirty>>6;
    V.hidden=(V.hidden&keep)|(saved&~keep);
#endif
    return dirty;
}
// 加载与写前合并共用同一段逻辑。保持栈对齐并恢复被替换的 LDRB 所需的 r3。
__attribute__((naked)) void prefs_restore(void){
    __asm__ volatile(
        "push {r0,lr}\n"
        "mov r0,r4\n"
        "bl merge_display\n"
#ifdef MIOS15
        "mov r1,r0\n"
#else
        "mov r3,r0\n"
#endif
        "pop {r0,pc}\n");
}

// 滚轮仅切换本地显示页。打开详情、设置、返回和已安装的外部主题均沿用固件按键逻辑。
int panel_key(int kind,int key,int arg,int *out){
#ifdef XIAOHA_QEMU
    if(xh_key(kind,key)){
        U[120]=255;
        if(out)*out=0;
        return 1;
    }
    // 第五项只在本地维护焦点。作者的分类索引始终留在 0 至 3 内。
    if(U[2] && U[1]==4 && U[25]==3 && !U[128] && !U[129]
#ifndef XH_NTM_MENU
       && !ext_theme()
#endif
       && kind==1 && (key==2 || V.batteryTab)){
        if(key==1)V.batteryTab=0;
        if(key==2)V.batteryTab=1;
        if(key==3||key==4||key==6)xh_open();
        U[120]=255;
        if(out)*out=0;
        return 1;
    }
    V.batteryTab=0;
#endif
    const unsigned lastOpt=2;
    // 在“主题管理”和“返回主仪表”之间插入两个本地显示选项。
    // 不给原生菜单传越界索引。存盘由原有偏好队列合并，按键回调不直接写文件。
    if(U[2] && U[1]==4 && U[25]==3 && U[128] && !U[129] && !ext_theme()){
        unsigned opt=V.option;
        if(opt || (kind==1 && ((U[26]==18 && key==2)||(U[26]==19 && key==1)))){
            U[120]=255;
            if(out)*out=0;
            if(!opt)V.option=key==2?1:lastOpt;
            else if(kind==2 || key==5)V.option=0;
            else if(kind==1 && (key==1||key==2)){
                int next=opt+(key==2?1:-1);
                if(next>=1&&(unsigned)next<=lastOpt)V.option=next;
                else{
                    V.option=0;
                    if(U[26]!=(next==0?18:19))return native_key(kind,key,arg,out);
                }
            }else if(kind==1 && (key==3||key==4||key==6)){
#ifdef MIOS15
                queue_prefs((opt==1?HIDE_SCALE:HIDE_GRAPH)<<7);
#else
                queue_prefs((opt==1?HIDE_SCALE:HIDE_GRAPH)<<6);
#endif
            }
            return 1;
        }
    }else V.option=0;
    if(!U[2] && !ext_theme()){
        int p=page();
#ifdef MIOS15
        // 新版横向按键走原生切歌路径，不改变用户当前的页面。
        if(kind==1 && (key==5||key==6))return native_key(kind,key,arg,out);
#endif
        if(kind==1 && (key==1||key==2||key==5||key==6)){
            V.sel=(V.sel+((key==1||key==5)?6:1))%7;
            U[0]=card[page()];
            if(out)*out=0;
            return 1;
        }
        if(kind==2 && p!=HOME){
            V.sel=0;U[0]=2;
            if(out)*out=0;
            return 1;
        }
        if(kind==1 && (key==3||key==4)){
            if(p==HOME){
                V.sel=6;U[0]=1;
                if(out)*out=0;
                return 1;
            }
            U[0]=card[p];
            int ret=native_key(kind,key,arg,out);
            if(U[2] && U[1]==1){
                U[20]=p==TRIP?3:p==POWER?1:0;
                *(f*)(U+16)=U[20];
            }
            return ret;
        }
    }
    int ret=native_key(kind,key,arg,out);
    if(!U[2])V.sel=0;
    return ret;
}

// 只给视觉层插值。新挡位、车速和功率始终读取本帧实际值，连换挡时从中间状态接续。
static inline f sweep(unsigned ms){return ease(ms/320.f);}
// 第一版两层椭圆光晕，中心落在底栏下方，远光与近光柔和叠加。
static void glow(void){
    int mode=U[36];
    int g=mode==1?4:mode==2?3:mode==3?2:V.gear;
    unsigned now=I(1556);
    if((unsigned)g+1!=V.ambient){
        V.changed=now;V.ambient=g+1;
        for(int k=0;k<3;k++)V.from[k]=V.bloom[k];
    }
    f t=sweep(now-V.changed);
    unsigned col=tints[g];
    for(int k=0;k<3;k++,col>>=8)V.bloom[k]=V.from[k]*(1-t)+(col&255)*t;
    if(mode==4)return;
    int tilt=U[38]==1?rnd(F(820)*.65f):0;
    int rise=U[38]==2?rnd(F(824)*2):0;
    f light=V.gear?.90f+.10f*sat(F(776)/5000):.55f;
    int k0=(int)V.bloom[0],k1=(int)V.bloom[1],k2=(int)V.bloom[2];
    for(int y=186;y<422;y++){
        u8 *p=PIX(0,y);
        int prev=0;
        for(int x=0;x<854;x+=8){
            int dx=x+4-427;
            f z=(f)dx/427;
            f yy=y-tilt*z-rise;
            f r=sat(1-dx*dx/172225.f-(455-yy)*(455-yy)/61504.f);
            f b=sat(1-dx*dx/107584.f-(446-yy)*(446-yy)/12769.f);
            f a=.56f*light*r*r*r;
            f core=.56f*light*b*b*(.45f+.55f*b);
            int val=(int)((a+core*(1-a))*4096);
            for(int i=0;i<8&&x+i<854;++i,p+=3){
                int w=(prev*(7-i)+val*(i+1))>>3;
                int d=((i*5+y*3)&7)<<9;
                p[0]=(k0*w+d)>>12;p[1]=(k1*w+d)>>12;p[2]=(k2*w+d)>>12;
            }
            prev=val;
        }
    }
}
// 原作者的换挡灯棒和立方缓出函数均在本项目替换区之外。
#define native_rod ((void(*)(void*,f,f,f,f,f,f,f,f))0x34553799)
#define shift_ease ((f(*)(f))0x34551325)
// 沿用 MiOS 的 740 毫秒换挡状态。上下两端相差 63.8 像素，尾迹朝运动反方向。
static void shift_light(void){
    if(!U[59]||U[36]==4)return;
    f t=*(const f*)(U+68);
    if(!(t>0 && t<.9f))return;
    f u=shift_ease(t),dir=(i8)U[60];
    f d=4+485*(dir>0?u:1-u);
    f alpha=4.94f*t*(.9f-t);
    for(int side=-1;side<=1;side+=2){
        cut_save(C);
        clip(C,side>0?427:0,240,427,182);
        native_rod(C,427+side*(d+44),427+side*(d-19.8f),-dir*side,RGBA(V.ink,1),alpha);
        restore(C);
    }
}
static inline f fract(f v){return v-(unsigned)v;}
// 同一组光迹从车速数字背后飞出，每次重新生成都换方向。中间只有亮度衰减，没有保留区或固定底线。
static void warp(void){
    f level=V.boost,fast=sat(F(772)/80);
    if(level<.004f)return;
    cut_save(C);clip(C,0,53,854,369);
    for(unsigned i=1;i<=184;i++){
        f phase=V.motion*(.63f+.62f*fract(i*i*.41421f))+fract(i*.618034f);
        f t=fract(phase);
        f lane=2*fract(i*.39503f+(unsigned)phase*.381966f)-1;
        f side=i&1?1:-1;
        f x=443*(i%3?lane:side),y=221*(i%3?side:lane);
        f z=.035f+t*(.54f+.88f*t);
        f size=.2f+.8f*fract(i*.73205f);
        f tail=z*(1-(.14f+.30f*size)*(.72f+fast*.28f)*(.45f+level*.55f));
        if(tail>1)continue;
        f radius=(z+tail)*.5f;
        f dx=(abs_f(x)*radius-301)/119,dy=y*radius/100;
        f alpha=level*ease((z-.04f)*1.8f)*ease((1-t)*12)*(.48f+.52f*size)*(.23f+.77f*ease((dx*dx+dy*dy)*.65f));
        // 挡位文字附近逐渐减弱，仍保留向下穿过功率图的光迹。
        f ax=x*radius/55,ay=(y*radius-112)/39;
        alpha*=.31f+.69f*sat(ax*ax+ay*ay);
        if(alpha<.012f)continue;
        f width=.75f+2.15f*size*radius;
        f p=tail;
        if(size>.60f)line(427+x*p,210+y*p,427+x*z,210+y*z,V.ink,width*4,.12f*alpha);
        for(int k=1;k<=3;k++){
            f q=tail+(z-tail)*k/3;
            line(427+x*p,210+y*p,427+x*q,210+y*q,(k==3&&size>.68f)?WHITE:V.ink,width*(.4f+.2f*k),alpha*k/3);
            p=q;
        }
    }
    restore(C);
}
void backdrop(u8 *ctx,const u8 *s,void *palette){
    (void)palette;
    bind(ctx,s);
    // 通过“返回主仪表”退出时，原生动作在按键回调返回后才重设焦点。
    if(!U[2]&&!U[3]&&U[0]==2)V.sel=0;
    if(*(void**)(C+4))((void(*)(void*))0x34548055)(C);
    ((void(*)(void*,f,f,f))0x3454835d)(C,0,0,0);
    unsigned dt=(unsigned)I(1556)-V.last;
    V.last=I(1556);
    if(dt>180)dt=24;
    V.frameMs=dt;
    f amount=ease(F(1620));
    f tail=V.boost-dt/460.f;
    V.boost=V.gear && *(u8*)0x3457a00d?(amount>tail?amount:tail):0;
    V.motion+=dt*(.00081f+.00098f*sat(F(772)/80))*(.26f+.74f*V.boost);
    if(!V.boost)V.motion=0;
    glow();
    warp();
    shift_light();
}

// 使用原始字形路径。每个目标行沿纵向取 8 个样本，横向累加 1/32 像素的有向覆盖率。
// 只保留一行差分，按实际宽高计算，避免缩放时跳行。9 仍由 6 中心旋转。
__attribute__((noinline)) static void speed_glyph(int g,int x,int y,int w,int h){
    if((unsigned)g>=sizeof(advance)||w<=0||w>92||h<=0||h>114||
       (unsigned)x>854u-w||(unsigned)y>480u-h)return;
    f sx=(f)(4*w)/advance[g];
    for(int row=0;row<h;row++){
        // 最宽字形 81 × 1.14，保留两个差分累加位置。
        short area[94];
        for(int k=0;k<94;k++)area[k]=0;
        const u8 *p=edges+first[g];
        while(*p){
            int n=*p++,a=*p++*4,b=*p++*4*h-row*800;
            while(n--){
                int dx=(i8)*p++,dy=(i8)*p++*h;
                int c=b+dy;
                int lo=dy<0?c:b,hi=dy<0?b:c;
                if(lo<=750&&hi>50&&dy){
                    int dir=dy<0?-1:1;
                    f slope=(f)dx/dy;
                    for(int j=50;j<800;j+=100){
                        if(j<lo||j>=hi)continue;
                        int pos=(int)(sx*(a+(j-b)*slope)+.5f);
                        if((unsigned)pos>(unsigned)w*32)continue;
                        int k=pos>>5,part=pos&31;
                        area[k]+=dir*(32-part);
                        area[k+1]+=dir*part;
                    }
                }
                a+=dx;b=c;
            }
        }
        int v=0;
        for(int k=0;k<w;k++){
            v+=area[k];
            int coverage=abs_i(v);
            if(coverage)blend(PIX(x+(g==9?w-1-k:k),y+(g==9?h-1-row:row)),0xfcfdff,coverage>256?256:coverage);
        }
    }
}
__attribute__((noinline)) static void dial(void){
    f speed=F(772);
    unsigned g=V.gear;
    unsigned now=I(1556);
    int target=g>=4 && !(V.hidden&HIDE_SCALE);
    if(V.gearSeen!=g+1){
        V.shiftAt=V.gearSeen?now:now-320;
        V.startSport=V.sport;
        V.gearSeen=g+1;
    }
    f step=sweep(now-V.shiftAt),remain=1-step;
    f sport=V.sport=V.startSport*remain+target*step;
    int value=speed<0?0:speed>999?999:rnd(speed);
    int n=value>99?3:value>9?2:1;
    int digit[3]={value/100,value/10%10,value%10};
    if(!g){n=1;digit[2]=hill()?10:11;}
    // 白弧与左右指针的中心为 (427,208)。主字形单独居中，单位独立放在下方。
    int width=-8,h=!g?89:n==3?104:108;
    for(int i=3-n;i<3;i++)width+=advance[digit[i]]+8;
    int scale=width*h>18800?18800/width:h;
    // 先把每个字宽和字距取整，再按实际像素总宽居中。1 的右侧有一个空白单位。
    int gap=8*scale/100,span=(n-1)*gap,widths[3];
    for(int i=3-n;i<3;i++){
        widths[i]=(advance[digit[i]]*scale+50)/100;
        span+=widths[i];
    }
    int x=427-(span+1-(digit[2]==1))/2;
    for(int i=3-n;i<3;i++){
        speed_glyph(digit[i],x,208-h/2,widths[i],h);
        x+=widths[i]+gap;
    }
    if(!g){
        mid(427,277,20,AMBER,hill()?"坡道驻车":"已驻车");
        if(hill())mid(427,314,16,GREY,"拧动油门解除坡道驻车");
        return;
    }
    mid(427,281,20,0xc4ccd8,"km/h");
    // 挡位直接显示新值，标记上移落位，两侧光条同步展开。
    int gy=322+rnd(7*remain);
    mid(427,gy,33+rnd(5*remain),V.ink,gears[g]);
    int offset=rnd((1-sport)*14);
    f opacity=sat(sport*1.6f-.6f);
    // 弧线各小段使用同一亮度，淡入时接头不会因重复叠色形成亮点。
    Color curve=dimmed(0xeef2f9,opacity),labels=dimmed(GREY,opacity);
    for(int dir=-1;dir<=1;dir+=2){
        int start=427+dir*((g>=5?39:27)+rnd(18*remain));
        for(int j=0;j<25;j++)box(start+dir*2*j,gy,2,2,V.ink,(1-j*.04f)*step);
        if(!opacity)continue;
        // 两侧刻度和白弧等距外移，弧高 192，横线与白弧中心保留 3 像素距离。
        for(int i=-96;i<96;i+=8){
            f a=180+offset-i*i/528.f,b=180+offset-(i+8)*(i+8)/528.f;
            line(427+dir*a,208+i,427+dir*b,216+i,curve,3,1);
        }
        for(int t=value-12;t<=value+12;t++){
            f delta=(speed-t)*8.17f,dist=abs_f(delta);
            if(dist>95||dist<2)continue;
            int y=208+rnd(delta),major=t>=0&&!(t%10),len=major?14:t>=0&&!(t%5)?11:8;
            f fade=sat((96-dist)/36)*opacity;
            box((dir>0?548:306-len)+dir*offset,y,len,major?2:1,0xdde8f3,fade*(major?.94f:.56f));
            if(major&&t<=999&&dist>9&&dist<89){
                char number[12];fmt(number,12,"%d",t);
                mid(427+dir*(150+offset),y,13,labels,number);
            }
        }
        box((dir>0?542:250)+dir*offset,206,62,4,V.ink,opacity);
    }
}
static f sample(int i){
    unsigned pos=(V.s[1024]+96-36+i)%96;
    return i==35?F(776):((const short*)(V.s+832))[pos];
}
static f tangent(f l,f n,f r){
    f a=n-l,b=r-n;
    return a*b>0?2*a*b/(a+b):0;
}
// 驱动与回收在零线交界处分别着色，三次插值限制在两端样本之间。
static void graph(int wide){
    int x=wide?40:650,y=wide?349:242,w=wide?771:161,h=wide?56:40;
    if(V.hidden&HIDE_GRAPH){
        int n=power();
        int size=rnd((wide?356:164)*sat(abs_f(n)/(n<0?2000:5000)));
        box(wide?71:650,wide?373:256,wide?712:164,4,0x37404d,1);
        if(size)box(wide?(n<0?427-size:427):650,wide?373:256,size,4,n<0?MINT:V.ink,1);
        return;
    }
    f hi=1400,lo=600;
    for(int i=0;i<36;i++){
        f a=sample(i);
        if(a>hi)hi=a;
        if(-a>lo)lo=-a;
    }
    f mul=(h-6)/(hi+lo),z=y+3+mul*hi;
    box(x,rnd(z),w,1,DIM,.45f);
    if(wide)for(int i=0;i<=10;i++)box(x+i*w/10,y,1,h,DIM,.17f);
    f last=z-sample(0)*mul;
    int k=0;
    for(int i=0;i<35;i++){
        f a=sample(i),b=sample(i+1),d=b-a;
        f u=i?tangent(sample(i-1),a,b):d,v=i<34?tangent(a,b,sample(i+2)):d;
        int end=(i+1)*w/35,start=k;
        while(k<end){
            k++;
            f t=(f)(k-start)/(end-start);
            f real=a+t*(u+t*(3*d-2*u-v+t*(u+v-2*d)));
            f py=z-real*mul;
            Color col=real<0?MINT:V.ink;
            int dir=py<z?-1:1,dy=rnd(abs_f(py-z));
            for(int j=0;j<dy;j++)blend(PIX(x+k,rnd(z)+j*dir),col,9+85*j/h);
            // 只压暗曲线贴边的光迹，保留曲线与网格间穿行的亮线。
            if(V.boost>0)for(int j=-3;j<=3;j++)blend(PIX(x+k,rnd(py)+j),BASE,(int)(126*V.boost));
            line(x+k-1,last,x+k,py,col,wide?2.6f:2.2f,1);
            last=py;
        }
    }
    disc(x+w,rnd(last),3.8f,power()<0?MINT:V.ink,1);
    disc(x+w,rnd(last),1.75f,WHITE,1);
}
// 按结束符顺序存放各图标，去掉定长数组的尾部填充。
static const i8 mark[]={
    -9,-8,9,-8,9,5,1,5,-5,10,-5,5,-9,5,-9,-8,99,-5,-3,5,-3,99,-5,1,1,1,100,
    -9,8,-9,-3,-3,-8,9,-8,9,4,4,9,-9,9,99,-9,-3,-3,-3,-3,-8,99,-4,1,4,1,99,-4,5,1,5,100,
    0,-11,9,10,0,5,-9,10,0,-11,100,
    -10,5,-6,5,99,10,5,6,5,99,0,2,6,-4,100,
    -11,1,-6,1,-2,-9,3,9,6,-1,11,-1,100,
    -4,6,-4,-7,9,-10,9,3,99,-4,-3,9,-6,100,
    -9,-7,9,-7,99,-9,0,9,0,99,-9,7,9,7,100,
    -7,10,-7,-9,1,-7,9,-9,9,2,1,4,-7,2,100,
    2,-11,-8,2,-1,2,-3,11,8,-3,1,-3,2,-11,100,
    0,-6,0,0,4,3,100,
    -11,-3,0,-3,0,-9,11,0,0,9,0,3,-11,3,-11,-3,100,
    -4,-8,-3,-6,99,-8,-5,1,-5,99,-4,-5,-7,-1,-3,-1,99,-1,-3,-4,1,-8,4,99,0,0,-4,5,-8,7,100,
    -3,4,0,7,99,3,-5,3,4,99,6,-8,6,6,5,7,3,7,100
#ifdef XIAOHA_QEMU
    // 一级菜单的电池图标。
    ,-8,-5,5,-5,5,5,-8,5,-8,-5,99,8,-2,8,2,99,-5,0,1,0,100
#endif
};
static void icon(int id,int x,int y,f s,Color col){
    const i8 *p=mark;int start=1;
    for(int i=0;i<id;i++)while(*p++!=100){}
    f a=0,b=0;
    while(*p!=100){
        if(*p==99){start=1;p++;continue;}
        f u=x+p[0]*s,v=y+p[1]*abs_f(s);
        if(!start)line(a,b,u,v,col,1.85f,1);
        start=0;a=u;b=v;p+=2;
    }
    if(id==3){arc(x,y,11,151,389,col,2);disc(x,y+2,2,col,1);}
    if(id==5){disc(x-6*s,y+6*s,3.3f*s,col,1);disc(x+7*s,y+3*s,3.3f*s,col,1);}
    if(id==6)for(int j=-1;j<=1;j++)box(x+(j? -5:2),y+j*7-2,5,5,col,1);
    if(id==9)arc(x,y,9,0,360,col,1.65f);
}

#ifdef XIAOHA_QEMU
#include "../xiaoha/view.h"
#define DISPLAY_SOC (XH_BOUND ? XH.saved.soc : I(20))
#define DISPLAY_KM (XH_BOUND ? xh_km(&XH) : rnd(F(36)))
#else
#define DISPLAY_SOC I(20)
#define DISPLAY_KM rnd(F(36))
#endif

static void trip_reading(int trip){
    char s[24];
    icon(7,48,148,.82f,GREY);left(65,148,17,GREY,"本次行程");
    dec(s,rnd(F(40)*10));pair(39,202,36,WHITE,s,"km",0);
    box(39,235,165,1,GREY,.27f);
    icon(9,48,264,.9f,GREY);
    fmt(s,24,"%d h  %02d min",I(48)/60,I(48)%60);
    left(67,264,21,WHITE,s);
    if(trip){
        right(815,148,17,GREY,"平均车速");
        dec(s,rnd(F(792)*10));pair(815,202,34,WHITE,I(48)?s:"--","km/h",2);
        box(650,235,165,1,GREY,.27f);
        left(650,264,16,GREY,"极速");
        fmt(s,24,"%d",rnd(F(788)));pair(815,264,22,WHITE,I(48)&&F(792)>F(788)?"--":s,"km/h",2);
        left(39,364,16,GREY,"峰值输出");watts(120,364,rnd(F(796)),19,WHITE,0);
        left(638,364,16,GREY,"峰值回收");watts(815,364,-rnd(F(800)),19,MINT,2);
    }else if(V.gear){
        int n=power();
        Color color=n<0?MINT:GREY;
        icon(8,729,148,.82f,color);right(815,148,17,color,n<0?"回收功率":"瞬时功率");
        watts(815,202,n,36,n<0?MINT:WHITE,2);graph(0);
    }else{
#ifdef XIAOHA_QEMU
        int km=DISPLAY_KM;
        right(815,148,17,GREY,"剩余续航");fmt(s,24,"%d",km);
        pair(815,202,37,WHITE,km<0?"--":s,"km",2);
        box(650,235,165,1,GREY,.29f);fmt(s,24,"电量  %d%%",DISPLAY_SOC);
#else
        right(815,148,17,GREY,"剩余续航");fmt(s,24,"%d",rnd(F(36)));
        pair(815,202,37,WHITE,s,"km",2);
        box(650,235,165,1,GREY,.29f);fmt(s,24,"电量  %d%%",I(20));
#endif
        right(815,264,19,GREY,s);
    }
}
static void distance(int x,int m){
    char s[24];int km=m>=1000;
    if(km)dec(s,(m+50)/100);
    else fmt(s,24,"%d",m);
    pair(x,198,37,WHITE,m<0?"--":s,km?"km":"m",1);
}
static void nav(void){
    if(!I(672)){
        icon(2,123,187,1.8f,DIM);mid(123,244,20,GREY,"等待导航");
        icon(7,731,187,1.8f,DIM);mid(731,244,20,GREY,V.s[676]?"投屏导航":"尚无路线");
        return;
    }
    unsigned turn=V.s[680];
    ((void(*)(void*,unsigned,f,f,f,f,f,f,f))0x3455c815)(C,turn,71,144,29,RGBA(SKY,1));
    left(98,144,17,SKY,turn<22?((const char*const*)0x34579548)[turn]:"前方道路");
    icon(7,681,144,1,SKY);left(704,144,18,SKY,"剩余里程");
    distance(123,I(684));distance(731,I(688));
    box(34,236,178,1,SKY,.43f);box(642,236,178,1,SKY,.43f);
    fit(123,268,V.s[700]?TXT(700):"前方道路",19,WHITE);
    int minutes=I(96)*60+I(100)+(I(692)+30)/60;
    char s[24];fmt(s,24,"%02d:%02d  到达",minutes/60%24,minutes%60);
    mid(731,267,21,GREY,I(692)>0?s:"--:--");
}
#if DISC_STYLE
#include "disc-preview.h"
#endif
static void music(void){
    int conn=I(284),playing=conn&&I(288);
    if(playing)V.playMs+=V.frameMs;
#if DISC_STYLE==4
    // 独立的开合时钟允许曲目暂停时继续合拢，快速反向时沿原轨迹返回。
    int slide=V.sleeveMs+(playing?V.frameMs:-V.frameMs);
    V.sleeveMs=slide<0?0:slide>320?320:slide;
#endif
#if DISC_STYLE
    artwork(V.playMs);
#else
    disc(150,201,76,0x242a38,1);disc(150,201,68,0x0e111b,1);
    // 原封套后的六道沟槽依次反光。回绕发生在封套下方，暂停、断连时维持角度。
    int angle=(int)(V.playMs/14%180)-90;
    for(int i=0;i<6;i++){
        int r=38+i*5;
        arc(150,201,r,-66,66,0x292f39,1);
        arc(150,201,r,angle-15,angle+15,0x59647b,1.6f);
        arc(150,201,r,angle-4,angle+4,0xc6d4e6,1.3f);
    }
    for(int i=0;i<153;i++){
        int wid=153;
        box(36,125+i,wid,1,0x0d142c,1);
        box(36,125+i,wid,1,V.ink,.12f+.44f*i/153);
    }
    disc(141,173,19,0xffe9d6,.96f);
    for(int i=0;i<153;i++){
        int height=42+abs_i(i-75)/3+(i<57?i/2:57-i/2);
        box(36+i,278-height,1,height,0x121c37,.92f);
        int h=22+abs_i(i-43)/3;
        box(36+i,278-h,1,h,0x091321,.95f);
    }
#endif
#if DISC_STYLE==7
    mid(128,294,16,GREY,conn?"蓝牙音乐":"等待连接");
#else
    const int x=DISC_STYLE?83:52,y=DISC_STYLE?294:253;
    for(int i=0;i<4;i++){
        int h=playing?5+abs_i((I(1556)/45+i*7)%28-14):5+i*3;
        box(x+i*5,y+7-h,2,h,DISC_STYLE?V.ink:WHITE,1);
    }
    left(x+27,y,DISC_STYLE?16:14,DISC_STYLE?GREY:WHITE,conn?"蓝牙音乐":"等待连接");
#endif
    fit(726,161,conn&&V.s[308]?TXT(308):conn?"未知曲目":"未连接",23,WHITE);
    fit(726,195,conn&&V.s[372]?TXT(372):"等待手机播放",16,GREY);
    if(conn){
        box(642,226,168,3,GREY,.4f);box(642,226,rnd(168*sat(F(304))),3,V.ink,1);
        mid(726,273,18,V.ink,playing?"正在播放":"已暂停");
    }else icon(5,726,265,1.4f,DIM);
}
static void power_page(void){
    for(int i=0;i<2;i++){
        int x=i?731:123,raw=power();
        int active=i?raw<0:raw>0;
        Color color=active?(i?MINT:V.ink):GREY;
        icon(8,x-51,145,.9f,color);mid(x+11,145,17,color,i?"回收功率":"输出功率");
        watts(x,199,active?raw:0,38,active?color:raw?DIM:WHITE,1);
        box(x-89,236,178,1,color,.55f);
        left(x-74,267,15,GREY,"峰值");
        watts(x+20,266,rnd(i?F(800):F(796)),21,WHITE,1);
    }
    graph(1);
}
void cockpit(u8 *ctx,const u8 *s,void *palette){
    (void)palette;
    bind(ctx,s);
    u8 orig=C[17];C[17]=1;
    dial();
    switch(page()){
        case HOME:case TRIP:trip_reading(page()==TRIP);break;
        case POWER:power_page();break;
        case NAV:nav();break;
        case MUSIC:music();break;
        case MSG:{
            icon(0,117,175,2,GREY);mid(117,229,19,WHITE,"消息中心");
            mid(117,262,15,DIM,"车辆与手机");
            right(815,156,16,GREY,"当前状态");
            right(815,204,21,WHITE,U[121]?"车辆提醒":I(284)?"已连接蓝牙音乐":I(672)?"正在导航":"暂无消息");
            char time[16];fmt(time,16,"%02d:%02d",I(96),I(100));
            right(815,249,18,GREY,time);
            break;
        }
        case PREFS:
            icon(6,117,175,1.9f,V.ink);mid(117,231,21,WHITE,"设置");
            mid(731,169,18,GREY,"车辆控制   连接手机");
            mid(731,215,18,GREY,"设备信息   仪表设置");
#ifdef XIAOHA_QEMU
            mid(731,261,18,GREY,"电池设置");
            mid(731,307,16,V.ink,"按确认进入");break;
#else
            mid(731,263,16,V.ink,"按确认进入");break;
#endif
    }
    C[17]=orig;
}

// 开始点亮跟随原生相位，落沿后仅延长显示 110 毫秒。撤销或换向时立刻清除原方向。
static unsigned turn_lights(void){
    unsigned mask=I(60)?3:(!!I(52)|((!!I(56))<<1));
    unsigned now=I(1556);
    if(I(1572)){
        V.phase=1;
        V.lit=mask;
    }else{
        if(V.phase){V.phase=0;V.fallAt=now;}
        V.lit&=now-V.fallAt<110?mask:0;
    }
    return V.lit;
}
// 实心箭头内部逐行填满，轮廓沿用同一条抗锯齿路径。关闭时只显示暗色外框。
static void arrow(int x,int y,int rightward,int active){
    if(active){
        box(rightward?x-10:x-1,y-3,11,6,GREEN,1);
        for(int j=-8;j<=8;j++){
            int w=11-abs_i(j)*10/9;
            box(rightward?x:x-w,y+j,w,1,GREEN,1);
        }
    }
    icon(10,x,y,rightward?1:-1,active?GREEN:0x303946);
}
static void lamp(unsigned id,int center,int y,Color color){
    // 原图每字节的高四位是重复次数减一，低四位是覆盖率。
    // 仅缓存相邻两行。对覆盖率做 32 到 24 的双线性采样，透明区不读写背景。
    const u8 *rle=(const u8*)id;
    u8 rows[2][32];
    int run=0,value=0,dy=y-12;
    for(int j=0;j<32;j++){
        u8 *cur=rows[j&1],*prev=rows[(j&1)^1];
        for(int i=0;i<32;i++){
            if(!run){value=*rle++;run=(value>>4)+1;}
            cur[i]=value&15;
            run--;
        }
        if(!(j&3))continue;
        int b=2*(j&3)-1;
        u8 *dst=PIX(center-12,dy);
        dy++;
        for(int i=1;i<32;i++)if(i&3){
            int a=2*(i&3)-1;
            int v=(prev[i-1]*(6-a)+prev[i]*a)*(6-b)+(cur[i-1]*(6-a)+cur[i]*a)*b;
            if(v)blend(dst,color,(v*256+270)/540);
            dst+=3;
        }
    }
}
// 内置主题按状态分别画灯，自动大灯、示廓灯和侧撑不应引起整行布局切换。
void header(u8 *ctx,const u8 *s,f r,f g,f b,f a){
    bind(ctx,s);
#ifdef XH_NTM_MENU
    // 部分主题在设置页下方也绘制整屏内容。避免它的时间、页签与公共栏叠字。
    if(U[3] && U[1]==4 && ext_theme()){
        box(0,0,854,37,0x090b12,1);
        box(0,422,854,58,0x090b12,1);
    }
#endif
    unsigned signals=turn_lights();
#ifdef XIAOHA_QEMU
    (void)r;(void)g;(void)b;(void)a;
#else
    if(ext_theme()){
        ((void(*)(void*,const u8*,f,f,f,f))0x34551d4d)(ctx,s,r,g,b,a);
        for(int i=0;i<2;i++)if(signals&(1u<<i))arrow(i?480:374,18,i,1);
        return;
    }
#endif
    // 原生告警弹窗从第 37 行开始。固定整栏，不让弹窗截断灯光图标的下缘。
    int y=21;
    char str[24];
    int soc=DISPLAY_SOC,km=DISPLAY_KM;
#ifdef MIOS15
    // 充电环、数字和续航共用顶栏本帧的显示快照，不改写任何原车车况或充满判定。
    V.chargeSoc=soc;
    V.chargeKm=XH_BOUND?(u16)km:0xfffe;
#endif
    Color battery=soc>18?WHITE:0xff453a;
    // 电池也只描外轮廓，未填充的部分透出顶栏渐变。
    for(int i=0;i<2;i++){
        box(21,y-7+13*i,26,2,battery,1);
        box(21+24*i,y-5,2,11,battery,1);
    }
    box(49,y-3,2,7,battery,1);
    if(soc>0)box(24,y-4,rnd(20*sat(soc*.01f)),9,soc>18?GREEN:battery,1);
    fmt(str,24,"%d%%",soc);left(57,y,19,battery,str);
    box(116,y-7,1,15,DIM,.4f);
    fmt(str,24,"%d",km);pair(128,y,19,WHITE,km<0?"--":str,"km",0);
    mid(210,y,18,I(64)?GREEN:DIM,"TCS");
    // 与原生 ABS 红灯、橙灯、闪烁、常规开关及未上报状态的优先级一致。
    int abs=I(128);
    if(I(120)||I(116)||I(112)||((abs==3||I(108))&&!I(124)&&abs!=1&&abs!=2)){
        if(I(120)||I(116)||!I(112)||I(1576))
            lamp(0x34579034,253,y,I(120)?0xff453a:0xf58e18);
    }else mid(253,y,18,abs==1?GREEN:I(124)||abs==2?DIM:GREY,"ABS");
    if(I(144))lamp(0x34577bc6,287,y,0xf8ae20);
#ifdef MIOS15
    if(I(152))lamp(0x34577deb,343,y,0xf58e18);
    if(I(160)>0)lamp(0x34577f64,372,y,I(160)>2?0xff6537:AMBER);
    if(I(232))lamp(0x345780ae,482,y,AMBER);
    if(I(188))lamp(0x345781b9,511,y,0xff453a);
#else
    if(I(152))lamp(0x34577deb,371,y,0xf58e18);
    if(I(188))lamp(0x345781b9,483,y,0xff453a);
#endif
    arrow(315,y,0,signals&1);
    arrow(539,y,1,signals&2);
    int ready=I(28)&&!I(32);
#ifdef MIOS15
    if(!ready && I(236) && !V.s[0x676])
        mid(427,y,18,GREEN,I(256)?"已充满":"充电中");
    else mid(427,y,19,ready?GREEN:AMBER,ready?"READY":"PARK");
    // 使用 1.5 归一化的四态大灯，和原生投屏栏共用同一判定。
    unsigned beam=V.s[0x675];
    if(beam && beam<=4){
        unsigned glyph=beam==1?0x3457886d:beam==2?0x345789ca:
                       beam==4&&I(80)?0x34577a6c:0x34578753;
        lamp(glyph,567,y,beam>=3?SKY:GREEN);
    }
#else
    mid(427,y,19,ready?GREEN:AMBER,ready?"READY":"PARK");
    if(I(76)||I(72)||I(80))lamp(I(76)?0x34578753:I(72)?0x3457886d:0x345789ca,567,y,I(76)?SKY:GREEN);
#endif
    if(I(132))lamp(0x34578604,595,y,GREEN);
    if(I(84)||I(68))mid(632,y,18,GREEN,"CCS");
    lamp(I(284)?0x345782ab:0x345783e9,667,y,(I(176)||I(284))?SKY:0x566274);
    for(int i=0;i<4;i++)box(690+i*5,y+4-i*4,3,4+i*4,i<I(184)?GREY:0x4a5669,1);
    fmt(str,24,"%d°C",I(196));mid(744,y,19,WHITE,I(192)?str:"--°C");
    fmt(str,24,"%02d:%02d",I(96),I(100));right(833,y,19,WHITE,str);
}
static void display_options(void){
    static const char *const names[]={"屏幕背光亮度","底部氛围背景","功率显示单位","氮气加速特效",
        "氮气进入延时","地平线随动","主题管理","运动","功率曲线","返回主仪表"};
    static const char *const ambient[]={"跟随","炽焰红","海湾蓝","极光绿","关闭"};
    static const char *const unit[]={"自动","瓦特 W","千瓦 kW"};
    static const char *const horizon[]={"关闭","倾角","俯仰"};
    enum {last=sizeof(names)/sizeof(*names)-1};
    int selected=V.option?6+V.option:U[26]==19?last:U[26]-12;
    int second=selected>=5;
    box(205,50,649,372,0x030508,1);
    left(234,84,21,WHITE,"仪表设置");
    right(810,84,15,V.ink,second?"2 / 2":"1 / 2");
    for(int row=0;row<(second?last-4:5);row++){
        int i=row+second*5,y=147+row*57;
        if(U[128]&&selected==i){
            box(215,y-23,611,46,V.ink,.16f);
            box(221,y-13,3,26,V.ink,1);
        }
        left(239,y,17,WHITE,names[i]);
        // 两个内置中文字库都没有“刻”，单独补齐这一枚矢量字形。
        if(i==7){
            icon(11,281,y,1,WHITE);icon(12,281,y,1,WHITE);
            left(290,y,17,WHITE,"度");
        }
        char buf[24];
        const char *s=buf;
        int on;
        switch(i){
            case 0:fmt(buf,24,"%d%%",U[40]);break;
            case 1:s=ambient[U[36]<5?U[36]:0];break;
            case 2:s=unit[U[37]<3?U[37]:0];break;
            case 4:{
                int lag=*(const u8*)0x3457a00c;
                fmt(buf,24,"%d.%d s",lag/2,lag%2*5);break;
            }
            case 5:s=horizon[U[38]<3?U[38]:0];break;
            case 6:s="内置仪表";break;
            case last:s="返回";break;
            default:
                on=i==3?*(const u8*)0x3457a00d:!(V.hidden&(i==7?HIDE_SCALE:HIDE_GRAPH));
                ((void(*)(void*,f,f,f,f,f,f,f,f,f))0x345484e1)(C,763,y-11,47,22,11,RGBA((on?V.ink:0x36404f),.88f));
                disc(on?799:774,y,9,WHITE,1);
                continue;
        }
        right(792,y,16,V.ink,s);
        line(805,y-5,810,y,GREY,1.5f,1);line(810,y,805,y+5,GREY,1.5f,1);
    }
}
// 仅把内置详情层蓝色界面元素换成当前挡色，保留投屏画面、预警层和外部主题。
static void secondary(void){
    if(!U[3] || (U[1]==1&&U[20]==0&&V.s[676]))return;
    Color col=V.ink;
    for(int y=50;y<421;y++){
        u8 *p=PIX(0,y);
        for(int x=0;x<854;x++,p+=3){
            int blue=p[0],green=p[1],red=p[2],d=blue-red;
            if(d<6||red>119||green>=blue||green<=red||green-red>d*4/5)continue;
            int base=red,amount=d;
            if(d>75){base=red/4;amount=blue-base;}
            for(int k=0;k<3;k++)p[k]=base+((amount*((col>>(8*k))&255))>>8);
        }
    }
}
void footer(u8 *ctx,const u8 *s,void *palette){
    bind(ctx,s);
#ifdef XH_NTM_MENU
    int external=ext_theme()!=0;
    if(!external)secondary();
#else
    if(ext_theme()){
        ((void(*)(void*,const u8*,void*))0x3455bf55)(ctx,s,palette);
        return;
    }
    secondary();
#endif
    int p=page();
    if(U[3]){
        if(U[1]==1)p=U[20]==0?NAV:U[20]==3?TRIP:POWER;
        else p=U[1]==4?PREFS:U[1]==3?MUSIC:MSG;
    }
    u8 prev=C[17];C[17]=1;
    if(U[3]&&U[1]==4&&!U[129]&&*(f*)(U+12)>.98f){
#ifdef XIAOHA_QEMU
        xh_category();
        if(V.batteryTab){xh_draw();U[120]=255;}
        else
#endif
        if(U[25]==3
#ifdef XH_NTM_MENU
            && !external
#endif
        )display_options();
    }
#ifdef XH_NTM_MENU
    if(external){
        C[17]=prev;
        ((void(*)(void*,const u8*,void*))0x3455bf55)(ctx,s,palette);
        return;
    }
#endif
    box(0,422,854,58,0x06090d,1);box(0,422,854,1,0x29303a,1);
    box(211,441,1,20,DIM,.32f);box(642,441,1,20,DIM,.32f);
    for(int i=0;i<7;i++){
        int x=427+(i-3)*52;
        icon(i,x,451,1,i==p?WHITE:DIM);
        if(i==p)box(x-10,468,20,3,V.ink,1);
    }
    char buf[24];left(26,451,15,GREY,"ODO");
    fmt(buf,24,"%d",rnd(F(44)));pair(78,451,20,WHITE,buf,"km",0);
    for(int i=0;i<2;i++){
        int x=667+i*76;
        left(x,451,15,GREY,i?"后":"前");
        if(I(208+4*i)){
            dec(buf,rnd(F(216+4*i)*10));left(x+23,451,19,WHITE,buf);
            fmt(buf,24,"%d°",I(224+4*i));left(x+23,471,12,GREY,buf);
        }else left(x+23,451,19,DIM,"--");
    }
    left(811,451,14,GREY,"bar");
    C[17]=prev;
}

#ifdef MIOS15
_Static_assert(__builtin_offsetof(Panel,chargeSoc)==93 && __builtin_offsetof(Panel,chargeKm)==94,
               "充电页读数偏移改变");
// 以下四处仅为内置充电页的绘图取值，原始状态指针、双电池信息与充电判断由作者代码持有。
__attribute__((naked)) void charge_ring(void){
    __asm__ volatile(
        "push {r3}\n"
        "ldr r3,=0x345894fd\n"
        "ldrb r3,[r3]\n"
        "vmov s15,r3\n"
        "pop {r3}\n"
        "bx lr\n");
}
__attribute__((naked)) void charge_number(void){
    __asm__ volatile(
        "ldr r3,=0x345894fd\n"
        "ldrb r3,[r3]\n"
        "add r0,sp,#0x188\n"
        "bx lr\n");
}
__attribute__((naked)) void charge_distance(void){
    __asm__ volatile(
        "ldr r3,=0x345894fe\n"
        "ldrsh r3,[r3]\n"
        "cmn r3,#2\n"
        "it eq\n"
        "vmoveq r3,s15\n"
        "bx lr\n");
}
__attribute__((used)) static const char range_unknown[]="-- km";
__attribute__((naked)) void charge_unit(void){
    __asm__ volatile(
        "ldr r2,=0x3456c6be\n"
        "cmp r3,#0\n"
        "it lt\n"
        "ldrlt r2,=range_unknown\n"
        "movs r1,#64\n"
        "bx lr\n");
}
#endif
