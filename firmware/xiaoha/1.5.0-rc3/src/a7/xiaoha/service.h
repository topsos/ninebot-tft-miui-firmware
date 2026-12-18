/* 仅供封闭测试板的两端使用。原系统 NBBUS 不登记任何新属性。 */
#ifndef XH_QEMU_NATIVE
#error 仅限本地仿真
#endif
#include "xiaoha.h"
typedef uint32_t Word;
typedef struct {
    char name[32];
    void *device;
    Word src, dst, opaque[7];
} Endpoint;
typedef struct {
    Word tag, epoch, sequence, age;
    XhReading value;
    uint8_t reserved[3];
} Message;
typedef struct {
    Word tag, epoch, sequence;
} Receipt;
_Static_assert(sizeof(Endpoint)==72 && sizeof(Message)==32 && sizeof(Receipt)==12,"实验端点格式错误");

#define SERVICE "dash-xh-lab"
#define DATA_TAG 0x31444858u
#define ACK_TAG 0x31414858u
#ifdef XH_SCAN_DIAG
// 沿用已配对端点。查询和重搜不复用电量的序号、待确认位或队列。
#define QUERY_TAG 0x31514858u
#define STATUS_TAG 0x31544858u
enum { SCAN_OTHER, SCAN_IDLE, SCAN_PASSIVE, SCAN_ACTIVE };
enum { SEARCH_NONE, SEARCH_REQUESTED, SEARCH_BUSY, SEARCH_COOLDOWN };
typedef struct {
    Word tag, ticket, reports, recognized, acked, mode, result;
} ScanStatus;
_Static_assert(sizeof(ScanStatus)==28,"扫描状态格式错误");
#endif
#define ANY 0xffffffffu
#define acquire(p) __atomic_load_n((p),__ATOMIC_ACQUIRE)
#define release(p,v) __atomic_store_n((p),(v),__ATOMIC_RELEASE)
typedef int (*OnPacket)(Endpoint *,const void *,Word,Word,void *);
typedef void (*OnDevice)(void *,void *);
typedef bool (*Matches)(void *,void *,const char *,Word);
typedef void (*OnBind)(void *,void *,const char *,Word);
typedef int (*Callbacks)(void *,OnDevice,OnDevice,Matches,OnBind);
typedef int (*NewEndpoint)(Endpoint *,void *,const char *,Word,Word,OnPacket,void (*)(Endpoint *));
typedef void (*RemoveEndpoint)(Endpoint *);
typedef int (*SendPacket)(Endpoint *,Word,Word,const void *,int,int);
#ifdef XH_M33
#define SUBSCRIBE ((Callbacks)0x0c0ff085)
#define CREATE_EPT ((NewEndpoint)0x0c1a2cc1)
#define DESTROY_EPT ((RemoveEndpoint)0x0c1a2dd1)
#define SEND ((SendPacket)0x0c1a2b05)
#else
#define SUBSCRIBE ((Callbacks)0x34107a09)
#define UNSUBSCRIBE ((Callbacks)0x34107b01)
#define CREATE_EPT ((NewEndpoint)0x3424df59)
#define DESTROY_EPT ((RemoveEndpoint)0x3424e065)
#define SEND ((SendPacket)0x3424ddcd)
#endif
static int send_now(Endpoint *ep,const void *p,int n){
    return SEND(ep,ep->src,ep->dst,p,n,0);
}
