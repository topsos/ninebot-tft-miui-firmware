#include "xiaoha.h"

static bool digit(uint8_t c) { return c >= '0' && c <= '9'; }

bool xh_name(const uint8_t *p, size_t n, XhReading *out) {
    if (!p || !out || n < 16 || n > 19 || p[0] != 'H' || p[1] != 'B') return false;
    size_t start = p[2] == 'B' ? 3u : 2u;
    size_t suffix = start + 10;
    if (n < suffix + 4 || n > suffix + 6 ||
        p[suffix] != 'S' || p[suffix + 1] != 'O' || p[suffix + 2] != 'C') return false;
    for (unsigned i = 0; i < 10; ++i) {
        if (!digit(p[start + i])) return false;
    }
    unsigned soc = 0;
    for (size_t i = suffix + 3; i < n; ++i) {
        if (!digit(p[i])) return false;
        soc = soc * 10 + (p[i] - '0');
    }
    if (soc > 100) return false;
    for (unsigned i = 0; i < 10; ++i) out->number[i] = (char)p[start + i];
    out->number[10] = 0;
    out->soc = (uint8_t)soc;
    out->hbb = start == 3;
    return true;
}

bool xh_ad(const uint8_t *p, size_t n, XhReading *out) {
    if (!p || !out) return false;
    const uint8_t *name = NULL;
    size_t name_len = 0;
    for (size_t i = 0; i < n;) {
        size_t len = p[i++];
        if (!len) {
            while (i < n) if (p[i++] != 0) return false;
            break;
        }
        if (len > n - i) return false;
        /* 0x08 短名称可能截掉 SOC 末位。只从当前包的完整名称取值。 */
        if (p[i] == 0x09) {
            if (name) return false;
            name = p + i + 1;
            name_len = len - 1;
        }
        i += len;
    }
    return name && xh_name(name, name_len, out);
}

bool xh_report(const uint8_t *p, size_t n, XhReading *out) {
    if (!p || n < 12 || p[0] != 0xda || n != (size_t)p[1] + 2 ||
        p[3] > 1 || n != (size_t)p[11] + 12) return false;
    return xh_ad(p + 12, n - 12, out);
}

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
