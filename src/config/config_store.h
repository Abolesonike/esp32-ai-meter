#pragma once
#include <Arduino.h>

// 应用配置：WiFi 凭证由 WiFiManager 自行保管，这里只存业务配置。
// 对应设计文档 §6.7 / 第 7 章。
struct AppConfig {
    String dsKey;        // DeepSeek API Key      sk-...
    String kimiKey;      // Kimi 开放平台 Key      sk-...
    String kimiCodeKey;  // Kimi Code Key          sk-kimi-...
    String adminPass;    // 局域网管理页密码（M2.5 启用：空=免密，非空=Basic Auth）
    float  threshold;    // 余额预警阈值（¥），默认 5.00
    uint8_t style;       // 显示风格：0=Cyberpunk HUD（默认） 1=CRT 扫描线
    // M2.5 Web 管理页新增：各平台启用开关 / 轮询间隔（秒）/ mDNS 主机名
    bool     enDeepseek    = true;
    bool     enKimi        = true;
    bool     enKimiCode    = true;
    uint16_t intvDeepseekSec  = 300;    // 60~3600s，默认 5min
    uint16_t intvKimiSec      = 1800;   // 默认 30min
    uint16_t intvKimiCodeSec  = 300;    // 默认 5min
    String   hostname;                  // mDNS 名，默认 "aimeter" → http://aimeter.local
};

extern AppConfig cfg;

void   configLoad();    // 从 NVS 读取（命名空间 "cfg"）
void   configSave();    // 写入 NVS
void   configErase();   // 擦除全部配置（含 WiFi 凭证）并用于长按重置
String maskKey(const String& key);  // 屏幕显示用脱敏：sk-xxx...（前7位+省略号）

// "重配 WiFi"请求 flag（NVS portal_req）：管理页置位 → 重启后强制进配网门户，
// 不清 Keys（字段预填，只重选 WiFi）。consume 先清 flag 再返回，防断电死循环。
void configRequestPortal();
bool configConsumePortalRequest();
