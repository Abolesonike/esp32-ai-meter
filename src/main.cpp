// ============================================================
// ESP32 AI 用量/余额监视器 —— M4 主程序（LilyGo T-Display-S3）
// 范围：
//   M1 ✓ WiFiManager 配网门户 + NVS 配置
//   M2 ✓ 三家 API 轮询（DeepSeek 5min / Kimi 30min / Kimi Code 5min，
//        串行 + 指数退避 + 401 停轮）
//   M2.5 ✓ 局域网 Web 管理页（http://<hostname>.local）：在线改任意配置、
//          启用/间隔/阈值/风格/主机名、Basic Auth、"重配 WiFi"不清 Keys
//   M3 ✓ Kimi Code 用量（校准 2026-08-29）
//   M4 ✓ T-Display-S3 屏幕：三页轮播 UI + 电量/低电保护 + NVS 数据缓存
//        + 电池模式超时息屏 + 随机 AP 密码（屏幕显示）+ BOOT 长按擦除
// 留待 M5+：错误矩阵完善、OTA、Flash 加密
// ============================================================
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include "config/config_store.h"
#include "ui/display.h"
#include "config/data_store.h"
#include "net/setup_portal.h"
#include "providers/providers.h"
#include "net/web_admin.h"

// ---- 轮询调度（设计文档 §6.4）----
// M2.5：enabled/baseSec 改为指向 cfg 的指针，每轮实时求值——
// 管理页保存后无需重启即生效（停用的家直接跳过）
struct PollTask {
    const char*  name;
    bool       (*fn)(const String& key);
    const String*   key;           // 指向 cfg 字段，重新配网后自动用新值
    const bool*     enabled;       // 指向 cfg.enX
    const uint16_t* baseSec;       // 指向 cfg.intvXSec
    int*         lastHttpCode;   // 指向对应全局缓存的 httpCode
    uint32_t     intervalMs;     // 当前间隔（失败退避会拉大）
    unsigned long nextDueMs;
    bool         stopped;        // 401/403 后停止，重启/重配网/管理页保存恢复
};

static const uint32_t BACKOFF_CAP_MS = 30UL * 60 * 1000;   // 退避上限 30 min

static PollTask tasks[] = {
    {"DeepSeek", pollDeepSeek, &cfg.dsKey,       &cfg.enDeepseek, &cfg.intvDeepseekSec, &g_deepseek.httpCode,  0, 0, false},
    {"Kimi",     pollKimi,     &cfg.kimiKey,     &cfg.enKimi,     &cfg.intvKimiSec,     &g_kimi.httpCode,      0, 0, false},
    {"KimiCode", pollKimiCode, &cfg.kimiCodeKey, &cfg.enKimiCode, &cfg.intvKimiCodeSec, &g_kimicode.httpCode,  0, 0, false},
};

// 管理页保存配置后调用：清停轮标志、退避重置、2s 后全部重排——
// 顺带解决"401 停轮后改 Key 必须重启"的老问题
void schedulerKickAll() {
    unsigned long now = millis();
    for (auto& t : tasks) {
        t.stopped    = false;
        t.intervalMs = (uint32_t)*t.baseSec * 1000UL;
        t.nextDueMs  = now + 2000;
    }
    Serial.println("[sched] kick all (config saved)");
}

// TLS 轮询最长阻塞 ~10s，期间浏览器请求 TCP 层排队可接受；
// 把请求间的 2s 间隔拆成小片并穿插 handleClient()，网页保持响应
static void responsiveDelay(uint32_t ms) {
    unsigned long until = millis() + ms;
    while ((long)(millis() - until) < 0) {
        webAdminHandle();
        delay(200);
    }
}

