#pragma once
#include <Arduino.h>

// M2.5 局域网 Web 管理页（设计文档 §7.3）：core 自带同步 WebServer。
// 浏览器访问 http://<hostname>.local 在线修改任意配置（Keys/启用/间隔/阈值/
// 显示风格/管理密码/主机名），互不影响、无需擦除重配。
// 访问控制：cfg.adminPass 空=免密；非空=HTTP Basic Auth（用户名 admin）。
// webAdminInit() 在 WiFi 就绪后调用一次；webAdminHandle() 每轮 loop 调用。
void webAdminInit();
void webAdminHandle();

// 由 main.cpp 提供：保存配置后重排全部轮询任务（清停轮标志、退避重置）
extern void schedulerKickAll();
