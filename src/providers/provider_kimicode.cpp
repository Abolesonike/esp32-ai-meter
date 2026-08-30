#include "providers.h"
#include "api_client.h"
#include <ArduinoJson.h>

// Kimi Code 订阅用量：GET https://api.kimi.com/coding/v1/usages
// ⚠️ 未文档化接口（官方 CLI 自用），解析逐字段容错：任一字段缺失只影响对应显示位。
// 2026-08-29 curl 校准响应（结构摘要，数值均为字符串）：
//   usage:   {"limit":"100","used":"85","remaining":"15","resetTime":"…+1天"}
//   limits[0].window: {"duration":300,"timeUnit":"TIME_UNIT_MINUTE"}   ← 5 小时窗口
//   limits[0].detail: {"limit":"100","used":"23","remaining":"77","resetTime":"…"}
// 响应体 ~1KB，JsonDocument 给 4KB 足够。

static const char* URL = "https://api.kimi.com/coding/v1/usages";

KimiCodeData g_kimicode;

static void fail(KimiCodeData& d, int code, const char* msg) {
    d.ok = false;
    d.httpCode = code;
    strncpy(d.error, msg, sizeof(d.error) - 1);
    d.error[sizeof(d.error) - 1] = 0;
}

static void copyIsoTime(char* dst, size_t n, const char* src) {
    strncpy(dst, src ? src : "", n - 1);
    dst[n - 1] = 0;
}

bool pollKimiCode(const String& key) {
    KimiCodeData& d = g_kimicode;
    d.fetchedAtMs = millis();

    String body;
    int code = httpsGet(URL, key, body);
    if (code != 200) {
        fail(d, code, code <= 0 ? "tls/conn" : (code == 401 || code == 403 ? "auth" : "http"));
        return false;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) { fail(d, code, "json parse"); return false; }

    // usage / limits 至少要有其一，否则认为接口结构变了
    if (doc["usage"].isNull() && doc["limits"].isNull()) {
        fail(d, code, "schema changed");
        return false;
    }

    JsonObject usage = doc["usage"].as<JsonObject>();
    if (!usage.isNull()) {
        d.usageLimit  = atoi(usage["limit"]     | "-1");
        d.usageUsed   = atoi(usage["used"]      | "-1");
        d.usageRemain = atoi(usage["remaining"] | "-1");
        copyIsoTime(d.usageReset, sizeof(d.usageReset), usage["resetTime"] | "");
    }

    // limits 数组里找 300 分钟（5h）窗口；找不到就取第 0 项兜底
    JsonArray limits = doc["limits"].as<JsonArray>();
    if (!limits.isNull() && limits.size() > 0) {
        JsonObject picked;
        for (JsonObject w : limits) {
            int dur = w["window"]["duration"] | -1;
            if (dur == 300) { picked = w; break; }
        }
        if (picked.isNull()) picked = limits[0].as<JsonObject>();
        JsonObject det = picked["detail"].as<JsonObject>();
        if (!det.isNull()) {
            d.win5hLimit  = atoi(det["limit"]     | "-1");
            d.win5hUsed   = atoi(det["used"]      | "-1");
            d.win5hRemain = atoi(det["remaining"] | "-1");
            copyIsoTime(d.win5hReset, sizeof(d.win5hReset), det["resetTime"] | "");
        }
    }

    d.ok = true;
    d.error[0] = 0;
    return true;
}