static void runScheduler() {
    if (WiFi.status() != WL_CONNECTED) return;   // WiFi 断开整轮跳过
    unsigned long now = millis();
    for (auto& t : tasks) {
        if (!*t.enabled) {                         // 管理页停用的家安静跳过
            t.nextDueMs = now + (uint32_t)*t.baseSec * 1000UL;
            continue;
        }
        if (t.stopped || (long)(now - t.nextDueMs) < 0) continue;
        uint32_t baseMs = (uint32_t)*t.baseSec * 1000UL;   // 实时求值，改动立即生效
        if (t.intervalMs < baseMs) t.intervalMs = baseMs;  // 首次/被 kick 后兜底
        if (t.key->isEmpty()) {                  // 没配 Key 的家安静跳过
            t.nextDueMs = now + baseMs;
            continue;
        }
        Serial.printf("[poll] %s start (key len %d)\n", t.name, t.key->length());
        bool ok = t.fn(*t.key);
        if (ok) dataCacheSave();                 // M4：成功即落盘，重启不丢上次数据
        displayPollResult(t.name, ok);
        if (ok) {
            t.intervalMs = baseMs;               // 成功：退避重置
        } else if (*t.lastHttpCode == 401 || *t.lastHttpCode == 403) {
            t.stopped = true;                    // Key 失效：停轮该家避免被封
            Serial.printf("[poll] %s auth failed (%d), stopped until reboot/reconfig\n",
                          t.name, *t.lastHttpCode);
        } else {
            t.intervalMs = min(t.intervalMs * 2, BACKOFF_CAP_MS);
            Serial.printf("[poll] %s next retry in %lu min\n",
                          t.name, t.intervalMs / 60000);
        }
        t.nextDueMs = millis() + t.intervalMs;
        responsiveDelay(2000);   // 请求串行，间隔 2s 避免 TLS 握手内存叠加
    }
}

void setup() {
    Serial.begin(115200);
    Serial.println("\n[boot] AI Meter M4 (T-Display-S3)");

    displayInit();
    displaySplash();
    delay(1500);

    configLoad();
    dataCacheLoad();                 // 恢复上次三家数据，开机立即上屏不白屏

    // 配网/直连（阻塞直到 WiFi 就绪；需要配置时自动起热点门户，随机密码显示在屏上）
    // 管理页"重配 WiFi"置过 portal_req → 本次强制进门户（不清 Keys，字段预填）
    runSetupPortal(configConsumePortalRequest());

    // mDNS：浏览器访问 http://<hostname>.local（管理页可改，重启生效）
    if (MDNS.begin(cfg.hostname.c_str())) {
        Serial.printf("[mdns] http://%s.local\n", cfg.hostname.c_str());
    }

    // M2.5 局域网 Web 管理页（core 自带同步 WebServer，handleClient 放 loop）
    webAdminInit();

    // NTP（UTC+8 中国时区）：失败不阻塞，时间戳显示 "--:--"
    configTime(8 * 3600, 0, "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
    Serial.println("[ntp] syncing (UTC+8)");

    Serial.printf("[wifi] %s  ip=%s  rssi=%d\n",
                  WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
    Serial.printf("[keys] deepseek=%s kimi=%s kimicode=%s\n",
                  cfg.dsKey.length() ? "set" : "empty",
                  cfg.kimiKey.length() ? "set" : "empty",
                  cfg.kimiCodeKey.length() ? "set" : "empty");

    // 首轮轮询安排在 8s 后（给 NTP 留点同步时间），三家之间自带 2s 间隔
    for (auto& t : tasks) t.nextDueMs = millis() + 8000;

    displayStatus(0);
}

void loop() {
    displayService();                            // 按键/轮播/息屏/电池/时钟（每轮调用）
    webAdminHandle();                            // M2.5 Web 管理页请求分发

    // BOOT 长按 5s = 擦除全部配置回配网门户（物理兜底）
    if (displayFactoryResetRequested()) {
        displayMessage("Config erased", "Rebooting...");
        configErase();
        delay(1200);
        ESP.restart();
    }

    // WiFi 掉线提示（重连逻辑 M5 与错误处理矩阵一起完善）
    if (WiFi.status() != WL_CONNECTED) {
        displayMessage("WiFi lost", "reconnecting...");
        WiFi.reconnect();
        delay(5000);
        return;
    }

    runScheduler();
}
