/* 仿真候选的独立 A7 记录。所有文件操作都在原有设置工作线程执行。 */
#define STORE (*(Store *)0x34589720)
#define FILE_TAG 0x31534858u
#define RECORD "/data/mios/xh.bin"
#define STAGING "/data/mios/xh.tmp"
#define read_record ((int(*)(const char *,void *,u32,u32,void *))0x34568be9)
#define write_record ((int(*)(const char *,const void *,u32))0x34568895)
#define rename_record ((int(*)(const char *,const char *))0x34245015)
#define checksum ((u32(*)(const void *,u32))0x34567e79)
typedef struct {
    u32 tag;
    XhSaved saved;
    u16 padding;
    u32 crc;
} Record;
typedef struct {
    u32 phase, loads, writes, errors, read_status, attempts, backoff;
    u32 lastSocWrite, changed, nextSoc;
    Record disk;
} Store;
_Static_assert(sizeof(Record)==24 && sizeof(Store)<=128 && offsetof(Store,disk)==40,"保存区越界");
#ifdef XH_SCAN_DIAG
_Static_assert(sizeof(Store)<=64,"不能与扫描邮箱重叠");
#endif
enum { ST_BOOT, ST_RESTORE, ST_FREE, ST_WRITE };
static void saved_copy(XhSaved *to,const XhSaved *from){
    copy_number(to->number,from->number);
    to->soc=from->soc;
    to->full_km=from->full_km;
}
static int matches(const XhSaved *a,const XhSaved *b){
    return a->full_km==b->full_km && xh_same(a->number,b->number);
}
static int readback(const char *path,Record *want){
    Record check;
    return !read_record(path,&check,sizeof(check),FILE_TAG,NULL) &&
           matches(&check.saved,&want->saved) && check.saved.soc==want->saved.soc &&
           check.crc==want->crc;
}
/* 和原来一样先执行已有工作。工作线程和绘制线程用单槽交接，持有期间不改对方的数据。 */
void storage_task(void){
    ((void(*)(void))0x34569069)();
    u32 phase=acquire(&STORE.phase);
    if(phase!=ST_BOOT && phase!=ST_WRITE)return;
    if(STORE.backoff){STORE.backoff--;return;}
    if(!*(volatile u8*)0x34587896)return;
    Record *r=&STORE.disk;
    if(phase==ST_BOOT){
        int rc=read_record(RECORD,r,sizeof(*r),FILE_TAG,NULL);
        STORE.read_status=rc;
        if(rc==4){
            STORE.errors++;
            STORE.backoff=80;
            return;
        }
        if(rc){
            if(rc!=1)STORE.errors++;
            for(unsigned i=0;i<sizeof(*r);++i)((u8*)r)[i]=0;
        }else STORE.loads++;
        release(&STORE.phase,ST_RESTORE);
        return;
    }
    STORE.attempts++;
    r->tag=FILE_TAG;
    r->padding=0;
    r->crc=checksum(r,offsetof(Record,crc));
    /* 正式文件只在临时记录写入并从文件系统读回校验通过后替换。解绑也保存空编号。 */
    if(write_record(STAGING,r,sizeof(*r))==1 && readback(STAGING,r) &&
       !rename_record(STAGING,RECORD) && readback(RECORD,r)){
        STORE.writes++;
        release(&STORE.phase,ST_FREE);
    }else{
        STORE.errors++;
        STORE.backoff=80;
    }
}
static void storage_restore(void){
    if(acquire(&STORE.phase)!=ST_RESTORE)return;
    if(!xh_restore(&XH,&STORE.disk.saved)){
        STORE.errors++;
        saved_copy(&STORE.disk.saved,&XH.saved);
    }
    release(&STORE.phase,ST_FREE);
}
/* 绑定、续航、解绑立即入队。只改变电量时要求稳定 3 秒，限定两次电量写入至少间隔 10 秒。 */
static void storage_queue(u32 now){
    if(acquire(&STORE.phase)!=ST_FREE)return;
    XhSaved *v=&XH.saved,*disk=&STORE.disk.saved;
    if(STORE.nextSoc!=v->soc){
        STORE.changed=now;
        STORE.nextSoc=v->soc;
    }
    if(matches(v,disk)){
        if(v->soc==disk->soc || now-STORE.changed<3000 ||
           (STORE.lastSocWrite && now-STORE.lastSocWrite<10000))return;
        STORE.lastSocWrite=now;
    }
    saved_copy(disk,v);
    release(&STORE.phase,ST_WRITE);
}
