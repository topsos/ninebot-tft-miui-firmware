#ifndef DASH_XIAOHA_H
#define DASH_XIAOHA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { XH_FRESH_MS = 30000 };

/* 只解析调用者已有的扫描数据，不启动扫描，不持有蓝牙地址。 */
typedef struct {
    char number[11];
    uint8_t soc;
    bool hbb;
} XhReading;

typedef struct {
    char target[11];
    bool fresh;
    uint8_t soc;
    uint32_t observed_ms;
} XhMonitor;

bool xh_name(const uint8_t *name, size_t size, XhReading *out);
bool xh_ad(const uint8_t *fields, size_t size, XhReading *out);
/* 仅对应所附示例的 0xDA 报告布局，不预设其他固件也提供相同格式。 */
bool xh_report(const uint8_t *data, size_t size, XhReading *out);

/* 编号按十个 ASCII 数字精确匹配。传空指针或无效编号会取消选择。 */
static bool xh_select(XhMonitor *monitor, const char *number);
/* 两个时间戳必须使用同一个毫秒单调时钟。 */
static bool xh_accept(XhMonitor *monitor, const XhReading *reading, uint32_t observed_ms, uint32_t now_ms);
/* 无新鲜数据时返回 false，仪表保留已绑定的读数，不能当成 0%。 */
static bool xh_current(XhMonitor *monitor, uint32_t now_ms, uint8_t *soc);

#endif
