#include "config_store.h"
#include <Preferences.h>
#include <WiFiManager.h>   // configErase 时需要一并清掉 WiFi 凭证

AppConfig cfg;

static Preferences prefs;

// 轮询间隔合法范围（秒），Web 表单与 NVS 加载共用同一钳制
#define INTV_MIN_SEC 60
#define INTV_MAX_SEC 3600

// hostname 合法性：[a-z0-9-]、1~32 字符；非法回落 "aimeter"（mDNS 要求）
static String sanitizeHostname(const String& h) {
    if (h.length() == 0 || h.length() > 32) return "aimeter";
    for (size_t i = 0; i < h.length(); i++) {
        char c = h[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
            return "aimeter";
    }
    return h;
}

void configLoad() {
    if (!prefs.begin("cfg", true)) {   // 首次开机命名空间不存在（正常）
        prefs.begin("cfg", false);     // 创建空命名空间，全部用默认值
        prefs.end();
        cfg.threshold = 5.0f;
        cfg.style     = 0;
        cfg.hostname  = "aimeter";
        Serial.println("[cfg] first boot, using defaults");
        return;
    }
    cfg.dsKey       = prefs.getString("ds_key", "");
    cfg.kimiKey     = prefs.getString("kimi_key", "");
    cfg.kimiCodeKey = prefs.getString("kc_key", "");
    cfg.adminPass   = prefs.getString("adm_pass", "");
    cfg.threshold   = prefs.getFloat("threshold", 5.0f);
    cfg.style       = prefs.getUChar("style", 0);
    // M2.5 新字段：带默认值读取，老 NVS 数据零迁移自动兼容
    cfg.enDeepseek      = prefs.getBool("en_ds", true);
    cfg.enKimi          = prefs.getBool("en_kimi", true);
    cfg.enKimiCode      = prefs.getBool("en_kc", true);
    cfg.intvDeepseekSec = prefs.getUShort("iv_ds", 300);
    cfg.intvKimiSec     = prefs.getUShort("iv_kimi", 1800);
    cfg.intvKimiCodeSec = prefs.getUShort("iv_kc", 300);
    cfg.hostname        = sanitizeHostname(prefs.getString("hostname", "aimeter"));
    prefs.end();
    cfg.intvDeepseekSec = constrain(cfg.intvDeepseekSec, INTV_MIN_SEC, INTV_MAX_SEC);
    cfg.intvKimiSec     = constrain(cfg.intvKimiSec, INTV_MIN_SEC, INTV_MAX_SEC);
    cfg.intvKimiCodeSec = constrain(cfg.intvKimiCodeSec, INTV_MIN_SEC, INTV_MAX_SEC);
}

void configSave() {
    prefs.begin("cfg", false);  // 读写
    prefs.putString("ds_key", cfg.dsKey);
    prefs.putString("kimi_key", cfg.kimiKey);
    prefs.putString("kc_key", cfg.kimiCodeKey);
    prefs.putString("adm_pass", cfg.adminPass);
    prefs.putFloat("threshold", cfg.threshold);
    prefs.putUChar("style", cfg.style);
    prefs.putBool("en_ds", cfg.enDeepseek);
    prefs.putBool("en_kimi", cfg.enKimi);
    prefs.putBool("en_kc", cfg.enKimiCode);
    prefs.putUShort("iv_ds", cfg.intvDeepseekSec);
    prefs.putUShort("iv_kimi", cfg.intvKimiSec);
    prefs.putUShort("iv_kc", cfg.intvKimiCodeSec);
    prefs.putString("hostname", cfg.hostname);
    prefs.end();
}

void configErase() {
    prefs.begin("cfg", false);
    prefs.clear();
    prefs.end();
    // WiFiManager 保存的 WiFi 凭证一并清除，回到全新状态
    WiFiManager wm;
    wm.resetSettings();
}

String maskKey(const String& key) {
    if (key.length() == 0) return "(not set)";
    if (key.length() <= 7) return "******";
    return key.substring(0, 7) + "...";
}

void configRequestPortal() {
    prefs.begin("cfg", false);
    prefs.putBool("portal_req", true);
    prefs.end();
}

bool configConsumePortalRequest() {
    prefs.begin("cfg", false);
    bool r = prefs.getBool("portal_req", false);
    if (r) prefs.remove("portal_req");   // 先清 flag 再返回，防断电死循环
    prefs.end();
    return r;
}
