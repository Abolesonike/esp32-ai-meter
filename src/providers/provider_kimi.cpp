#include "providers.h"
#include "api_client.h"
#include <ArduinoJson.h>

// Kimi 开放平台余额：GET https://api.moonshot.cn/v1/users/me/balance
// 2026-08-29 curl 校准响应：
//   {"code":0,"data":{"available_balance":0,"voucher_balance":0,
//    "cash_balance":0},"scode":"0x0","status":true}
// 注意：余额是数字（不是字符串）；官方账单次日 7:00 才更新，30 min 轮一次足够。

static const char* URL = "https://api.moonshot.cn/v1/users/me/balance";

BalanceData g_kimi;

static void fail(BalanceData& d, int code, const char* msg) {
    d.ok = false;
    d.httpCode = code;
    strncpy(d.error, msg, sizeof(d.error) - 1);
    d.error[sizeof(d.error) - 1] = 0;
}

bool pollKimi(const String& key) {
    BalanceData& d = g_kimi;
    d.fetchedAtMs = millis();

    String body;
    int code = httpsGet(URL, key, body);
    if (code != 200) {
        fail(d, code, code <= 0 ? "tls/conn" : (code == 401 || code == 403 ? "auth" : "http"));
        return false;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) { fail(d, code, "json parse"); return false; }

    JsonVariant data = doc["data"];
    if (data.isNull()) { fail(d, code, "no data"); return false; }

    float v = data["available_balance"] | -1.0f;
    if (v < 0) { fail(d, code, "no available_balance"); return false; }

    d.balanceCny = v;
    d.ok = true;
    d.error[0] = 0;
    return true;
}
