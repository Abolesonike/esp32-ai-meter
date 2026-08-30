#include "providers.h"
#include "api_client.h"
#include <ArduinoJson.h>

// DeepSeek 余额：GET https://api.deepseek.com/user/balance
// 2026-08-29 curl 校准响应：
//   {"is_available":true,"balance_infos":[{"currency":"CNY",
//    "total_balance":"16.95","granted_balance":"0.00","topped_up_balance":"16.95"}]}
// 注意：金额是字符串；遍历 balance_infos 取 currency=="CNY" 的项，没有则取第 0 项。

static const char* URL = "https://api.deepseek.com/user/balance";

BalanceData g_deepseek;

static void fail(BalanceData& d, int code, const char* msg) {
    d.ok = false;
    d.httpCode = code;
    strncpy(d.error, msg, sizeof(d.error) - 1);
    d.error[sizeof(d.error) - 1] = 0;
}

bool pollDeepSeek(const String& key) {
    BalanceData& d = g_deepseek;
    d.fetchedAtMs = millis();

    String body;
    int code = httpsGet(URL, key, body);
    if (code != 200) {
        fail(d, code, code <= 0 ? "tls/conn" : (code == 401 || code == 403 ? "auth" : "http"));
        return false;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) { fail(d, code, "json parse"); return false; }

    JsonArray arr = doc["balance_infos"].as<JsonArray>();
    if (arr.isNull() || arr.size() == 0) { fail(d, code, "no balance_infos"); return false; }

    const char* total = nullptr;
    for (JsonObject info : arr) {
        if (strcmp(info["currency"] | "", "CNY") == 0) { total = info["total_balance"]; break; }
    }
    if (!total) total = arr[0]["total_balance"];   // 无 CNY 项时兜底取第一个
    if (!total) { fail(d, code, "no total_balance"); return false; }

    d.balanceCny = atof(total);
    d.ok = true;
    d.error[0] = 0;
    return true;
}
