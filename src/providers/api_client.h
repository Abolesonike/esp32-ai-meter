#pragma once
#include <Arduino.h>

// 通用 HTTPS GET：Bearer 鉴权 + 根 CA 校验 + 10s 超时（设计文档 §6.6）
// 返回值：HTTP 状态码（200 等）；<=0 表示连接/TLS 层失败（HTTPClient 错误码）
// 响应 body 写入 outBody（仅当 code > 0 时有意义）
int httpsGet(const char* url, const String& bearerKey, String& outBody);
