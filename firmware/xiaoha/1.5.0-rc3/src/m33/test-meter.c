#include "meter.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool input(XhMeter *m, const char *name, uint32_t seen, uint32_t now) {
    size_t n = strlen(name);
    uint8_t data[31] = { (uint8_t)(n+1), 9 };
    assert(n <= 29);
    memcpy(data+2, name, n);
    return xh_receive(m, data, n+2, seen, now);
}
int main(void) {
    XhMeter m={0};
    const char *a="0012345678", *b="0012345679";
    assert(!input(&m,"HBB0012345678SOC101",100,101));
    assert(!input(&m,"HBB0012345678SOC83",200,199));
    assert(!input(&m,"HBB0012345678SOC83",0,30000));
    assert(input(&m,"HBB0012345678SOC083",100,101));
    assert(input(&m,"HB0012345678SOC82",102,102));
    assert(!m.rows[1].reading.number[0] && !m.saved.number[0]);
    assert(input(&m,"HB0012345679SOC99",103,103));
    assert(xh_bind(&m,a,104) && xh_km(&m)==-1 && m.saved.soc==82);
    assert(!xh_set_full(&m,0) && !xh_set_full(&m,301) && xh_set_full(&m,90));
    assert(xh_km(&m)==74 && !input(&m,"HB0012345678SOC85",101,105));
    assert(input(&m,"HB0012345679SOC100",105,105) && m.saved.soc==82);
    assert(xh_live(&m,30101) && !xh_live(&m,30102) && xh_km(&m)==74);
    assert(!xh_bind(&m,b,30105) && xh_same(m.saved.number,a));
    XhSaved copy=m.saved;
    assert(xh_restore(&m,&copy) && !xh_live(&m,5) && m.saved.soc==82 && xh_km(&m)==74);
    assert(input(&m,"HB0012345678SOC0",12,13) && xh_km(&m)==0 && xh_live(&m,13));
    assert(input(&m,"HB0012345679SOC5",20,20) && xh_bind(&m,b,21) && xh_km(&m)==5);
    assert(input(&m,"HB0012345678SOC77",22,22) && m.saved.soc==5);
    assert(xh_restore(&m,&copy));
    for (int i=0;i<XH_SLOTS;++i) {
        char packet[32];
        snprintf(packet,sizeof(packet),"HB%010dSOC97",i);
        assert(input(&m,packet,100,100));
    }
    assert(input(&m,"HBB0012345678SOC100",120,120) && xh_km(&m)==90);
    assert(!xh_live(&m,30120) && m.saved.soc==100);
    assert(input(&m,"HB0012345678SOC4",UINT32_MAX-12,20) && xh_live(&m,20));
    assert(!xh_live(&m,30000) && m.saved.soc==4);
    xh_unbind(&m);
    assert(!m.saved.number[0] && m.saved.full_km==90 && xh_km(&m)==-1);
    copy.soc=200;
    assert(!xh_restore(&m,&copy) && !m.saved.number[0]);
    puts("小哈绑定、换电、过期、重启、时间回绕和续航测试通过");
}
