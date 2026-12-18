#include "xiaoha.h"

static bool digit(uint8_t c) { return c >= '0' && c <= '9'; }

bool xh_select(XhMonitor *m, const char *number) {
    if (!m) return false;
    bool ok = number != NULL;
    for (unsigned i = 0; ok && i < 10; ++i) {
        ok = digit((uint8_t)number[i]);
    }
    ok = ok && !number[10];
    for (unsigned i = 0; i < 10; ++i) m->target[i] = ok ? number[i] : 0;
    m->target[10] = 0;
    m->fresh = false;
    m->observed_ms = 0;
    m->soc = 0;
    return ok;
}

bool xh_accept(XhMonitor *m, const XhReading *r, uint32_t stamp, uint32_t now) {
    if (!m || !r || !m->target[0] || r->soc > 100 || now - stamp >= XH_FRESH_MS) return false;
    for (unsigned i = 0; i < 11; ++i) if (m->target[i] != r->number[i]) return false;
    if (m->fresh && now - stamp >= now - m->observed_ms) return false;
    m->observed_ms = stamp;
    m->soc = r->soc;
    m->fresh = true;
    return true;
}

bool xh_current(XhMonitor *m, uint32_t now, uint8_t *soc) {
    if (!m || !soc || !m->fresh) return false;
    if (now - m->observed_ms >= XH_FRESH_MS) {
        m->fresh = false;
        return false;
    }
    *soc = m->soc;
    return true;
}
