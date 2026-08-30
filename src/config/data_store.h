#pragma once
// 三家最近数据缓存（NVS 命名空间 "cache"，设计文档 §5）：
//   开机恢复上次数据立即上屏，避免白屏；重启后"更新于"时间仍准确。
void dataCacheLoad();   // 开机调用，恢复 g_deepseek/g_kimi/g_kimicode
void dataCacheSave();   // 任一家轮询成功后调用（写全部）
