#pragma once
#include <Arduino.h>

// 三家 API 的最新读取结果（全局缓存，display/后续 Web 页共用）
// 字段缺失用 -1 / 空串表示"未知"，解析逐字段容错（设计文档 §6.5）

struct BalanceData {
    bool          ok = false;
    int           httpCode = 0;        // 最后一次请求的 HTTP 码（<=0 为连接层失败）
    char          error[40] = "";      // 简短错误描述
    float         balanceCny = 0.0f;
    unsigned long fetchedAtMs = 0;     // millis()，算"几分钟前更新"用
};

struct KimiCodeData {
    bool          ok = false;
    int           httpCode = 0;
    char          error[40] = "";
    // 主配额 usage 对象（2026-08-29 校准：订阅周期配额，resetTime 约 +1 天）
    int           usageLimit = -1, usageUsed = -1, usageRemain = -1;
    char          usageReset[28] = ""; // ISO8601 UTC 原文
    // 5 小时窗口 limits[0]（window.duration=300, TIME_UNIT_MINUTE）
    int           win5hLimit = -1, win5hUsed = -1, win5hRemain = -1;
    char          win5hReset[28] = "";
    unsigned long fetchedAtMs = 0;
};

extern BalanceData  g_deepseek;
extern BalanceData  g_kimi;
extern KimiCodeData g_kimicode;

// 各执行一次查询，成功返回 true 并更新对应全局缓存；失败填 error/httpCode
bool pollDeepSeek(const String& key);
bool pollKimi(const String& key);
bool pollKimiCode(const String& key);
