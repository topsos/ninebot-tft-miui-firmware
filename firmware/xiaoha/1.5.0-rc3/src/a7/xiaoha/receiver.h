/* 只接收独立服务的消息，原表的车况指针及胎压回调均不写入。 */
#include "service.h"
typedef struct {
    volatile Word command;
    Word running, opened, closed, incoming, used, acked, bad, failed, pending;
    Word last, epoch, seen;
#ifdef XH_LINK_RETRY
    Word unanswered;
#else
    Word held;
#endif
    Word resets, retry, lastSoc;
    Endpoint ep;
    Message packet;
#ifdef XH_LINK_RETRY
    // 独立仿真。只记录小哈通道的重连节流和一次人工重搜，不写入持久化文件。
    Word attemptAt, attempts, requested, sentAt, repaired;
#endif
} ReceiverState;
#define RX (*(ReceiverState *)0x34589660)
_Static_assert(sizeof(XhLab)<=0x160 && sizeof(ReceiverState)<=0xc0,"仿真接收端越界");
#ifdef XH_SCAN_DIAG
// 设置记录占前 64 字节。诊断数据仅在运行中有效，单生产者邮箱交接完整快照。
typedef struct {ScanStatus incoming, current; Word pending, at;} ScanView;
#define SCAN (*(ScanView *)0x34589760)
_Static_assert(sizeof(ScanView)==64,"扫描邮箱越界");
static void scan_request(Word ticket){
    LAB.pollAt=LAB.now;
#ifdef XH_LINK_RETRY
    if(ticket!=1){
        RX.requested=ticket;
        RX.sentAt=RX.repaired=0;
        return;
    }
    if(RX.requested || RX.ep.dst==ANY)return;
    RX.unanswered++;
#endif
    if(RX.opened!=RX.closed){
        Receipt request={QUERY_TAG,0,ticket};
        send_now(&RX.ep,&request,sizeof(request));
    }
}
#endif
static int receive_soc(Endpoint *ep,const void *bytes,Word len,Word src,void *arg){
    (void)arg;
    const Message *pkt=bytes;
#ifdef XH_SCAN_DIAG
    if(len==sizeof(ScanStatus) && ep==&RX.ep && src==ep->dst && pkt->tag==STATUS_TAG){
        if(!acquire(&SCAN.pending)){
            for(unsigned i=0;i<sizeof(ScanStatus)/4;i++)
                ((Word*)&SCAN.incoming)[i]=((const Word*)bytes)[i];
            release(&SCAN.pending,1);
        }
        return 0;
    }
#endif
    if(ep!=&RX.ep || len!=sizeof(Message) || src!=ep->dst ||
       pkt->tag!=DATA_TAG || !pkt->sequence || !pkt->epoch || pkt->age>=XH_FRESH_MS ||
       pkt->value.soc>100 || acquire(&RX.pending)){
        RX.bad++;
        return 0;
    }
    // 仅由 A7 接收回调生产，界面线程消费。跨核数据必须来自原生消息描述符。
    const Word *p=bytes;
    for(unsigned i=0;i<sizeof(Message)/4;i++) ((Word *)&RX.packet)[i]=p[i];
    RX.seen=LAB.now;
    RX.incoming++;
    release(&RX.pending,1);
    return 0;
}
static void appeared(void *dev,void *arg){
    const char *name=((const char *(*)(void *))0x341079ed)(dev);
    if(name[0]!='a'||name[1]!='p'||name[2])return;
    if(CREATE_EPT(arg,dev,SERVICE,ANY,ANY,receive_soc,NULL))RX.failed++;
    else RX.opened++;
}
static void disappeared(void *dev,void *arg){
#ifdef XH_LINK_RETRY
    if(RX.opened==RX.closed)return;
#endif
    if(RX.ep.device==dev){
        DESTROY_EPT(arg);
        RX.closed++;
    }
}
#ifdef XH_LINK_RETRY
// 只有绘制线程负责重新订阅。只注销自己的服务，不复位蓝牙或改动原车总线。
static void link_tick(Word now){
    Word age=now-LAB.requestAt;
    if(RX.requested && (age>=4500 || SCAN.current.ticket==RX.requested))RX.requested=0;
    int ready=RX.opened!=RX.closed && RX.ep.dst!=ANY;
    int recent=(SCAN.at && now-SCAN.at<3200) || (RX.used && now-RX.seen<3200);
    if(recent)RX.attempts=0;
    // 端点没有建好时最多自动补试两次。地址仍在但没有回复时，只接受一次人工修复。
    // 两次普通查询没有得到回应时先修复，避免旧通道已触发重搜、新通道再次提交。
    int manual=RX.requested && !RX.repaired && !recent && (!ready || RX.unanswered>=2 || age>=1500);
    if(acquire(&RX.pending)!=1 && (manual || (!ready && RX.attempts<3 && now-RX.attemptAt>=4000))){
        RX.attemptAt=now;
        if(manual)RX.repaired=1;
        if(UNSUBSCRIBE(&RX.ep,appeared,disappeared,NULL,NULL)<0)return;
        // 注销后不能向新端点补发上一个会话的回执。
        release(&RX.pending,0);
        SCAN.at=0;
        RX.running=0;
        RX.sentAt=0;
        RX.resets++;
        return;
    }
    if(ready && RX.requested && !RX.sentAt && now-LAB.pollAt>=100){
        LAB.pollAt=now;
        Receipt req={QUERY_TAG,0,RX.requested};
        if(send_now(&RX.ep,&req,sizeof(req))==(int)sizeof(req))RX.sentAt=now;
    }
}
#endif
static void receive_tick(Word now){
#ifdef XH_SCAN_DIAG
    if(acquire(&SCAN.pending)){
        for(unsigned i=0;i<sizeof(ScanStatus)/4;i++)
            ((Word*)&SCAN.current)[i]=((Word*)&SCAN.incoming)[i];
        SCAN.at=now;
#ifdef XH_LINK_RETRY
        RX.unanswered=0;
#endif
        release(&SCAN.pending,0);
    }
#endif
#ifndef XH_CANDIDATE
    Word command=RX.command;
#ifdef XH_TEST_RESET
    _Static_assert(sizeof(ReceiverState)<=0xb0,"测试设置区越界");
    if(command==3){
        if(!xh_restore(&XH,(const XhSaved *)0x34589710))RX.failed++;
        RX.command=0;
        return;
    }
#endif
    if(command==1){
        if(RX.running){
            UNSUBSCRIBE(&RX.ep,appeared,disappeared,NULL,NULL);
            RX.running=0;
            release(&RX.pending,0);
            XhSaved keep;
            copy_number(keep.number,XH.saved.number);
            keep.soc=XH.saved.soc;
            keep.full_km=XH.saved.full_km;
            xh_restore(&XH,&keep);
            RX.resets++;
        }
        return;
    }
#endif
    if(!RX.running){
#ifdef XH_LINK_RETRY
        // 订阅本身返回错误也必须节流。耗尽初始次数后保留人工请求的重试窗口。
        if(RX.attempts>=3 && (!RX.requested || now-LAB.requestAt>=4000))return;
        if(RX.attempts && now-RX.attemptAt<500)return;
        RX.attemptAt=now;
        RX.attempts++;
#endif
        if(SUBSCRIBE(&RX.ep,appeared,disappeared,NULL,NULL)<0)RX.failed++;
        else RX.running=1;
        return;
    }
#ifdef XH_LINK_RETRY
    link_tick(now);
#endif
    Word state=acquire(&RX.pending);
    if(!state)return;
    Message *m=&RX.packet;
    if(state==1){
        if(RX.epoch==m->epoch && (int32_t)(m->sequence-RX.last)<=0)RX.bad++;
        else{
            RX.last=m->sequence;
            RX.epoch=m->epoch;
            RX.lastSoc=m->value.soc;
            if(xh_ingest(&XH,&m->value,RX.seen-m->age,now))RX.used++;
            else RX.bad++;
        }
        release(&RX.pending,2);
    }
#ifndef XH_CANDIDATE
    // 仿真事件只延迟此服务的消费确认，不阻塞调度器或原生消息接收线程。
    if(command==2){RX.held++;return;}
#endif
    Receipt ack={ACK_TAG,m->epoch,m->sequence};
    release(&RX.pending,0);
    if(send_now(&RX.ep,&ack,sizeof(ack))==(int)sizeof(ack))RX.acked++;
    else{RX.retry++;release(&RX.pending,2);}
}
