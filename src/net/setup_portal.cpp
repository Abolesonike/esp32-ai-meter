#include "setup_portal.h"
#include "../config/config_store.h"
#include "../ui/display.h"
#include <WiFi.h>
#include <WiFiManager.h>
#include <esp_system.h>   // esp_random()

#define AP_SSID "AI-Meter-Setup"

// M4 起有屏幕：每次配网生成随机密码并显示在屏幕上（§7.2/§9 计划内容），
// 避免固定密码被蹭入；无屏阶段的固定密码 aimeter123 已退役。

// 8 位随机密码（去掉易混字符 0/o 1/l）
static String randomApPass() {
    String s;
    s.reserve(9);
    const char* cs = "abcdefghjkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    for (int i = 0; i < 8; i++) s += cs[esp_random() % strlen(cs)];
    return s;
}

// WiFiManager 自定义参数对象。
// 注意：length 必须给足（默认 40），Kimi 系 Key 较长，否则会被静默截断→401。
// 曾用 64，实测 Kimi Code Key 可能更长，统一给 128。
static WiFiManagerParameter p_ds ("ds_key",  "DeepSeek API Key (sk-...)",      "", 128);
static WiFiManagerParameter p_kimi("kimi_key","Kimi Platform Key (sk-...)",    "", 128);
static WiFiManagerParameter p_kc ("kc_key",  "Kimi Code Key (sk-kimi-...)",    "", 128);
static WiFiManagerParameter p_adm("adm_pass","Admin page password",            "", 32);
static WiFiManagerParameter p_th ("thr",     "Balance alert threshold (CNY)",  "", 10);
static WiFiManagerParameter p_st ("style",   "Display style (0=HUD,1=CRT)",    "", 2);

// 去首尾空白（复制粘贴 Key 常带空格/换行，会导致 401）
static String trimmed(const char* v) {
    String s = v;
    s.trim();
    return s;
}

// 用户点保存时回调：把自定义字段落入 cfg 并写 NVS
static void onSaveParams() {
    cfg.dsKey       = trimmed(p_ds.getValue());
    cfg.kimiKey     = trimmed(p_kimi.getValue());
    cfg.kimiCodeKey = trimmed(p_kc.getValue());
    cfg.adminPass   = trimmed(p_adm.getValue());
    String th       = p_th.getValue();
    cfg.threshold   = th.length() ? th.toFloat() : 5.0f;
    String st       = p_st.getValue();
    cfg.style       = st.length() ? (uint8_t)constrain(st.toInt(), 0, 1) : 0;
    configSave();
    Serial.printf("[portal] params saved to NVS (key lens: ds=%d kimi=%d kc=%d)\n",
                  cfg.dsKey.length(), cfg.kimiKey.length(), cfg.kimiCodeKey.length());
}

// 把 NVS 里已有值回填为输入框默认值，重新配网时不用重抄 Key
static void prefillParams() {
    p_ds.setValue(cfg.dsKey.c_str(), 128);
    p_kimi.setValue(cfg.kimiKey.c_str(), 128);
    p_kc.setValue(cfg.kimiCodeKey.c_str(), 128);
    p_adm.setValue(cfg.adminPass.c_str(), 32);
    p_th.setValue(String(cfg.threshold, 2).c_str(), 10);
    p_st.setValue(String(cfg.style).c_str(), 2);
}

bool runSetupPortal(bool force) {
    WiFi.mode(WIFI_STA);

    WiFiManager wm;
    wm.setClass("invert");            // 深色页面，手机上看着舒服
    wm.setConnectTimeout(20);         // 先尝试用已存凭证连 20s
    wm.setConfigPortalTimeout(0);     // 门户不设超时，一直等用户配置
    wm.setSaveParamsCallback(onSaveParams);

    prefillParams();
    wm.addParameter(&p_ds);
    wm.addParameter(&p_kimi);
    wm.addParameter(&p_kc);
    wm.addParameter(&p_adm);
    wm.addParameter(&p_th);
    wm.addParameter(&p_st);

    // 已有 WiFi 凭证时尝试直连，成功则完全不起热点；
    // force=true（管理页"重配 WiFi"）跳过直连，直接进门户
    if (!force && WiFi.SSID().length() > 0) {
        displayMessage("Connecting WiFi...", WiFi.SSID());
        WiFi.begin();
        if (WiFi.waitForConnectResult(20000) == WL_CONNECTED) {
            return true;
        }
    }

    // 起 AP 门户：随机密码显示在屏幕上，再进入阻塞式 autoConnect
    String apPass = randomApPass();
    displayPortal(AP_SSID, apPass);
    Serial.printf("[portal] AP %s / %s\n", AP_SSID, apPass.c_str());

    // 阻塞直到用户保存并连上 WiFi；timeout=0 不会自动退出
    bool ok = wm.autoConnect(AP_SSID, apPass.c_str());
    if (!ok) {
        // 理论上到不了这里（无超时），兜底重启重试
        displayMessage("Portal failed", "rebooting...");
        delay(3000);
        ESP.restart();
    }
    return true;
}
