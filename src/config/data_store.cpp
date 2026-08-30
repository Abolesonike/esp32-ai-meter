#include "data_store.h"
#include "../providers/providers.h"
#include <Preferences.h>
#include <time.h>

// 数据缓存：NVS 命名空间 "cache"。三家数据各自一小批 key（≤15 字符）。
// BalanceData → ds_* / ki_*；KimiCodeData → kc_*。

static Preferences cache;

// 恢复时把墙钟时间换算成 millis() 基准的 fetchedAtMs，让"更新于 xx 前"仍然准确
static unsigned long fetchedAtFromEpoch(uint32_t epoch) {
    time_t now = time(nullptr);
    if (epoch == 0 || now < 1750000000) return millis();      // 无时间戳/NTP 未同步
    long diff = now - (long)epoch;
    if (diff < 0) diff = 0;
    if (diff > 2592000L) diff = 2592000L;                     // 钳制 30 天
    unsigned long ms = (unsigned long)diff * 1000;
    return millis() > ms ? millis() - ms : 0;
}

static void saveBalance(const char* p, const BalanceData& d, time_t epoch) {
    String ok   = String(p) + "_ok",
           code = String(p) + "_code",
           err  = String(p) + "_err",
           bal  = String(p) + "_bal",
           ts   = String(p) + "_ts";
    cache.putUChar (ok.c_str(),   d.ok ? 1 : 0);
    cache.putInt   (code.c_str(), d.httpCode);
    cache.putBytes (err.c_str(),  d.error, sizeof(d.error));
    cache.putFloat (bal.c_str(),  d.balanceCny);
    cache.putUInt  (ts.c_str(),   (uint32_t)epoch);
}

static void loadBalance(const char* p, BalanceData& d) {
    String okKey = String(p) + "_ok";
    if (!cache.isKey(okKey.c_str())) return;                  // 从未存过
    String code = String(p) + "_code",
           err  = String(p) + "_err",
           bal  = String(p) + "_bal",
           ts   = String(p) + "_ts";
    d.ok          = cache.getUChar(okKey.c_str(), 0);
    d.httpCode    = cache.getInt  (code.c_str(), 0);
    cache.getBytes(err.c_str(), d.error, sizeof(d.error));
    d.balanceCny  = cache.getFloat(bal.c_str(), 0);
    d.fetchedAtMs = fetchedAtFromEpoch(cache.getUInt(ts.c_str(), 0));
    d.error[sizeof(d.error) - 1] = 0;
}

void dataCacheLoad() {
    if (!cache.begin("cache", true)) return;                  // 命名空间不存在 = 首次
    loadBalance("ds", g_deepseek);
    loadBalance("ki", g_kimi);

    KimiCodeData& d = g_kimicode;
    if (cache.isKey("kc_ok")) {
        d.ok          = cache.getUChar("kc_ok", 0);
        d.httpCode    = cache.getInt  ("kc_code", 0);
        cache.getBytes("kc_err", d.error, sizeof(d.error));
        d.usageLimit  = cache.getInt  ("kc_ul", -1);
        d.usageUsed   = cache.getInt  ("kc_uu", -1);
        d.usageRemain = cache.getInt  ("kc_ur", -1);
        cache.getBytes("kc_urs", d.usageReset, sizeof(d.usageReset));
        d.win5hLimit  = cache.getInt  ("kc_wl", -1);
        d.win5hUsed   = cache.getInt  ("kc_wu", -1);
        d.win5hRemain = cache.getInt  ("kc_wr", -1);
        cache.getBytes("kc_wrs", d.win5hReset, sizeof(d.win5hReset));
        d.fetchedAtMs = fetchedAtFromEpoch(cache.getUInt("kc_ts", 0));
        d.error[sizeof(d.error) - 1] = 0;
        d.usageReset[sizeof(d.usageReset) - 1] = 0;
        d.win5hReset[sizeof(d.win5hReset) - 1] = 0;
    }
    cache.end();

    if (g_deepseek.fetchedAtMs || g_kimi.fetchedAtMs || g_kimicode.fetchedAtMs)
        Serial.println("[cache] restored last data");
}

void dataCacheSave() {
    if (!cache.begin("cache", false)) return;
    time_t now = time(nullptr);
    saveBalance("ds", g_deepseek, now);
    saveBalance("ki", g_kimi, now);

    const KimiCodeData& d = g_kimicode;
    cache.putUChar("kc_ok",  d.ok ? 1 : 0);
    cache.putInt  ("kc_code", d.httpCode);
    cache.putBytes("kc_err", d.error, sizeof(d.error));
    cache.putInt  ("kc_ul",  d.usageLimit);
    cache.putInt  ("kc_uu",  d.usageUsed);
    cache.putInt  ("kc_ur",  d.usageRemain);
    cache.putBytes("kc_urs", d.usageReset, sizeof(d.usageReset));
    cache.putInt  ("kc_wl",  d.win5hLimit);
    cache.putInt  ("kc_wu",  d.win5hUsed);
    cache.putInt  ("kc_wr",  d.win5hRemain);
    cache.putBytes("kc_wrs", d.win5hReset, sizeof(d.win5hReset));
    cache.putUInt ("kc_ts",  (uint32_t)now);
    cache.end();
}
