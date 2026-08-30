#pragma once
#include <Arduino.h>

// LilyGo T-Display-S3 状态呈现层：1.9" ST7789 170×320（8 位并行 8080）。
// UI = 三页轮播（设计文档 §8）：DeepSeek / Kimi 余额大字页 + Kimi Code 进度条页，
// 页脚含时间/页序/电量，低电顶部红条告警；电池模式 60s 无操作自动关背光。
// BOOT 键(GPIO0)：短按下一页 / 长按 5s 擦配置；GPIO14：上一页。

void displayInit();                                  // 初始化屏幕/背光/按键/电池ADC
void displaySplash();                                // 开机屏
void displayPortal(const String& apSsid,
                   const String& apPass);            // 配网门户指引（随机密码显示在屏上）
void displayStatus(unsigned long uptimeSec);         // 立即重绘当前页
void displayMessage(const String& line1,
                    const String& line2 = "");       // 瞬态两行提示，3s 后回轮播
void displayPollResult(const char* name, bool ok);   // 轮询结束：刷新数据/重绘
void displayService();                               // loop 每轮调用：按键/轮播/息屏/电池/时钟
bool displayFactoryResetRequested();                 // BOOT 长按 5s 置位（读取即清除）
