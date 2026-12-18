#include "meter.h"

bool xh_same(const char *a, const char *b) {
    for (unsigned i = 0; i < 11; i++) if (a[i] != b[i]) return false;
    return true;
}

static void copy_number(char *dst, const char *src) {
    for (unsigned i = 0; i < 11; i++) dst[i] = src ? src[i] : 0;
}

void xh_unbind(XhMeter *m) {
    xh_select(&m->monitor, NULL);
    copy_number(m->saved.number, NULL);
    m->saved.soc = 0;
}

bool xh_restore(XhMeter *m, const XhSaved *saved) {
    for (unsigned i = 0; i < XH_SLOTS; i++) m->rows[i].reading.number[0] = 0;
    xh_unbind(m);
    m->saved.full_km = 0;
    if (!saved || saved->soc > 100 || saved->full_km > XH_MAX_KM) return false;
    if (saved->number[0]) {
        if (!xh_select(&m->monitor, saved->number)) return false;
        copy_number(m->saved.number, saved->number);
        m->saved.soc = saved->soc;
    }
    m->saved.full_km = saved->full_km;
    return true;
}

/* 候选按编号去重，信号强弱和名称前缀变化均不改变绑定。 */
bool xh_receive(XhMeter *m, const uint8_t *ad, size_t len, uint32_t seen, uint32_t now) {
    XhReading r;
    return xh_ad(ad, len, &r) && xh_ingest(m,&r,seen,now);
}
bool xh_ingest(XhMeter *m, const XhReading *r, uint32_t seen, uint32_t now) {
    if (now - seen >= XH_FRESH_MS || r->soc>100 || r->number[10]) return false;
    for (unsigned i=0; i<10; i++) if ((unsigned)(r->number[i]-'0')>9) return false;
    XhRow *slot = NULL;
    for (unsigned i = 0; i < XH_SLOTS; i++) {
        XhRow *item = &m->rows[i];
        if (!item->reading.number[0] || now - item->seen >= XH_FRESH_MS) {
            if (!slot) slot = item;
        } else if (xh_same(item->reading.number, r->number)) {
            if (now - seen >= now - item->seen) return false;
            slot = item;
            break;
        }
    }
    /* 即使附近列表已满，也必须更新已绑定电池。 */
    bool updated = xh_accept(&m->monitor, r, seen, now);
    if (updated) m->saved.soc = r->soc;
    if (!slot) return updated;
    copy_number(slot->reading.number, r->number);
    slot->reading.soc = r->soc;
    slot->reading.hbb = r->hbb;
    slot->seen = seen;
    return true;
}

bool xh_live(XhMeter *m, uint32_t now) {
    for (unsigned i = 0; i < XH_SLOTS; i++) {
        XhRow *item = &m->rows[i];
        if (now - item->seen >= XH_FRESH_MS) item->reading.number[0] = 0;
    }
    uint8_t soc;
    return xh_current(&m->monitor, now, &soc);
}

/* 确认页冻结十位编号，不按动态列表的下标绑定。失效时保留原绑定。 */
bool xh_bind(XhMeter *m, const char *number, uint32_t now) {
    if (!number || !number[0]) return false;
    for (unsigned i = 0; i < XH_SLOTS; i++) {
        XhRow *item = &m->rows[i];
        if (now - item->seen >= XH_FRESH_MS || !xh_same(item->reading.number, number)) continue;
        if (!xh_select(&m->monitor, number)) return false;
        copy_number(m->saved.number, number);
        m->saved.soc = item->reading.soc;
        return xh_accept(&m->monitor, &item->reading, item->seen, now);
    }
    return false;
}

bool xh_set_full(XhMeter *m, unsigned km) {
    if (!km || km > XH_MAX_KM) return false;
    m->saved.full_km = (uint16_t)km;
    return true;
}

int xh_km(const XhMeter *m) {
    if (!m->saved.number[0] || !m->saved.full_km) return -1;
    return (m->saved.full_km * m->saved.soc + 50) / 100;
}
