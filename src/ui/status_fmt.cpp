#include "status_fmt.h"
#include <time.h>

String nowStr() {
    time_t t = time(nullptr);
    if (t < 1750000000) return "--:--";          // 2025 年之后才认为 NTP 已同步
    struct tm* lt = localtime(&t);
    char buf[6];
    snprintf(buf, sizeof(buf), "%02d:%02d", lt->tm_hour, lt->tm_min);
    return buf;
}

String ageStr(unsigned long fetchedAtMs) {
    unsigned long age = (millis() - fetchedAtMs) / 1000;
    if (age < 90) return String(age) + "s";
    return String(age / 60) + "m";
}

// ISO8601 UTC 字符串 → epoch（重置时间带 Z 后缀即 UTC；用纯算术换算，
// 不依赖 mktime 的本地时区/夏令时，避免 newlib 无 tm_gmtoff 的问题）
// days_from_civil 算法 (Howard Hinnant)
static long daysFromCivil(long y, unsigned m, unsigned d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

static time_t isoUtcToEpoch(const char* iso) {
    if (!iso || iso[0] == 0) return 0;
    int y, mo, d, h, mi, s;
    if (sscanf(iso, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
    return (time_t)daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
}

// 重置倒计时（HUD 风格）："1D 6H" / "3H 43M" / "5M 20S"；NTP 未同步或解析失败 → "--"
String resetStr(const char* iso) {
    time_t now = time(nullptr);
    if (now < 1750000000) return "--";
    time_t e = isoUtcToEpoch(iso);
    if (e == 0) return "--";
    long diff = (long)(e - now);
    if (diff <= 0) return "RESET";
    long d = diff / 86400, h = diff % 86400 / 3600, m = diff % 3600 / 60;
    if (d > 0) return String(d) + "D " + String(h) + "H";
    if (h > 0) return String(h) + "H " + String(m) + "M";
    return String(m) + "M " + String(diff % 60) + "S";
}
