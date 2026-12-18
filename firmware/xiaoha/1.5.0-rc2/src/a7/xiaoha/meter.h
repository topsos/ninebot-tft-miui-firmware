#ifndef DASH_XIAOHA_METER_H
#define DASH_XIAOHA_METER_H

#include "xiaoha.h"

enum { XH_SLOTS = 12, XH_MAX_KM = 300 };

/* 只保留经用户确认的编号、电量及满电续航。空编号表示使用原车读数。 */
typedef struct {
    char number[11];
    uint8_t soc;
    uint16_t full_km;
} XhSaved;

typedef struct {
    XhReading reading;
    uint32_t seen;
} XhRow;

typedef struct {
    XhSaved saved;
    XhMonitor monitor;
    XhRow rows[XH_SLOTS];
} XhMeter;

/* 在界面线程依次消费事件。重启恢复设置时不恢复候选列表、时间戳或在线标志。 */
static bool xh_restore(XhMeter *m, const XhSaved *saved);
bool xh_receive(XhMeter *m, const uint8_t *ad, size_t len, uint32_t seen, uint32_t now);
static bool xh_ingest(XhMeter *m, const XhReading *reading, uint32_t seen, uint32_t now);
static bool xh_live(XhMeter *m, uint32_t now);
static bool xh_bind(XhMeter *m, const char *number, uint32_t now);
static void xh_unbind(XhMeter *m);
static bool xh_set_full(XhMeter *m, unsigned km);
static int xh_km(const XhMeter *m);
static bool xh_same(const char *a, const char *b);

#endif
