/* 仅用于本地 QEMU 镜像。按原蓝牙栈的监听器布局找到客体自己持有的对象。 */
#define TX (*ctx)
_Static_assert(offsetof(Sender,ep)==124 && offsetof(Sender,listener)==196,"发送端观测偏移变化");
static void observe(Word kind,Word ch,const uint8_t *p,Word n);
static inline Sender *from_endpoint(Endpoint *ep){
    return (Sender *)((uint8_t *)ep - offsetof(Sender,ep));
}
static Sender *lookup_sender(void){
    const uint8_t *stack=*(const uint8_t *volatile *)0x34021ccc;
    if(!stack)return NULL;
    Listener *node=*(Listener *volatile const *)(stack+32);
    for(unsigned limit=0;node && limit<128;++limit,node=node->next)
        if(node->receive==observe)return (Sender *)((uint8_t *)node - offsetof(Sender,listener));
    return NULL;
}
