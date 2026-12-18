// 内置音乐页采用 D 落日封套。每次只编译一种图案，其余样式单独仿真。
__attribute__((noinline)) static void artwork(unsigned tick){
    const int cx=128,cy=193;
#if DISC_STYLE==1 || DISC_STYLE==2
    // 以平滑往复的反光模拟唱片表面，计算限制在圆盘内。
    f travel=ease(abs_i((int)(tick%4400)-2200)/2200.f);
#if DISC_STYLE==1
    f tilt=.25f+.67f*travel;
#else
    f tilt=-.48f+1.48f*travel;
    f norm=1/__builtin_sqrtf(1+tilt*tilt);
#endif
    for(int y=-79;y<=79;y++)for(int x=-79;x<=79;x++){
        int r2=x*x+y*y;
        if(r2>=79*79||r2<16*16)continue;
        f r=__builtin_sqrtf((f)r2);
        f c=(x+y*tilt)/r;
        u8 *p=PIX(cx+x,cy+y);
#if DISC_STYLE==1
        f light=sat(1-abs_f(c)*2.6f);
        f rings=abs_f(fract(r*.41f)-.5f);
        int k=16+(int)((12+53*light*light)*(1.35f-rings*1.6f));
        if(((int)r%16)==0)k-=9;
        p[0]=k+12;p[1]=k+5;p[2]=k;
#else
        c*=norm;
        f a=abs_f(c),l=.38f+.47f*sat(1-abs_f(a-.75f)*2);
        f d=norm*(x*tilt-y)/r;
        for(int i=0;i<3;i++){
            f rainbow=sat(1.06f-abs_f(c+(i-1)*.22f)*2.4f);
            f tint=sat(1-abs_f(d-(i-1)*.18f)*3.1f);
            p[i]=(u8)(238*sat(l+.47f*rainbow+.43f*tint-i*.032f));
        }
#endif
    }
    arc(cx,cy,79,0,360,0x7b8496,1.5f);
#if DISC_STYLE==1
    disc(cx,cy,30,BASE,1);
    disc(cx,cy,27,V.ink,1);
    int sweep=(tick/10)%360;
    arc(cx,cy,22,sweep,sweep+112,WHITE,1.4f);
    disc(cx,cy,5,0x151823,1);
    disc(cx,cy,2,WHITE,1);
    // 唱臂与唱针
    disc(200,123,11,0x353d4c,1);
    disc(200,123,6,GREY,1);
    line(200,123,191,192,WHITE,3,1);
    line(191,192,175,210,WHITE,3,1);
    line(178,205,169,215,GREY,8,1);
#else
    arc(cx,cy,75,0,360,0x545f78,1.3f);
    disc(cx,cy,26,0x182338,1);
    disc(cx,cy,21,0x92a2bb,1);
    disc(cx,cy,19,0x354155,1);
    disc(cx,cy,12,BASE,1);
    arc(cx,cy,12,0,360,0xdce9ff,1.6f);
#endif
#elif DISC_STYLE==3
    // 由播放时长驱动的装饰声波，不读取音频采样。暂停时冻结相位。
    disc(cx,cy,56,V.ink,.16f);
    disc(cx,cy,49,V.ink,.12f);
    arc(cx,cy,53,0,360,V.ink,1.4f);
    f x=0,y=-1;
    for(int i=0;i<72;i++){
        f t=fract(i*.05556f-tick*.00058f);
        f wave=ease(abs_f(t-.5f)*2);
        f beat=abs_f(fract(i*.618f+tick*.0013f)-.5f)*2;
        f radius=64+wave*13+beat*9;
        line(cx+x*61,cy+y*61,cx+x*radius,cy+y*radius,i%18?V.ink:WHITE,2.7f,.52f+.48f*wave);
        f nx=.9961947f*x-.0871557f*y;
        y=.9961947f*y+.0871557f*x;x=nx;
    }
    icon(5,cx-2,cy,2.1f,WHITE);
    icon(5,cx-1,cy,2.1f,WHITE);
    icon(5,cx,cy,2.1f,WHITE);
#elif DISC_STYLE==4
    // 圆角封套与露出的唱片。落日下方以短线模拟水面反光。
    int shift=rnd(14*sweep(V.sleeveMs)),cover=cx-shift;
    if(shift){
        int x=cx+shift;
        disc(x,cy,72,0x2b3140,1);
        disc(x,cy,69,0x10131e,1);
        int pos=(int)(tick/13%180)-90;
        for(int r=44;r<=64;r+=5){
            arc(x,cy,r,-59,59,0x404553,1);
            arc(x,cy,r,pos-7,pos+7,0x82899e,1);
        }
    }
    for(int j=-72;j<=72;j++){
        int dy=abs_i(j)-56;
        int w=dy>0?56+rnd(__builtin_sqrtf(256-dy*dy)):72;
        box(cover-w,cy+j,2*w,1,0x291950,1);
        box(cover-w,cy+j,2*w,1,0xff9366,ease((72+j)/80.f));
        if(j>=8)box(cover-w,cy+j,2*w,1,0x101838,.49f+.51f*(j-8)/64);
    }
    disc(cover,cy-16,23,0xffefbb,1);
    for(int j=0;j<14;j++){
        int wave=abs_i((int)((tick/60+j*5)%24)-12);
        int w=15-j+wave/2;
        box(cover-w+wave-6,cy+9+j*3,2*w,1,0xffce8c,(.97f-j*.065f)*(.52f+wave*.04f));
    }
    for(int j=-72;j<72;j++){
        int h=abs_i(j-13)/4+abs_i((j+88)%37-18)/2;
        box(cover+j,cy+8-h,1,h,0x492055,.68f);
        int edge=abs_i(j-4)/5+abs_i((j+98)%61-30)/3;
        box(cover+j,cy+8-edge,1,edge,0x171934,1);
    }
#elif DISC_STYLE==5
    // 落日圆窗。把反光收进圆周，左右外轮廓始终固定。
    arc(cx,cy,74,0,360,0x485061,1.5f);
    int phase=(tick/19)%360;
    if(I(284)&&I(288))arc(cx,cy,74,phase,phase+72,0xffdfb8,2);
    for(int y=-68;y<=68;y++){
        int w=rnd(__builtin_sqrtf(68*68-y*y));
        if(!w)continue;
        box(cx-w,cy+y,2*w,1,0x29285c,1);
        box(cx-w,cy+y,2*w,1,0xff9562,ease((y+65)/73.f));
    }
    disc(cx,cy-6,27,0xffefbd,1);
    for(int y=9;y<=68;y++){
        int w=rnd(__builtin_sqrtf(68*68-y*y));
        if(!w)continue;
        box(cx-w,cy+y,2*w,1,0x181d43,1);
        box(cx-w,cy+y,2*w,1,0xfa7a65,.56f*ease((63-y)/54.f));
        if(y%4==2 && y<=54){
            int t=abs_i((int)((tick/55+y*7)%32)-16);
            int d=(57-y)*2/5+t/4;
            box(cx-d+t-8,cy+y,2*d,1,0xffda97,(61-y)*.017f);
        }
    }
#elif DISC_STYLE==6
    // 两道细弧围绕音符缓慢错开，中心与标题共用一条垂线。
    disc(cx,cy,67,0x101521,1);
    disc(cx,cy,67,V.ink,.045f);
    for(int r=36;r<=66;r+=6)arc(cx,cy,r,0,360,0x272e3b,1);
    int phase=(tick/22)%360;
    arc(cx,cy,74,0,360,0x303a4a,1.4f);
    arc(cx,cy,74,phase,phase+90,V.ink,2.4f);
    arc(cx,cy,74,phase+180,phase+218,0xdbe2ef,2.4f);
    arc(cx,cy,60,360-phase,435-phase,V.ink,1.4f);
    disc(cx,cy,34,V.ink,.17f);
    for(int k=-2;k<=1;k++)icon(5,cx+k,cy+1,2.05f,WHITE);
#elif DISC_STYLE==7
    // 以播放时间驱动镜像声纹。波形仅作装饰，未读取音频数据。
    int playing=I(284)&&I(288);
    for(int i=-12;i<=12;i++){
        f p=abs_i(i)/12.f;
        f wave=ease(abs_f(fract(tick*.00072f-p*.93f)-.5f)*2);
        f fine=ease(abs_f(fract(tick*.00118f+p*2.8f)-.5f)*2);
        f taper=1-p*p;
        f h=2+taper*(playing?11+wave*28+fine*18:5);
        int x=cx+i*7;
        line(x,cy-h,x,cy+h,V.ink,4,.56f+.44f*taper);
        line(x,cy-h,x,cy+h,WHITE,4,(1-p)*(1-p)*.9f);
    }
#endif
}
