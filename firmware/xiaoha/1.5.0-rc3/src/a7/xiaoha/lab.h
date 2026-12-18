#define XH_CANDIDATE 1
/* 仅用于本地 QEMU 的输入适配。没有蓝牙连接、扫描命令或总线写入。 */
#include "meter.h"
#define XH_QEMU_NATIVE 1
#include "xiaoha.c"
#include "meter.c"

enum { XH_MENU=1, XH_CONFIRM, XH_RANGE, XH_REMOVE, XH_GONE };
#ifdef XH_SCAN_DIAG
enum { FIRST_ROW=3 };
static void scan_request(u32 ticket);
#else
enum { FIRST_ROW=2 };
#endif
typedef struct {
    u32 magic, now, ack;
    u8 page, selected, live, count;
    XhMeter meter;
    u8 indices[XH_SLOTS];
    char pending[11];
    u16 draft;
    volatile u8 queue[8], head, tail;
#ifdef XH_SCAN_DIAG
    u32 requestAt, pollAt;
#endif
} XhLab;
typedef struct {
    u32 sequence;
    u8 restore, open, count, tap;
    XhSaved initial;
    u8 fields[XH_SLOTS][32];
} XhBatch;

/* 预览输入端和状态区不重叠，均在本构建扩展的清零区内。 */
#define LAB (*(XhLab*)0x34589500)
#define XH (LAB.meter)
#define XH_BOUND (XH.saved.number[0]!=0)
#define XH_BATCH (*(const XhBatch*)0x34589720)
_Static_assert(sizeof(XhLab)<=0x220 && sizeof(XhBatch)<=0x200,"小哈仿真状态越界");
_Static_assert(offsetof(XhLab,meter)==16 && sizeof(XhSaved)==14 && offsetof(XhBatch,fields)==22,"回放格式不匹配");

/* 按键线程只投递操作，列表、时间和设置由同一绘制线程读写。 */
static int xh_key(int kind,int key){
    if(!LAB.page)return 0;
    u8 write=LAB.head,next=(write+1)&7;
    if((kind==1||kind==2)&&next!=LAB.tail){
        LAB.queue[write]=kind==2?7:key;
        __atomic_store_n(&LAB.head,next,__ATOMIC_RELEASE);
    }
    return 1;
}
static void xh_show(void){
#ifdef XH_SCAN_DIAG
    LAB.selected=LAB.count?FIRST_ROW:2;
#else
    LAB.selected=LAB.count?FIRST_ROW:0;
#endif
    LAB.page=XH_MENU;
}
static void xh_open(void){
    // 进入设置的按键与普通滚轮同样排队。
    LAB.page=XH_MENU;
    xh_key(1,8);
}
static void xh_action(int k){
    int p=LAB.page,sel=LAB.selected;
    int ok=k==3||k==4;
    if(k==8){xh_show();return;}
    if(k==7){LAB.page=p==XH_MENU?0:XH_MENU;return;}
    if(p==XH_MENU){
        if(ok){
            if(sel==0){
                LAB.draft=XH.saved.full_km?XH.saved.full_km:80;
                LAB.page=XH_RANGE;
            }else if(sel==1)LAB.page=XH_REMOVE;
#ifdef XH_SCAN_DIAG
            else if(sel==2){
                if(!LAB.requestAt || LAB.now-LAB.requestAt>=5000){
                    LAB.requestAt=LAB.now>1?LAB.now:2;
                    scan_request(LAB.requestAt);
                }
            }
#endif
            else if(sel-FIRST_ROW<LAB.count){
                copy_number(LAB.pending,XH.rows[LAB.indices[sel-FIRST_ROW]].reading.number);
                LAB.page=XH_CONFIRM;
            }
        }else if(k==1||k==2||k==5||k==6){
            int n=LAB.count+FIRST_ROW,dir=k==1||k==5?-1:1;
            do{sel=(sel+n+dir)%n;}while(sel==1&&!XH_BOUND);
            LAB.selected=sel;
        }
    }else if(p==XH_RANGE&&!ok){
        int v=LAB.draft+(k==1?1:k==2?-1:k==5?-10:k==6?10:0);
        LAB.draft=v<1?1:v>XH_MAX_KM?XH_MAX_KM:v;
    }else if(ok){
        LAB.page=XH_MENU;
        if(p==XH_CONFIRM){
            if(!xh_bind(&XH,LAB.pending,LAB.now))LAB.page=XH_GONE;
            else LAB.selected=0;
        }else if(p==XH_RANGE)xh_set_full(&XH,LAB.draft);
        else if(p==XH_REMOVE){xh_unbind(&XH);xh_show();}
    }
}
#include "receiver.h"
#include "storage.h"
static void xh_frame(u32 now,int home){
    (void)home;
    LAB.magic=0x31424858;
    LAB.now=now;
    storage_restore();
    receive_tick(now);
    LAB.live=xh_live(&XH,now);
    unsigned count=0;
    for(unsigned i=0;i<XH_SLOTS;++i)if(XH.rows[i].reading.number[0])LAB.indices[count++]=i;
    LAB.count=count;
    if(LAB.selected>=count+FIRST_ROW)LAB.selected=FIRST_ROW==3?2:0;
    while(LAB.tail!=__atomic_load_n(&LAB.head,__ATOMIC_ACQUIRE)){
        u8 k=LAB.queue[LAB.tail];
        LAB.tail=(LAB.tail+1)&7;
        if(LAB.page)xh_action(k);
    }
    storage_queue(now);
}
