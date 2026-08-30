#include "web_admin.h"
#include "../config/config_store.h"
#include "../providers/providers.h"
#include "../ui/status_fmt.h"
#include <WiFi.h>
#include <WebServer.h>

// ============================================================
// M2.5 局域网 Web 管理页（设计文档 §7.3）
// core 自带同步 WebServer：TLS 轮询最长阻塞 ~10s，期间浏览器请求在 TCP 层
// 排队可接受；调度器请求间隔已拆片穿插 handleClient()（见 main.cpp）。
// HTML 全部 PROGMEM + sendContent_P 分段发送，避免大 String 堆分配。
// 表单语义：Key/密码留空=保持原值；enable 用 checkbox；间隔钳制 60~3600s；
// hostname 改动重启后生效；显示风格即 CRT 扫描线开关（与屏幕 cfg.style 同步）。
// ============================================================

static WebServer server(80);

// ---- 访问控制：adminPass 空=免密；非空=Basic Auth（用户名固定 admin）----
static bool ensureAuth() {
    if (cfg.adminPass.length() == 0) return true;
    if (server.authenticate("admin", cfg.adminPass.c_str())) return true;
    server.requestAuthentication(BASIC_AUTH, "aimeter", "AI Meter Admin");
    return false;
}

// ---- 状态总览用的状态串（复用 status_fmt helpers，与屏幕口径一致）----
static String balStatus(const char* name, const BalanceData& d, bool en) {
    if (!en) return String(name) + ": 已停用";
    if (d.fetchedAtMs == 0) return String(name) + ": 等待首次轮询";
    if (!d.ok) return String(name) + ": OFFLINE http " + String(d.httpCode) + " " + d.error;
    String s = String(name) + ": ¥" + String(d.balanceCny, 2);
    if (d.balanceCny < cfg.threshold) s += " [LOW]";
    s += " · " + ageStr(d.fetchedAtMs) + "前更新";
    return s;
}

static String kcStatus(bool en) {
    const KimiCodeData& d = g_kimicode;
    if (!en) return "KimiCode: 已停用";
    if (d.fetchedAtMs == 0) return "KimiCode: 等待首次轮询";
    if (!d.ok) return String("KimiCode: OFFLINE http ") + String(d.httpCode) + " " + d.error;
    String s = "KimiCode:";
    s += (d.win5hUsed >= 0 && d.win5hLimit > 0)
         ? " 5H " + String(d.win5hUsed * 100 / d.win5hLimit) + "%" : " 5H --";
    s += (d.usageUsed >= 0 && d.usageLimit > 0)
         ? " · QUOTA " + String(d.usageUsed * 100 / d.usageLimit) + "%" : " · QUOTA --";
    s += " · " + ageStr(d.fetchedAtMs) + "前更新";
    return s;
}

static String uptimeStr() {
    unsigned long s = millis() / 1000;
    unsigned long d = s / 86400, h = s % 86400 / 3600, m = s % 3600 / 60;
    if (d > 0) return String(d) + "d " + String(h) + "h " + String(m) + "m";
    if (h > 0) return String(h) + "h " + String(m) + "m";
    return String(m) + "m " + String(s % 60) + "s";
}

// ---- 页面骨架（PROGMEM 分段）----
static const char HTML_HEAD[] PROGMEM =
    "<!DOCTYPE html><html lang=zh><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>AI Meter 管理</title><style>"
    "body{background:#0a0a0f;color:#e8e8e8;font-family:monospace;max-width:640px;margin:0 auto;padding:16px}"
    "h1{color:#05d9e8;font-size:20px}h2{color:#8a8a9a;font-size:13px;border-bottom:1px solid #2a2a35;padding-bottom:4px}"
    ".st{background:#12121a;padding:8px 10px;margin:4px 0;border-left:3px solid #2a2a35;font-size:13px}"
    "label{display:block;margin:10px 0 4px;color:#8a8a9a;font-size:13px}"
    "input,select{background:#12121a;color:#e8e8e8;border:1px solid #2a2a35;padding:6px;width:100%;box-sizing:border-box;font-family:monospace}"
    "input[type=checkbox]{width:auto;margin-right:6px}"
    ".row{display:flex;gap:8px}.row>div{flex:1}"
    ".btn{display:inline-block;background:#05d9e8;color:#0a0a0f;border:0;padding:10px 18px;margin:12px 8px 0 0;cursor:pointer;font-family:monospace;font-size:14px}"
    ".btn.warn{background:#fcee0a}.btn.danger{background:#ff2a6d;color:#fff}"
    ".hint{color:#5a5a6a;font-size:12px;margin-top:2px}"
    "</style></head><body><h1>AI METER // 管理台</h1>";

static const char HTML_STATUS_OPEN[] PROGMEM = "<h2>状态总览</h2>";

static const char HTML_FORM_OPEN[] PROGMEM =
    "<h2>配置</h2><form method=post action='/save'>"
    "<label>DeepSeek API Key</label>";

static const char HTML_MID1[] PROGMEM =
    "<label>Kimi Platform Key</label>";

static const char HTML_MID2[] PROGMEM =
    "<label>Kimi Code Key</label>";

