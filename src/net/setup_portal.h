#pragma once
#include <Arduino.h>

// 阶段一：AP 配网门户（设计文档 §7.2）
// - 已有可用 WiFi 凭证：直接连接并返回 true
// - 无凭证 / 连接失败 / force=true（管理页"重配 WiFi"）：起热点 AI-Meter-Setup，
//   阻塞等待用户配置；字段预填已有 Keys，只重选 WiFi 即可
// 三个 API Key、管理页密码、预警阈值、显示风格通过 WiFiManager 自定义字段录入并写入 NVS。
bool runSetupPortal(bool force = false);
