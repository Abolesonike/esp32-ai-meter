#include "api_client.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

// ---------------------------------------------------------------
// 三家 API 的证书链实测（2026-08-29，openssl s_client）全部收敛到同一根：
//   api.deepseek.com → TrustAsia DV TLS RSA CA 2025 → DigiCert Global Root G2
//   api.moonshot.cn  → GeoTrust TLS RSA CA G1       → DigiCert Global Root G2
//   api.kimi.com     → RapidSSL TLS RSA CA G1       → DigiCert Global Root G2
// 所以只需内嵌这一个根证书。有效期至 2038-01-15；中间证书若将来轮换导致
// 校验失败，走 OTA 更新本常量（设计文档 §6.6 / 风险 R2）。
// SHA256 指纹: CB:3C:CB:B7:60:31:E5:E0:13:8F:8D:D3:9A:23:F9:DE:
//              47:FF:C3:5E:43:C1:14:4C:EA:27:D4:6A:5A:B1:CB:5F
// ---------------------------------------------------------------
static const char ROOT_CA_DIGICERT_G2[] PROGMEM = R"EOF(
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)EOF";

int httpsGet(const char* url, const String& bearerKey, String& outBody) {
    WiFiClientSecure client;
    client.setCACert(ROOT_CA_DIGICERT_G2);
    client.setTimeout(10);          // TLS/TCP 层超时（秒）

    HTTPClient http;
    http.setTimeout(10000);         // HTTP 层超时（毫秒）
    http.setReuse(false);           // 不复用连接：三家轮询串行，省 heap
    if (!http.begin(client, url)) return -1;

    http.addHeader("Authorization", "Bearer " + bearerKey);
    http.addHeader("Accept", "application/json");

    int code = http.GET();
    if (code > 0) outBody = http.getString();
    http.end();
    return code;
}