static const char HTML_MID3[] PROGMEM =
    "<div class=row><div><label><input type=checkbox name=en_ds%DS_EN%>启用 DeepSeek</label>"
    "<label>轮询间隔（秒，60~3600）</label><input type=number name=iv_ds min=60 max=3600 value=%DS_IV%></div>"
    "<div><label><input type=checkbox name=en_kimi%KIMI_EN%>启用 Kimi Platform</label>"
    "<label>轮询间隔（秒）</label><input type=number name=iv_kimi min=60 max=3600 value=%KIMI_IV%></div>"
    "<div><label><input type=checkbox name=en_kc%KC_EN%>启用 Kimi Code</label>"
    "<label>轮询间隔（秒）</label><input type=number name=iv_kc min=60 max=3600 value=%KC_IV%></div></div>"
    "<div class=row><div><label>余额预警阈值（¥）</label>"
    "<input type=number name=thr step=0.01 min=0 value=%THR%></div>"
    "<div><label>显示风格</label><select name=style>"
    "<option value=0%ST0%>Cyberpunk HUD（纯平）</option>"
    "<option value=1%ST1%>CRT 扫描线</option></select></div></div>"
    "<label>管理页密码（留空=保持原值；当前：%PASS_ST%）</label>"
    "<input type=password name=adm_pass maxlength=32>"
    "<label><input type=checkbox name=clr_pass>清除密码（免密访问）</label>"
    "<label>mDNS 主机名（[a-z0-9-]，改动重启后生效）</label>"
    "<input name=hostname maxlength=32 value='%HOST%'>"
    "<input class=btn type=submit value='保存配置'></form>";

static const char HTML_ACTIONS[] PROGMEM =
    "<h2>操作</h2>"
    "<form method=post action='/refresh' style=display:inline>"
    "<input class=btn type=submit value='立即刷新数据'></form>"
    "<form method=post action='/reboot' style=display:inline "
    "onsubmit=\"return confirm('确认重启设备？')\">"
    "<input class='btn warn' type=submit value='重启设备'></form>"
    "<form method=post action='/reprovision' style=display:inline "
    "onsubmit=\"return confirm('重启进入配网门户重选 WiFi？\\nAPI Keys 等配置会保留并预填。')\">"
    "<input class='btn danger' type=submit value='重配 WiFi'></form>"
    "<p class=hint>BOOT 键长按 5s 仍可物理擦除全部配置。</p></body></html>";

// Key 输入框（value 恒空，placeholder 显示脱敏状态，留空=保持原值）
static void sendKeyInput(const char* name, const String& key) {
    String s = "<input type=password name=";
    s += name;
    s += " maxlength=128 placeholder='";
    s += (key.length() ? "已设置 " + maskKey(key) : "未设置");
    s += "'>";
    s += "<div class=hint>留空 = 保持原值</div>";
    server.sendContent(s);
}

static void handleRoot() {
    if (!ensureAuth()) return;
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "text/html", "");

    server.sendContent_P(HTML_HEAD);

    // 状态总览（动态）
    server.sendContent_P(HTML_STATUS_OPEN);
    String st;
    st  = "<div class=st>" + balStatus("DeepSeek", g_deepseek, cfg.enDeepseek) + "</div>";
    st += "<div class=st>" + balStatus("Kimi.API", g_kimi, cfg.enKimi) + "</div>";
    st += "<div class=st>" + kcStatus(cfg.enKimiCode) + "</div>";
    st += "<div class=st>系统: " + WiFi.localIP().toString()
        + " · RSSI " + String(WiFi.RSSI()) + "dBm"
        + " · 运行 " + uptimeStr()
        + " · 空闲堆 " + String(ESP.getFreeHeap() / 1024) + "KB"
        + " · " + nowStr() + "</div>";
    server.sendContent(st);

    // 表单：Key 三个（动态 placeholder）+ 其余字段（PROGMEM 模板替换）
    server.sendContent_P(HTML_FORM_OPEN);
    sendKeyInput("ds_key", cfg.dsKey);
    server.sendContent_P(HTML_MID1);
    sendKeyInput("kimi_key", cfg.kimiKey);
    server.sendContent_P(HTML_MID2);
    sendKeyInput("kc_key", cfg.kimiCodeKey);

    String mid = FPSTR(HTML_MID3);
    mid.replace("%DS_EN%",   cfg.enDeepseek ? " checked" : "");
    mid.replace("%KIMI_EN%", cfg.enKimi ? " checked" : "");
    mid.replace("%KC_EN%",   cfg.enKimiCode ? " checked" : "");
    mid.replace("%DS_IV%",   String(cfg.intvDeepseekSec));
    mid.replace("%KIMI_IV%", String(cfg.intvKimiSec));
    mid.replace("%KC_IV%",   String(cfg.intvKimiCodeSec));
    mid.replace("%THR%",     String(cfg.threshold, 2));
    mid.replace("%ST0%",     cfg.style == 0 ? " selected" : "");
    mid.replace("%ST1%",     cfg.style == 1 ? " selected" : "");
    mid.replace("%PASS_ST%", cfg.adminPass.length() ? "已设置" : "未设置（免密）");
    mid.replace("%HOST%",    cfg.hostname);
    server.sendContent(mid);

    server.sendContent_P(HTML_ACTIONS);
    server.sendContent("");   // 结束 chunked 传输
}

