/* 与 Flow 共用字体、挡位色和底栏。滚轮选中，确认修改，返回取消。 */
// 保留原生侧栏的圆角、描边和挡位色。仅把第四行的选中底纹下移一个行距。
static void xh_category(void){
    int active=V.batteryTab;
    Color muted=dimmed(V.ink,.26f)+0x606066;
    if(active){
        // 取完完整的 54 像素行距，覆盖焦点停稳后圆角底边和抗锯齿像素。
        // 每行从空白处取底色，避免复制原行的图标和文字。
        for(int y=260;y<314;y++){
            u8 *src=PIX(24,y);
            for(int x=24;x<196;x++,src+=3){
                u8 *bg=x>=36&&x<148?PIX(158,y):src;
                for(int k=0;k<3;k++){
                    src[54*854*3+k]=bg[k];
                    src[k]=PIX(21,y)[k];
                }
            }
        }
        for(int i=0;i<2;i++){
            int y=284+i*7;
            box(39,y-1,16,2,muted,1);
            disc(49-i*5,y,2.5f,muted,1);
        }
        left(66,287,16,0x899db9,"仪表设置");
    }
    Color glyph=active?V.ink:muted,caption=active?WHITE:0x899db9;
#ifdef XH_NTM_MENU
    // 公共页用亮色选中底，与其余四项一致用深色图标和文字。
    if(active&&ext_theme())glyph=caption=0;
#endif
    icon(13,47,341,1,glyph);
    left(66,341,16,caption,"电池设置");
}
static void xh_highlight(int x,int y,int w,int i){
    if(LAB.page==XH_MENU&&LAB.selected==i){
        box(x,y-24,w,48,V.ink,.16f);
        box(x,y-13,3,26,V.ink,1);
    }
}
#ifdef XH_SCAN_DIAG
__attribute__((noinline)) static void scan_view(void){
    char line1[72];
    // 首次选中电池设置的预览也要查询，离开后不再轮询。
    if(LAB.now-LAB.pollAt>=1000)scan_request(1);
    ScanStatus *r=&SCAN.current;
    int linked=SCAN.at && LAB.now-SCAN.at<3200 && RX.opened!=RX.closed;
    const char *status=!linked?"等待通信":r->mode==SCAN_ACTIVE?"主动模式":
        r->mode==SCAN_PASSIVE?"被动模式":r->mode==SCAN_IDLE?"未开启":"其他任务";
    box(488,249,324,1,0x26303b,1);
    left(488,276,16,WHITE,"蓝牙诊断");
    right(812,276,16,linked&&r->mode==SCAN_ACTIVE?MINT:AMBER,status);
    if(linked){
        fmt(line1,sizeof(line1),"广播 %u   识别 %u   确认 %u",r->reports,r->recognized,r->acked);
        left(488,309,15,GREY,line1);
    }
    const char *notice=linked?"M33 / A7 在线":"M33 / A7 等待中";
#ifdef XH_LINK_RETRY
    if(!linked)notice=RX.opened==RX.closed?"等待 A7":RX.ep.dst==ANY?"等待 M33":"等待回包";
#endif
    if(LAB.requestAt && LAB.now-LAB.requestAt<5000){
#ifdef XH_LINK_RETRY
        notice=r->ticket!=LAB.requestAt?(RX.requested && LAB.now-LAB.requestAt<4500?"检测中":"未收到确认"):
#else
        notice=r->ticket!=LAB.requestAt?(LAB.now-LAB.requestAt<2000?"检测中":"未收到确认"):
#endif
            r->result==SEARCH_REQUESTED?"M33 已确认":r->result==SEARCH_COOLDOWN?"请稍后重试":"暂不可用";
    }
    left(488,343,16,linked?MINT:AMBER,notice);
    fmt(line1,sizeof(line1),"最近 %u 秒前",(LAB.now-RX.seen)/1000);
    right(812,343,16,GREY,RX.used?line1:"暂无电量");
}
#endif
static void xh_draw(void){
    char v[24];
    box(205,50,649,372,0x030508,1);
    box(459,76,1,310,0x26303b,1);
    left(234,84,21,WHITE,"电池设置");
    right(432,84,16,LAB.live?MINT:GREY,!XH_BOUND?"未绑定":LAB.live?"接收中":"等待广播");
    fmt(v,24,"%d%%",XH.saved.soc);
    left(234,154,34,WHITE,XH_BOUND?v:"--");
    int km=xh_km(&XH);
    fmt(v,24,"%d km",km);
    right(432,159,20,V.ink,km<0?"-- km":v);
    left(234,209,17,GREY,XH_BOUND?XH.saved.number:"使用原车电量");
    box(234,FIRST_ROW==3?238:246,198,1,0x26303b,1);
    int rangeY=FIRST_ROW==3?266:292;
    xh_highlight(217,rangeY,228,0);
    left(234,rangeY,17,WHITE,"100% 续航");
    fmt(v,24,"%d km",XH.saved.full_km);
    right(432,rangeY,17,V.ink,XH.saved.full_km?v:"设置");
    if(XH_BOUND){
        int removeY=FIRST_ROW==3?318:351;
        xh_highlight(217,removeY,228,1);
        left(234,removeY,17,WHITE,"解除绑定");
        right(432,removeY,17,GREY,">");
    }
#ifdef XH_SCAN_DIAG
    xh_highlight(217,370,228,2);
    left(234,370,17,V.ink,"重新发现设备");
    right(432,370,17,V.ink,">");
#endif
    int p=LAB.page;
    if(p<=XH_MENU){
        left(488,84,19,WHITE,"选择电池");
        fmt(v,24,"%d",LAB.count);
        right(812,84,17,V.ink,v);
#ifdef XH_SCAN_DIAG
        scan_view();
#endif
        if(!LAB.count)mid(646,FIRST_ROW==3?174:232,20,GREY,"等待蓝牙广播");
        int visible=FIRST_ROW==3?2:4,last=FIRST_ROW+visible-1;
        int start=LAB.selected>last?LAB.selected-last:0;
        for(int i=start;i<LAB.count&&i<start+visible;i++){
            XhReading *r=&XH.rows[LAB.indices[i]].reading;
            int y=(FIRST_ROW==3?143:151)+(i-start)*57;
            xh_highlight(473,y,353,i+FIRST_ROW);
            left(488,y,15,GREY,r->hbb?"HBB":"HB");
            left(536,y,19,WHITE,r->number);
            if(xh_same(r->number,XH.saved.number))right(746,y,15,MINT,"已绑定");
            fmt(v,24,"%d%%",r->soc);
            right(812,y,19,r->soc>18?WHITE:AMBER,v);
        }
        left(488,387,15,DIM,p?"滚轮选择     确认进入     返回退出":"确认进入");
    }else{
        const char *title,*value,*hint="确认    /    返回取消";
        if(p==XH_RANGE){
            title="100% 电量续航";
            fmt(v,24,"%d km",LAB.draft);value=v;
            hint="滚轮  1 km     左右  10 km     确认保存";
        }else if(p==XH_GONE){
            title="未收到广播";value="请重新选择";
        }else if(p==XH_REMOVE){
            title="解除绑定并使用原车电量";value=XH.saved.number;
        }else{
            title=XH_BOUND?"切换绑定电池":"绑定电池";value=LAB.pending;
        }
        mid(646,144,20,WHITE,title);
        mid(646,221,34,V.ink,value);
        mid(646,315,16,GREY,hint);
    }
}
