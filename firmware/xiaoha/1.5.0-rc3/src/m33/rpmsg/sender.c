/* 限独立 QEMU。旧实验板使用临时地址，候选镜像使用客体动态分配。 */
#include "service.h"
typedef void (*Callback)(Word,Word,const uint8_t *,Word);
typedef struct {void *next; Callback receive;} Listener;
typedef struct {Word sequence, at; XhReading reading;} Sample;
typedef struct {
    volatile Word command;
    Word attached, reports, recognized, registered, thread, binds, closed, sent, acked;
    Word txBusy, coalesced, blocked, offline, badAck, stale, overflow, scan, failed, ticks;
    Word lastTx, lastAck, epoch, online, in, out, outstanding, lastAge, lastSoc, expireAck;
    volatile Word simulateBusy;
    Endpoint ep;
    Listener listener;
    Word lock[12];
    Sample queue[16];
#ifdef XH_SCAN_DIAG
    Word query, ticket, lastSearch, result, lastReportAt, waitingSince;
#endif
} Sender;
#ifdef XH_CANDIDATE
#include "../candidate/context.h"
#else
#define TX (*(Sender *)0x0bf02000)
#endif
#define REGISTER ((void (*)(const Listener *))0x0c130af1)
#define CREATE_TASK ((int (*)(const char *,int,int,int (*)(int,char **),void *))0x0c0fa5bd)
#define INIT ((int (*)(void *))0x0c23c9d9)
#define LOCK ((int (*)(void *))0x0c23ce09)
#define UNLOCK ((int (*)(void *))0x0c23d619)
#define MS ((Word (*)(void))0x0c17a0c5)
#define SLEEP ((void (*)(Word))0x0c17a0b5)
#if !defined(XH_CANDIDATE) || defined(XH_SCAN_DIAG)
#define OWNER ((int (*)(void))0x0c157af9)
#define STOP ((void (*)(Word))0x0c157cb9)
#define START ((void (*)(Word,Word,Word,Word))0x0c157b91)
#define UPDATE ((void (*)(Word,Word,Word,Word))0x0c157c21)
#endif
static void observe(Word kind,Word ch,const uint8_t *p,Word n){
    (void)ch;
    if(kind!=4 || n<2 || p[0]!=0xda)return;
#ifdef XH_CANDIDATE
    Sender *ctx=lookup_sender();
    if(!ctx)return;
#endif
    TX.reports++;
#ifdef XH_SCAN_DIAG
    release(&TX.lastReportAt,MS());
#endif
    XhReading r;
    if(!xh_report(p,n,&r))return;
    Word seq=++TX.recognized;
    Word i=TX.in;
    if(i-acquire(&TX.out)>=16){TX.overflow++;return;}
    Sample *s=&TX.queue[i&15];
    s->sequence=seq;
    s->at=MS();
    for(unsigned j=0;j<sizeof(r);j++)((uint8_t *)&s->reading)[j]=((uint8_t *)&r)[j];
    release(&TX.in,i+1);
}
static bool match(void *dev,void *arg,const char *name,Word dst){
    (void)dev;(void)arg;(void)dst;
    for(unsigned i=0;i<sizeof(SERVICE);i++)if(name[i]!=SERVICE[i])return false;
    return true;
}
static int got_ack(Endpoint *ep,const void *data,Word n,Word src,void *arg){
    (void)arg;
#ifdef XH_CANDIDATE
    Sender *ctx=from_endpoint(ep);
#endif
    const Receipt *r=data;
#ifdef XH_SCAN_DIAG
    if(n==sizeof(*r) && ep==&TX.ep && src==ep->dst && r->tag==QUERY_TAG){
        // 普通查询不能覆盖排队中的人工重搜。回调只投递，不在通信线程调用扫描管理器。
        if(!r->epoch && r->sequence && TX.online &&
           (r->sequence!=1 || !acquire(&TX.query)))release(&TX.query,r->sequence);
        return 0;
    }
#endif
    if(n!=sizeof(*r)||ep!=&TX.ep||src!=ep->dst||r->tag!=ACK_TAG||
       r->epoch!=TX.epoch||r->sequence!=acquire(&TX.outstanding)){TX.badAck++;return 0;}
    TX.lastAck=r->sequence;
    TX.acked++;
    release(&TX.outstanding,0);
    return 0;
}
static void disconnected(Endpoint *ep){
#ifdef XH_CANDIDATE
    Sender *ctx=from_endpoint(ep);
#endif
    LOCK(TX.lock);
    if(ep==&TX.ep && TX.online){
        TX.online=0;
        DESTROY_EPT(ep);
        release(&TX.outstanding,0);
        TX.closed++;
#ifdef XH_SCAN_DIAG
        release(&TX.query,0);
        TX.ticket=TX.result=TX.waitingSince=0;
#endif
    }
    UNLOCK(TX.lock);
}
static void connected(void *dev,void *arg,const char *name,Word dst){
#ifdef XH_CANDIDATE
    Sender *ctx=from_endpoint(arg);
#endif
    (void)arg;
    LOCK(TX.lock);
    if(TX.online || CREATE_EPT(&TX.ep,dev,name,ANY,dst,got_ack,disconnected))TX.failed++;
    else{
        TX.binds++;
        TX.epoch++;
        TX.online=1;
    }
    UNLOCK(TX.lock);
}
#ifndef XH_CANDIDATE
// 由测试板按时触发原车管理器的更新、停止重启、临时切换扫描方再恢复。
static void scan_event(void){
    Word cmd=TX.command;
    if(!cmd||cmd==TX.scan)return;
    TX.scan=cmd;
    int owner=OWNER();
    if(cmd==1 && owner==0)UPDATE(0,640,320,1);
    else if(cmd==2 && owner==0)STOP(0);
    else if(cmd==3 && owner==-1)START(0,640,320,1);
    else if(cmd==4 && owner==0)START(1,480,48,1);
    else if(cmd==5 && owner==1)STOP(1);
    else TX.failed++;
}
#endif
#ifdef XH_SCAN_DIAG
static Word scan_mode(void){
    int owner=OWNER();
    if(owner==-1)return SCAN_IDLE;
    const volatile uint16_t *cache=(const volatile uint16_t *)0x340275f6;
    if(owner!=0 || (cache[0]&255)!=1 || (cache[0]>>8)>1 || cache[2]!=640 || cache[3]!=320)return SCAN_OTHER;
    return (cache[0]>>8)==1 ? SCAN_ACTIVE : SCAN_PASSIVE;
}
static void diagnostics(Sender *ctx,Word now){
    Word pending=acquire(&TX.query);
    if(!pending)return;
    // 原生重配会短暂停扫。优先等待刚收到的一组广播结束，再利用报文间隙提交。
    // 不堵塞消息队列。完全无报文或持续拥挤时，最多等待 1.2 秒，之后仍复核扫描权。
    if(pending!=1 && pending!=TX.ticket && scan_mode()>=SCAN_PASSIVE){
        if(!TX.waitingSince)TX.waitingSince=now;
        Word last=acquire(&TX.lastReportAt), gap=now-last;
        if(now-TX.waitingSince<1200 && (!last || gap<60 || gap>300))return;
    }
    TX.waitingSince=0;
    Word req=__atomic_exchange_n(&TX.query,0,__ATOMIC_ACQ_REL);
    if(!req || !TX.online)return;
    if(req!=1 && req!=TX.ticket){
        TX.ticket=req;
        if(TX.lastSearch && now-TX.lastSearch<5000)TX.result=SEARCH_COOLDOWN;
        else if(scan_mode()<SCAN_PASSIVE)TX.result=SEARCH_BUSY;
        else{
            // 仅调用原胎压服务的更新接口。短暂停扫和重新开启均由原管理器完成。
            TX.lastSearch=now;
            // 原启扫函数把第四个参数存入当前扫描方的配置。更新时原值传回，避免改变胎压策略。
            UPDATE(0,640,320,*(const volatile uint8_t *)0x340275f8);
            TX.result=SEARCH_REQUESTED;
        }
    }
    ScanStatus reply={STATUS_TAG,TX.ticket,TX.reports,TX.recognized,TX.acked,scan_mode(),TX.result};
    LOCK(TX.lock);
    if(TX.online)send_now(&TX.ep,&reply,sizeof(reply));
    UNLOCK(TX.lock);
}
#endif
static int worker(int argc,char **argv){
    (void)argc;(void)argv;
#ifdef XH_CANDIDATE
    Sender *ctx=lookup_sender();
    if(!ctx)return -1;
#endif
    // 已知样本设备不超过两枚。待发区按编号合并，遇到无空位时不挤掉已有设备。
    Sample slots[4];
    for(unsigned i=0;i<4;i++)slots[i].sequence=0;
    Word lastSend=0;
    for(;;){
        SLEEP(40);
        TX.ticks++;
#ifdef XH_SCAN_DIAG
        diagnostics(ctx,MS());
#endif
#ifndef XH_CANDIDATE
        scan_event();
#endif
        Word end=acquire(&TX.in);
        for(Word pos=TX.out;pos!=end;pos++){
            Sample *s=&TX.queue[pos&15];
            Sample *to=NULL;
            for(unsigned i=0;i<4;i++){
                Sample *row=&slots[i];
                if(!row->sequence){if(!to)to=row;continue;}
                unsigned j=0;
                while(j<10 && row->reading.number[j]==s->reading.number[j])j++;
                if(j==10){TX.coalesced++;to=row;break;}
            }
            if(to)for(unsigned i=0;i<sizeof(*s);i++)((uint8_t *)to)[i]=((uint8_t *)s)[i];
            else TX.overflow++;
            release(&TX.out,pos+1);
        }
        Word now=MS();
        if(acquire(&TX.outstanding)){
            if(now-lastSend<=9000){TX.blocked++;continue;}
            TX.expireAck++;release(&TX.outstanding,0);
        }
        // 每个编号只留最新值，再按全局序号递增投递，避免第二块电池抢先导致合法样本被判旧。
        Sample *s=NULL;
        for(unsigned j=0;j<4;j++)
            if(slots[j].sequence && (!s || (int32_t)(slots[j].sequence-s->sequence)<0))s=&slots[j];
        if(s){
            Word age=now-s->at;
            if(age>=XH_FRESH_MS){TX.stale++;s->sequence=0;continue;}
            LOCK(TX.lock);
            if(!TX.online){TX.offline++;UNLOCK(TX.lock);continue;}
            Message m;
            m.tag=DATA_TAG;m.epoch=TX.epoch;m.sequence=s->sequence;m.age=age;
            for(unsigned k=0;k<sizeof(m.value);k++)((uint8_t *)&m.value)[k]=((uint8_t *)&s->reading)[k];
            m.reserved[0]=m.reserved[1]=m.reserved[2]=0;
            release(&TX.outstanding,s->sequence);
#ifdef XH_CANDIDATE
            int result=send_now(&TX.ep,&m,sizeof(m));
#else
            // 仅针对小哈端点模拟非阻塞发送暂时无缓冲区。绝不耗尽 NBBUS 也要用的共享池。
            int result=TX.simulateBusy ? -2002 : send_now(&TX.ep,&m,sizeof(m));
#endif
            if(result==(int)sizeof(m)){
                TX.lastTx=m.sequence;TX.lastAge=age;TX.lastSoc=m.value.soc;
                TX.sent++;lastSend=now;s->sequence=0;
            }else{release(&TX.outstanding,0);TX.txBusy++;}
            UNLOCK(TX.lock);
        }
    }
}
void attach(Listener *stock){
    REGISTER(stock);
#ifdef XH_CANDIDATE
    Sender *ctx=lookup_sender();
    if(ctx){TX.attached++;return;}
    ctx=((void *(*)(Word))0x0c10bc25)(sizeof(*ctx));
    if(!ctx)return;
    TX.attached=1;
#else
    if(TX.attached++)return;
#endif
    INIT(TX.lock);
#ifdef XH_CANDIDATE
    TX.listener.receive=observe;
    REGISTER(&TX.listener);
#endif
    if(SUBSCRIBE(&TX.ep,NULL,NULL,match,connected)<0){TX.failed++;return;}
    TX.registered++;
    TX.thread=CREATE_TASK("xh-lab",88,3072,worker,NULL);
    if((int)TX.thread<0){TX.failed++;return;}
#ifndef XH_CANDIDATE
    TX.listener.receive=observe;
    REGISTER(&TX.listener);
#endif
}