// 保存后反馈页：3s 自动回首页
static void sendFeedback(const String& title, const String& msg, const char* color) {
    String s = "<!DOCTYPE html><html lang=zh><head><meta charset=utf-8>"
               "<meta http-equiv=refresh content='3;url=/'>"
               "<meta name=viewport content='width=device-width,initial-scale=1'>"
               "<style>body{background:#0a0a0f;color:#e8e8e8;font-family:monospace;text-align:center;padding-top:80px}</style>"
               "</head><body><h2 style=color:" + String(color) + ">" + title + "</h2><p>" + msg + "</p>"
               "<p><a href='/' style=color:#05d9e8>立即返回</a></p></body></html>";
    server.send(200, "text/html", s);
}

// hostname 合法性（与 configLoad 口径一致；非法则拒绝并提示）
static bool hostnameValid(const String& h) {
    if (h.length() == 0 || h.length() > 32) return false;
    for (size_t i = 0; i < h.length(); i++) {
        char c = h[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}

static String argTrimmed(const char* name) {
    String s = server.arg(name);
    s.trim();
    return s;
}

static void handleSave() {
    if (!ensureAuth()) return;

    // Key：留空=保持原值，填入则 trim 后覆盖
    String v;
    v = argTrimmed("ds_key");    if (v.length()) cfg.dsKey       = v;
    v = argTrimmed("kimi_key");  if (v.length()) cfg.kimiKey     = v;
    v = argTrimmed("kc_key");    if (v.length()) cfg.kimiCodeKey = v;

    // 启用开关：checkbox 未勾则不出现在参数里
    cfg.enDeepseek = server.hasArg("en_ds");
    cfg.enKimi     = server.hasArg("en_kimi");
    cfg.enKimiCode = server.hasArg("en_kc");

    // 轮询间隔：钳制 60~3600s
    cfg.intvDeepseekSec = constrain(server.arg("iv_ds").toInt(), 60, 3600);
    cfg.intvKimiSec     = constrain(server.arg("iv_kimi").toInt(), 60, 3600);
    cfg.intvKimiCodeSec = constrain(server.arg("iv_kc").toInt(), 60, 3600);

    // 阈值 / 显示风格
    float th = server.arg("thr").toFloat();
    if (th >= 0.0f) cfg.threshold = th;
    cfg.style = (uint8_t)constrain(server.arg("style").toInt(), 0, 1);

    // 管理密码：clr_pass 优先；否则留空=保持，填入=覆盖
    if (server.hasArg("clr_pass")) cfg.adminPass = "";
    else { v = argTrimmed("adm_pass"); if (v.length()) cfg.adminPass = v; }

    // hostname：非法则保持原值
    bool hostChanged = false;
    v = argTrimmed("hostname");
    v.toLowerCase();
    if (v.length() && v != cfg.hostname && hostnameValid(v)) {
        cfg.hostname = v;
        hostChanged = true;
    }

    configSave();
    schedulerKickAll();   // 2s 内全家用新配置重排；401 停轮的家也复活
    Serial.println("[web] config saved via admin page");

    String msg = "已写入 NVS 并重排轮询。";
    if (hostChanged) msg += "<br>主机名改为 " + cfg.hostname + "，<b>重启后</b>新地址生效。";
    sendFeedback("✔ 配置已保存", msg, "#05d9e8");
}

static void handleRefresh() {
    if (!ensureAuth()) return;
    schedulerKickAll();
    Serial.println("[web] manual refresh (kick all)");
    server.sendHeader("Location", "/");
    server.send(303);
}

static void handleReboot() {
    if (!ensureAuth()) return;
    sendFeedback("↻ 正在重启", "设备重启中，约 10s 后刷新页面。", "#fcee0a");
    delay(500);
    ESP.restart();
}

static void handleReprovision() {
    if (!ensureAuth()) return;
    configRequestPortal();   // NVS portal_req=true，重启后强制进门户（Keys 预填保留）
    Serial.println("[web] reprovision requested");
    sendFeedback("⚠ 重配 WiFi", "设备即将重启并起热点 AI-Meter-Setup，<br>API Keys 已预填，只重选 WiFi 即可。", "#ff2a6d");
    delay(800);
    ESP.restart();
}

void webAdminInit() {
    server.on("/",            HTTP_GET,  handleRoot);
    server.on("/save",        HTTP_POST, handleSave);
    server.on("/refresh",     HTTP_POST, handleRefresh);
    server.on("/reboot",      HTTP_POST, handleReboot);
    server.on("/reprovision", HTTP_POST, handleReprovision);
    server.onNotFound([]() {
        if (!ensureAuth()) return;
        server.sendHeader("Location", "/");
        server.send(303);
    });
    server.begin();
    Serial.printf("[web] admin page on http://%s.local/\n", cfg.hostname.c_str());
}

void webAdminHandle() {
    server.handleClient();
}
