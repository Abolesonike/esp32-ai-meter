#pragma once
#include <Arduino.h>

// 状态格式化 helper（M2.5 从 display.cpp 下沉，屏幕与 Web 管理页共用同一套逻辑）
String nowStr();                              // 当前时间 "HH:MM"；NTP 未同步 → "--:--"
String ageStr(unsigned long fetchedAtMs);     // 距上次抓取 "42s" / "5m"
String resetStr(const char* iso);             // ISO8601 UTC → 倒计时 "1D 6H"/"3H 43M"/"--"
