# ESP32 AI 用量/余额监视器

在一块 LilyGo T-Display-S3（ESP32-S3 + 1.9" 彩屏）上实时轮播显示三家 AI 服务的用量/余额，设备直连各家 API，无代理服务器：

| 数据源 | 显示内容 | 接口性质 |
|---|---|---|
| **Kimi Code** | 订阅用量：5 小时窗口 %、配额 %、重置倒计时 | 未文档化接口（官方 CLI `/usage` 实际调用，社区广泛验证） |
| **Kimi 开放平台** | API 余额（CNY） | 官方文档化接口 |
| **DeepSeek** | API 余额（CNY） | 官方文档化接口 |

**当前状态：基础开发已完成（M1 ~ M4 + M2.5，2026-08-30）** —— WiFi 配网门户、三家 API 轮询、T-Display-S3 屏幕 UI（Cyberpunk HUD / CRT 扫描线两种风格）、局域网 Web 管理页、电池供电与低电保护全部落地。留待 M5+：错误矩阵完善、OTA、Flash 加密。

## 功能特性

- **三页轮播 UI**：DeepSeek 余额 / Kimi 平台余额 / Kimi Code 用量，8s 自动翻页，按键手动翻页；大数字余额 + 进度条 + 阈值刻度（THR）；低于预警阈值黄色告警
- **两种显示风格**：Cyberpunk HUD（纯平）/ CRT 扫描线，Web 管理页一键切换
- **WiFiManager 配网门户**：首次开机/重置起热点 `AI-Meter-Setup`（随机 8 位密码，屏幕显示），手机填 WiFi + 三个 API Key，全程无需接电脑
- **局域网 Web 管理页**：`http://aimeter.local` 在线改任意配置（Keys/启用开关/轮询间隔/阈值/显示风格/管理密码/主机名），保存即生效，无需重启免擦除；Key 不回显，留空=保持原值；可选 Basic Auth
- **电池支持**：板载充电电路直插 3.7V 锂电；GPIO4 分压测电量，页脚电量显示，低电红色告警/临界只显示充电提示；电池模式 60s 超时息屏
- **断电不丢数据**：三家最近数据缓存 NVS，开机立即上屏不白屏
- **物理兜底**：BOOT 键长按 5s 擦除全部配置回配网门户

## 硬件

| 项 | 内容 |
|---|---|
| 开发板 | LilyGo T-Display-S3（ESP32-S3，16MB Flash，8MB OPI PSRAM，1.9" ST7789 170×320 8 位并行） |
| 电池（可选） | 3.7V 软包锂电 **≥600mAh**（推荐 ~1000mAh，603048/103040），JST 1.25mm 2P，**装机前核对极性**（市售线序不统一，插反烧板）；板载充电电流 ~0.5~0.6A 不可调 |
| 按键 | BOOT 键：短按下一页 / 长按 5s 擦除配置；按键 2：上一页 |

续航估算（1000mAh）：屏常亮 4–5h；**超时息屏（默认）8–12h**。

## 快速开始

### 编译烧录

```bash
pio run -e lilygo-t-display-s3 -t upload
```

依赖见 `platformio.ini`：WiFiManager / ArduinoJson v7 / TFT_eSPI（引脚配置全部在 build_flags，等价官方 Setup206）。

### 首次配网

1. 开机自动起热点 `AI-Meter-Setup`，屏幕显示随机 8 位密码；
2. 手机连热点自动弹出配置页（或访问 `192.168.4.1`），填 WiFi + 三个 API Key + 管理页密码（可选）；
3. 保存后自动连 WiFi 开始轮询，屏幕显示数据。

三个 Key 分别申请自三套账户体系，勿混用：

| Key | 前缀 | 申请地址 |
|---|---|---|
| DeepSeek | `sk-` | platform.deepseek.com |
| Kimi 开放平台 | `sk-` | platform.moonshot.cn |
| Kimi Code | `sk-kimi-` | kimi.com/code 控制台 |

### Web 管理页

浏览器访问 `http://aimeter.local`（或屏幕页脚显示的 IP）。可改：三个 Key（留空=保持原值）、各平台启用开关、轮询间隔（60~3600s）、预警阈值、显示风格、管理密码（可清除为免密）、mDNS 主机名（重启生效）。操作：立即刷新 / 重启 / 重配 WiFi（Keys 保留预填）。设了管理密码则浏览器弹 Basic Auth，用户名 `admin`。

## 代码结构

```
src/
├── main.cpp                 setup/loop、轮询调度器（指数退避/401 停轮/配置热生效）
├── config/                  配置与数据持久化（NVS）
│   ├── config_store.*       AppConfig 读写（Keys/阈值/启用/间隔/风格/主机名），零迁移默认值
│   └── data_store.*         三家最近数据缓存，开机即上屏
├── net/                     网络服务
│   ├── setup_portal.*       WiFiManager 配网门户（随机 AP 密码、runSetupPortal(force)）
│   └── web_admin.*          局域网 Web 管理页（同步 WebServer，PROGMEM 分段，Basic Auth）
├── providers/               三家 API 直连
│   ├── api_client.*         通用 HTTPS GET（Bearer + DigiCert G2 根证书 + 10s 超时）
│   ├── provider_deepseek.cpp / provider_kimi.cpp / provider_kimicode.cpp
│   └── providers.h          数据结构 + 全局缓存（g_deepseek/g_kimi/g_kimicode）
└── ui/                      显示
    ├── display.*            TFT_eSPI 三页轮播 UI、HUD/CRT 风格、电量/息屏/按键
    └── status_fmt.*         时间/格式化 helpers（屏幕与网页共用）
```

---

# 设计文档

> 以下为设计与校准记录存档。版本 v1.2+，日期 2026-08-29 起。
> 范围：Kimi Code 订阅用量、Kimi 开放平台余额、DeepSeek 余额。架构：ESP32 直连各家 API，无代理服务器。

## 1. 项目概述

### 1.2 非目标（本期不做）

- OpenAI / Anthropic 用量（需要 Admin Key，权限过大，不适合烧录进设备；留待二期代理方案）
- 消费级订阅用量（ChatGPT Plus、Claude Pro 等，需 OAuth 登录态，设备端无法获取）
- 历史曲线、语音播报、多端同步

### 1.3 可行性结论

**三个数据源均可在 ESP32 上直连实现**，原因：

1. 三个接口都是简单的 `HTTPS GET + Authorization: Bearer <key>`，无签名、无 OAuth 刷新、无复杂鉴权流程；
2. 响应 JSON 都很小（DeepSeek/Kimi 余额 < 1 KB，Kimi Code 用量约 1–2 KB），ESP32 内存完全够用；
3. 三个 Key 都是低权限业务 Key（只能调模型/查余额），泄漏后果可控，设备端存储可接受。

---

## 2. 数据源接口规范

### 2.1 DeepSeek 余额

```
GET https://api.deepseek.com/user/balance
Authorization: Bearer sk-xxxxxxxx        # DeepSeek 开放平台 API Key
Accept: application/json
```

响应示例：

```json
{
  "is_available": true,
  "balance_infos": [
    {
      "currency": "CNY",
      "total_balance": "4.9300",
      "granted_balance": "0.0000",
      "topped_up_balance": "4.9300"
    }
  ]
}
```

| 字段 | 含义 |
|---|---|
| `is_available` | 账户余额是否可用（false 即欠费，界面应红色告警） |
| `balance_infos[].total_balance` | 总余额（字符串，需转 float） |
| `granted_balance` / `topped_up_balance` | 赠送 / 充值余额 |

要点：

- `balance_infos` 是数组，可能同时存在 CNY 和 USD 两条，需遍历或取第一条；
- 金额为**字符串**，不能直接按 float 解析；
- 401 = Key 失效；429 = 限流退避；5xx = 保留旧数据。

### 2.2 Kimi 开放平台余额

```
GET https://api.moonshot.cn/v1/users/me/balance
Authorization: Bearer sk-xxxxxxxx        # Kimi 开放平台 API Key（platform.moonshot.cn 创建）
```

（国际站用 `https://api.moonshot.ai/v1/users/me/balance`）

响应示例：

```json
{
  "code": 0,
  "data": {
    "available_balance": 49.59,
    "voucher_balance": 46.59,
    "cash_balance": 3.00
  },
  "status": true
}
```

| 字段 | 含义 |
|---|---|
| `data.available_balance` | 可用余额（主显示数字） |
| `data.voucher_balance` / `cash_balance` | 代金券 / 现金余额（次要显示） |

要点：

- ⚠️ **与 Kimi Code 的 Key 不互通**：开放平台 Key 是 `sk-xxx`，Kimi Code 控制台 Key 是 `sk-kimi-xxx`，两者是两套账户体系，需分别申请；
- Kimi 的账单数据通常在**次日 7:00 更新**，余额变化有日级延迟，界面需显示"更新于"时间避免误解；
- `code != 0` 时按错误处理。

### 2.3 Kimi Code 订阅用量

```
GET https://api.kimi.com/coding/v1/usages
Authorization: Bearer sk-kimi-xxxxxxxx   # Kimi Code 控制台 API Key（kimi.com/code 页面创建）
```

该端点未写入公开文档，是 Kimi Code 官方 CLI `/usage` 命令实际调用的接口，多个社区工具（终端插件、VS Code 扩展、菜单栏工具）长期稳定使用。返回内容：

- **5 小时滚动窗口**用量百分比 + 重置时间（突发限流窗口）
- **每周配额**用量百分比 + 重置时间（订阅主配额，7 天刷新，不累积）
- **月度总额**用量（账户级共享池，接口不返回重置时间）
- **会员档位**、**并发会话数**（如 0/20）、**加油包余额**

要点：

- 返回**相对百分比**，不含绝对 token 数——对屏幕显示反而友好（直接画进度条）；
- 因接口未文档化，**解析代码必须容错**：字段缺失时显示 `?` 而不是崩溃；首次开发时用电脑 `curl` 抓真实响应校准解析字段（校准结果见附录 A）；
- 常用告警阈值：5h 窗口剩余 ≤15% 或周配额剩余 ≤20% 时变色。

### 2.4 三接口对比汇总

| 项 | DeepSeek | Kimi 开放平台 | Kimi Code |
|---|---|---|---|
| Host | api.deepseek.com | api.moonshot.cn | api.kimi.com |
| 文档状态 | ✅ 官方文档 | ✅ 官方文档 | ⚠️ 未文档化（官方 CLI 自用） |
| Key 来源 | platform.deepseek.com | platform.moonshot.cn | kimi.com/code 控制台 |
| Key 前缀 | `sk-` | `sk-` | `sk-kimi-` |
| 响应大小 | ~300 B | ~200 B | ~1 KB |
| 数据时效 | 准实时 | 次日 7:00 更新 | 准实时 |
| 默认轮询 | 5 min | 30 min（日级更新，无需频繁） | 5 min |

---

## 3. 硬件方案

### 3.1 最终形态（已落地）

LilyGo T-Display-S3（ESP32-S3 + 1.9" ST7789 170×320，8 位并行 8080），免接线、自带两枚按键、板载电池座+充电电路。PlatformIO 板型 `lilygo-t-display-s3`，OPI PSRAM 需 `-mfix-esp32-psram-cache-issue`，LCD 电源使能 GPIO15 固件置高。

> 历史：M1–M3 在 ESP32-C3-DevKitM-1 无屏板上先行打通 WiFi/配置/轮询（串口 + RGB 灯验证），M4 迁移至 T-Display-S3 后 C3 环境退役（platformio.ini 保留注释存档）。

### 3.2 电池供电

**T-Display-S3 背面自带 JST 1.25mm 电池座和板载充电电路，插上 3.7V 锂电即可用，USB-C 插入即充电。** 但有几个实测坑必须避开：

| 事项 | 内容 |
|---|---|
| 电池接口 | 板背 JST 1.25mm 2P 插座。⚠️ **先核对极性再插**：市售同接口电池正负方向不统一，插反可能烧板，必要时调换线序 |
| 充电电路 | 官方原理图标 TP4056（2K PROG → ~580mA）；但实物 PCB 实为 SOT-23-5 丝印 "65b311" 芯片（原理图滞后于硬件改版，见 [LilyGo issue #230](https://github.com/Xinyuan-LilyGO/T-Display-S3/issues/230)）。无论哪颗，**充电电流约 0.5~0.6A 且不可软件调** |
| 电池容量 | 按 1C 充电规则，容量 **≥600mAh** 才安全；推荐 ~1000mAh（603048/103040 软包），必须带保护板（成品软包电池一般都带 DW01） |
| 电压检测 | GPIO4 ADC 分压测电池电压（LilyGo 官方例程 `PIN_BAT_VOLT=IO4`）→ 屏幕角落显示电量条/百分比。无库仑计，百分比只是粗略映射（3.5V≈0%，4.2V≈100%），充电中读数偏高属正常 |
| 低电保护 | 电压 <3.4V 屏幕红色告警；<3.3V 主动关机提示（防过放，电池保护板一般 2.5V 才切断，软件先兜底） |

**续航估算（1000mAh）**：

| 使用模式 | 平均电流 | 续航（估） |
|---|---|---|
| 屏常亮 + 常连轮询 | ~180–250 mA | 4–5 小时 |
| **屏幕超时息屏 + 常连轮询（默认）** | ~80–120 mA | **8–12 小时** |
| 深睡占空比（15min 唤醒拉一次数据） | 平均 <10 mA | 数天（但与 Web 管理页常开**冲突**，见 §10） |

定位：电池是**移动/备用电源**（桌面主力场景仍 USB 供电），不追求多天续航。

---

## 4. 系统架构

```
┌───────────────────────────────────────────────┐
│              ESP32-S3 固件                     │
│                                               │
│  ┌──────────┐  ┌────────────┐  ┌───────────┐  │
│  │ WiFi管理  │  │ 轮询调度器  │  │ UI 渲染   │  │
│  │(WiFiMgr) │  │(5min/30min)│  │(TFT_eSPI) │  │
│  └────┬─────┘  └─────┬──────┘  └─────▲─────┘  │
│       │              │ HTTPS×3        │        │
│  ┌────▼──────────────▼──────┐  ┌──────┴─────┐  │
│  │  API 客户端 ×3            │  │ 数据缓存    │  │
│  │ (WiFiClientSecure+JSON)  │─▶│ (RAM+NVS)  │  │
│  └──────────────────────────┘  └────────────┘  │
│  ┌──────────────────────────┐  ┌────────────┐  │
│  │ 配置/密钥存储 (NVS)       │  │ NTP 时钟    │  │
│  └──────────────────────────┘  └────────────┘  │
└───────────────┬───────────────────────────────┘
                │ HTTPS（3 个 host，共用 DigiCert G2 根证书）
     ┌──────────┼──────────┐
     ▼          ▼          ▼
 DeepSeek   Moonshot    Kimi Code
 /balance   /balance    /usages
```

**为什么直连可行（约束核对）：**

| 约束 | 评估 |
|---|---|
| TLS 内存峰值 | 单次握手约 40–60 KB heap，ESP32-S3 有约 300 KB 可用，**串行请求**（一次只连一个 host）无压力 |
| 多证书 | 实测三家证书链全部收敛到 DigiCert Global Root G2（有效期至 2038-01），固件只内嵌这一个根证书 |
| JSON 大小 | 最大 ~1 KB，ArduinoJson 直接解析即可，无需流式 |
| 密钥风险 | 三个 Key 均为低权限业务 Key（不能管理账户/读组织数据），泄漏最坏结果是额度被刷，可接受 |
| 并发 | 无，轮询串行执行 |

---

## 5. 数据模型

设备端统一的数据结构（RAM 缓存 + NVS 持久化）：

```cpp
struct ProviderData {
  char     id[16];          // "deepseek" / "kimi" / "kimicode"
  bool     ok;              // 最近一次查询是否成功
  int      httpCode;        // 最近 HTTP 状态码（调试用）
  uint32_t updatedAt;       // 最近成功更新的 epoch 秒
  // 余额类（deepseek / kimi 用）
  float    balance;         // 主余额
  float    balanceSub1;     // 代金券/赠送
  float    balanceSub2;     // 现金/充值
  char     currency[4];     // "CNY"
  bool     accountOk;       // deepseek is_available
  // 用量类（kimicode 用）
  int      pct5h;           // 5h 窗口已用 %（-1 = 未知）
  int      pctWeek;         // 周配额已用 %
  int      pctMonth;        // 月度已用 %
  uint32_t reset5hAt;       // 5h 重置时间
  uint32_t resetWeekAt;     // 周重置时间
  int      sessActive, sessMax;
};
```

持久化策略：每次成功更新写入 NVS，断电重启后立即显示上次数据（标注"更新于"时间），避免开机白屏。实现见 `src/providers/providers.h`（BalanceData/KimiCodeData）与 `src/config/data_store.cpp`。

---

## 6. 固件设计

### 6.1 技术栈

- 框架：**Arduino-ESP32 (PlatformIO)**
- 显示：**TFT_eSPI**
- JSON：**ArduinoJson v7**
- 配网：**WiFiManager**（首次开机起热点，手机填 WiFi + 三个 API Key）
- HTTPS：**WiFiClientSecure + HTTPClient**
- 时间：**configTime() + NTP**（UTC+8）

### 6.2 模块划分

实际代码结构见上文「代码结构」。模块职责与本文档章节对应：轮询调度 §6.4、JSON 解析 §6.5、HTTPS §6.6、配置存储 §6.7、Web 管理 §7、UI §8。

### 6.3 主状态机

```
        ┌──────────────┐
        │  BOOT        │ 读 NVS 上次数据 → 立即上屏
        └──────┬───────┘
               ▼
        ┌──────────────┐  配网超时无保存凭证
        │  WIFI_CONNECT │────────────────▶ AP 配网模式(WiFiManager)
        └──────┬───────┘
               ▼
        ┌──────────────┐
        │  NTP_SYNC    │（失败不阻塞，时间戳显示"--"）
        └──────┬───────┘
               ▼
   ┌───────────▼────────────┐         ┌──────────────┐
   │  IDLE / DISPLAY         │ 到点触发 │  FETCH×3 串行 │
   │  （轮播显示+按键翻页）   │────────▶│  更新缓存→重绘 │
   └───────────▲────────────┘         └──────┬───────┘
               │        全部失败连续 N 次      │
               └──────────────────────────────┘
                       （标红、保留旧数据、指数退避）
```

### 6.4 轮询调度

| 数据源 | 默认间隔 | 理由 |
|---|---|---|
| Kimi Code 用量 | 5 min | 5h 窗口变化快 |
| DeepSeek 余额 | 5 min | 准实时 |
| Kimi 开放平台余额 | 30 min | 官方次日 7:00 才更新账单，频繁查无意义 |

实现要点（`src/main.cpp`）：

- 三个请求**串行**执行，间隔 2 秒（拆片穿插 Web 请求处理），避免 TLS 握手内存叠加；
- 每个请求超时 10 s，失败即跳过该家，不影响其他家；
- 连续失败退避：间隔 ×2，上限 30 min；恢复成功后重置；
- WiFi 断开时整轮跳过，先重连；
- PollTask 的启用开关/间隔指向 cfg 实时求值，Web 管理页保存后 `schedulerKickAll()` 2s 内重排，无需重启。

### 6.5 JSON 解析策略（容错优先）

Kimi Code 接口未文档化，解析必须**逐字段判空**，任一字段缺失只影响对应显示位：

```cpp
// ArduinoJson 示例（Kimi Code）
JsonDocument doc;
DeserializationError err = deserializeJson(doc, body);
if (err) { d.ok = false; return; }

JsonArray usages = doc["usages"].as<JsonArray>();
d.pct5h = d.pctWeek = d.pctMonth = -1;        // -1 = 未知
for (JsonObject u : usages) {
  const char* w = u["window"] | "";
  int pct = u["percentUsed"] | -1;
  if      (!strcmp(w, "5h"))   { d.pct5h = pct; d.reset5hAt = u["resetAt"] | 0; }
  else if (!strcmp(w, "week")) { d.pctWeek = pct; d.resetWeekAt = u["resetAt"] | 0; }
  else if (!strcmp(w, "month")){ d.pctMonth = pct; }
}
d.ok = true;
```

> 注：以上为设计示例；2026-08-29 实际校准后的真实响应结构与解析实现见 `src/providers/provider_kimicode.cpp` 与附录 A。

DeepSeek 注意金额为字符串：`float v = atof(info["total_balance"] | "0");`，且需遍历 `balance_infos` 取 `currency=="CNY"` 的项（没有则取第 0 项）。

### 6.6 HTTPS 客户端要点

```cpp
WiFiClientSecure client;
client.setCACert(ROOT_CA);              // 三家共用 DigiCert Global Root G2
HTTPClient http;
http.begin(client, "https://api.deepseek.com/user/balance");
http.addHeader("Authorization", "Bearer " + key);
http.setTimeout(10000);
int code = http.GET();
```

- 实测三家的证书链全部收敛到 **DigiCert Global Root G2**（有效期至 2038-01），固件只内嵌这一个根证书（`src/providers/api_client.cpp`）；
- 证书有过期年限，**必须配 OTA** 以便将来更新（M5）；
- 省事替代方案：`client.setInsecure()` 跳过证书校验——在只读余额场景下风险可接受，但仍推荐正经 CA 校验。

### 6.7 配置与密钥存储（概述）

设备的 WiFi 凭证与三个 API Key 全部通过设备自带的 Web 界面录入与维护，固件二进制中不含任何 Key。完整的两阶段 Web 管理方案（AP 配网门户 + 局域网管理页）见 **第 7 章**。

存储与加密底线：Key 写入 NVS 命名空间 `cfg`；Flash Encryption + Secure Boot 留待 M6；长按 BOOT 键五秒擦除 NVS 回配网模式。

### 6.8 错误处理矩阵

| 情况 | 界面表现 | 后台行为 |
|---|---|---|
| 401 / 403 | 该家页面红色"Key 失效" | 停止轮询该家，避免被封（管理页保存新 Key 即恢复） |
| 429 | 保留旧数据 | 退避 ×2 |
| 5xx / 超时 | 保留旧数据，角标灰色"更新于 xx:xx" | 正常下轮重试 |
| JSON 解析失败 | 该家显示 `?` | 串口输出原始 body 供调试 |
| DeepSeek `is_available=false` | 余额数字红色闪烁 | — |
| 余额低于阈值（可配置，默认 ¥5） | 黄色高亮 | — |
| Kimi Code 5h 剩余 ≤15% / 周剩余 ≤20% | 进度条红色 | — |

### 6.9 时间同步

- NTP 用于：界面"更新于 HH:MM"、Kimi Code 重置倒计时（`resetAt - now`）；
- NTP 不可用时降级为只显示相对时间（"3 分钟前"，用 millis() 推算）。

### 6.10 OTA

计划启用 ArduinoOTA（mDNS + 密码），原因：根 CA 证书会过期、Kimi Code 未文档化接口可能变动，都需要不拆壳升级固件的能力。（M5）

---

## 7. 配置门户与 Web 管理

设备提供 Web 服务用于配置与维护，采用**两阶段模式**：首次/重置时的 AP 配网门户（Captive Portal）+ 日常运行时局域网内常开的管理页。全程无需接电脑、无需重新烧录。

### 7.1 生命周期总览

```
开箱/重置
   │
   ▼
┌─────────────────────┐   保存成功    ┌──────────────────────────┐
│ 阶段一：AP 配网门户   │────────────▶│ 阶段二：正常工作           │
│ 热点 AI-Meter-Setup  │             │  · 轮询显示（主功能）       │
│ 手机连热点→自动弹页  │             │  · 局域网 Web 管理页常开    │
│ 填 WiFi + 3 个 Key   │             │    http://aimeter.local   │
└─────────────────────┘             └──────────┬───────────────┘
        ▲                                      │
        └────── 长按 BOOT 键 5s / 管理页"重配WiFi" ──┘
```

### 7.2 阶段一：AP 配网门户（Captive Portal）

| 项 | 设计 |
|---|---|
| 触发条件 | 首次开机无配置；长按 BOOT 键 5 秒；管理页点"重配 WiFi"（置 `portal_req` flag，Keys 保留预填） |
| 热点 | SSID `AI-Meter-Setup`，**随机 8 位密码（屏幕直接显示）**——`esp_random()` 生成、去易混字符(0/o/1/l)，每次进门户都换新 |
| 入口 | 手机/电脑连热点后自动弹出配置页（Captive Portal 探测劫持），或手动访问 `192.168.4.1` |
| 实现 | WiFiManager 库 + 自定义参数字段（`src/net/setup_portal.cpp`） |

配置页字段清单：

| 字段 | 必填 | 说明 |
|---|---|---|
| WiFi SSID / 密码 | ✅ | WiFiManager 原生功能 |
| DeepSeek API Key | 可留空 | `sk-...`，platform.deepseek.com 创建 |
| Kimi 开放平台 Key | 可留空 | `sk-...`，platform.moonshot.cn 创建 |
| Kimi Code API Key | 可留空 | `sk-kimi-...`，kimi.com/code 控制台创建（实测 72 字符，输入框长度须 ≥128，曾按 64 截断导致 401） |
| 管理页访问密码 | 可留空 | 阶段二 Web 管理页的登录密码（留空=免密） |
| 余额预警阈值（¥） | 可留空 | 默认 5.00，低于即黄色高亮 |
| 显示风格 | 可留空 | Cyberpunk HUD / CRT 扫描线 |

留空某家 Key = 该家页面显示"未配置"，不影响其他家。保存后写入 NVS → 关闭热点 → 重启进入阶段二。

### 7.3 阶段二：局域网 Web 管理页（常开）

> ✅ 已于 M2.5（2026-08-30）实现，见 `src/net/web_admin.cpp`。

正常轮询工作期间，设备在局域网内提供轻量 Web 管理服务：

| 项 | 设计 |
|---|---|
| 地址 | `http://aimeter.local`（mDNS，主机名可改）或 `http://<设备IP>`；IP 在屏幕页脚小字常显 |
| 访问控制 | Basic Auth（用户名 `admin`，密码配网时设置；留空=免密）；天然只限局域网可达 |
| 技术选型 | core 自带同步 `WebServer`（页面极简、QPS≈0）；HTML 全部 PROGMEM 分段发送避免大 String 堆分配 |

**页面功能：**

1. **状态总览（只读）**：三家最近数据/HTTP 状态/更新时间、WiFi 信号、运行时长、空闲堆——排查问题不用盯小屏幕；
2. **修改配置**：三个 Key、启用开关、轮询间隔、阈值、显示风格、管理密码、主机名；**Key 输入框一律不回显**（password 框 + 脱敏 placeholder，留空=保持原值），防止同局域网的人打开页面直接看到 Key；
3. **操作**：立即刷新全部数据、重新配网（回阶段一，Keys 保留）、重启设备。

**不做**：多用户、HTTPS 自签、公网穿透。局域网密码 + Key 不回显已匹配"家里桌面摆件"的威胁模型。

### 7.4 Web 服务与主循环的调度

- Web 请求处理与对外 TLS 轮询在 `loop()` 中**顺序执行**，互不并发——不引入额外的 FreeRTOS 任务；TLS 轮询最长阻塞 ~10s，期间浏览器请求在 TCP 层排队可接受，请求间隔已拆片穿插 `handleClient()`；
- 管理页提交新 Key 后**立即生效**：`schedulerKickAll()` 2s 内用新配置重排全部轮询任务，无需重启（顺带修复"401 停轮后改 Key 必须重启"）；
- 修改 WiFi 凭证是例外：保存后必须重启（WiFi 协议栈重连代价大于重启）。

### 7.5 安全设计（本章相关部分）

| 风险 | 缓解 |
|---|---|
| 配网热点被蹭入 | 随机 8 位密码屏幕显示（不接触设备无法获知）；保存成功即关热点 |
| 同局域网窥探 Key | 页面不回显 Key；管理页可设密码 |
| 密码遗忘 | 长按 BOOT 键 5s 物理擦除全部配置，回配网门户重设 |
| 设备被拿到不可信网络 | Flash Encryption + Secure Boot（M6，见 §9）；Web 页无公网暴露面 |
| CSRF 等 Web 攻击 | 家庭局域网场景威胁极低，不做专门防护 |

---

## 8. UI 设计

已实现为 Cyberpunk HUD 风格（`src/ui/display.cpp`），横屏 320×170 三页轮播 + 页脚（时间|页码|电量|IP），8s 自动翻页、手动翻页暂停 15s；CRT 扫描线风格为可选叠加层（`cfg.style`）。

### 8.1 页面内容

- **DeepSeek / Kimi 余额页**：大号余额数字（霓虹光晕）、余额条（满格=2×阈值，中点 THR 刻度=预警阈值）、低于阈值右上角红色 `!! LOW`、API 状态 + "更新于 xx 前"；
- **Kimi Code 用量页**：5h 窗口与配额双进度条 + 百分比、重置倒计时、会员档位；
- **告警配色**：进度条 <60% 绿，60–80% 黄，>80%（或触发 §6.8 阈值）红。

### 8.2 初始设计稿（1.9" 竖屏 ASCII 示意）

**页 1：DeepSeek 余额**
```
┌─────────────────────┐
│ DeepSeek        🟢  │  ← 状态灯：绿正常/黄低余额/红失败
│                     │
│   ¥ 4.93            │  ← 主数字（大号字体）
│                     │
│ 充值 ¥4.93 赠送 ¥0  │
│                     │
│ 更新于 14:32   1/3  │  ← 页脚
└─────────────────────┘
```

**页 2：Kimi 开放平台余额**
```
┌─────────────────────┐
│ Kimi API        🟢  │
│   ¥ 49.59           │
│ 现金 ¥3.00 券 ¥46.59│
│ ※ 账单次日7点更新   │
│ 更新于 14:30   2/3  │
└─────────────────────┘
```

**页 3：Kimi Code 用量**
```
┌─────────────────────┐
│ Kimi Code  Pro  🟢  │
│ 5h窗口 ▓▓▓░░░░ 37%  │  ← 进度条，重置倒计时
│   重置 1h23m        │
│ 周配额 ▓▓▓▓▓░ 62%  │
│   重置 3天4h        │
│ 月度   ▓▓▓▓░░ 41%  │
│ 会话 1/20  加油¥12  │
│ 更新于 14:32   3/3  │
└─────────────────────┘
```

---

## 9. 安全设计

| 风险 | 缓解 |
|---|---|
| Key 烧在固件里被反编译提取 | Key 不硬编码，一律配网时录入 NVS；固件二进制不含任何 Key |
| 拆机读 flash | Flash Encryption + Secure Boot（M6 待做） |
| Key 权限滥用 | 三个 Key 均为只读+推理级权限，不能改账户设置；DeepSeek/Kimi 控制台可随时吊销重置 |
| TLS 中间人 | 默认 CA 校验（DigiCert G2）；`setInsecure()` 仅作为可配置降级项 |
| 配网热点被蹭 | 随机 8 位密码屏幕显示（§7.2）；配网完成即关闭 |

---

## 10. 功耗与运行策略

以 T-Display-S3（ESP32-S3 + 1.9" ST7789）估算：

| 模式 | 行为 | 功耗（估） | 1000mAh 续航 |
|---|---|---|---|
| 屏常亮 | 屏常亮，按 §6.4 轮询，Web 管理页可用 | ~180–250 mA（SoC/WiFi ~100–150 + 背光 ~40–80） | 4–5 h |
| **超时息屏（电池默认，已实现）** | 无操作 60s 关背光、按键唤醒；SoC 照跑轮询 + Web 管理页 | ~80–120 mA | **8–12 h** |
| 深睡占空比（可选，本期不做） | 15 min 唤醒一次拉数据后深睡 | 平均 <10 mA（T-Display-S3 板级深睡电流偏大，数 mA 级） | 数天 |

策略要点：

1. **USB 供电场景**：常亮即可，无需任何节能逻辑；
2. **电池场景**：默认超时息屏（低电 30s/临界 15s）——轮询和 Web 管理页**不中断**，只是背光关了，按键即亮；这是"监视器常在线"与"电池续航"的折中；
3. **深睡占空比与 Web 管理页互斥**：深睡时设备不在线，浏览器打不开管理页，且 WiFi 重连 + TLS 握手每次都要重来。本期选"常在线"，深睡版留作未来分支；
4. 电量显示与低电保护见 §3.2。

---

## 11. 已知时延与口径说明（界面如实呈现）

1. **Kimi 开放平台余额**：官方账单次日 7:00 更新，显示值可能滞后一天 → 页面固定加注释；
2. **Kimi Code**：只有百分比无绝对 token 数；主配额重置周期约 1 天（实测）；
3. **DeepSeek**：`granted_balance`（赠送）通常有有效期，到期余额会跳变，属正常现象；
4. 所有页面均显示"更新于"时间，数据超过 2 个轮询周期未刷新时角标变灰。

---

## 12. 测试计划

| 阶段 | 内容 |
|---|---|
| 桌面联调 | 电脑 curl 抓三家真实响应 → 固化解析字段（尤其 Kimi Code）✅ 2026-08-29 |
| 单元测试 | 用抓包样本喂解析函数：正常/缺字段/多余字段/字符串金额 |
| 异常注入 | 拔 WiFi、填错 Key（401）、DNS 污染模拟超时 |
| 长稳测试 | 连续运行 72 h，观察 heap 泄漏（TLS 反复握手是泄漏高发区）、看门狗复位次数 |
| 断电恢复 | 运行中断电 → 重启后应显示 NVS 缓存数据 |

---

## 13. 开发里程碑

| 里程碑 | 内容 | 状态 |
|---|---|---|
| **M1** | **ESP32-C3-DevKitM-1：WiFi 管理与配置模块**——WiFiManager 配网门户 + NVS 配置存储 + BOOT 键(GPIO9)擦除 + RGB LED/串口状态输出 | ✅ 2026-08-29 |
| **M2** | DeepSeek + Kimi 余额两家联通（硬件串口验证通过）。`api_client.cpp`（HTTPS+Bearer+DigiCert G2+10s 超时）、provider×3、轮询调度器（串行 2s 间隔，指数退避上限 30min，401/403 停轮）、NTP(UTC+8)。踩坑：WiFiManager 输入框 64 字符截断 72 字符的 Kimi Code Key→401，已改 128 并 trim | ✅ 2026-08-29 |
| **M3** | Kimi Code 用量联通——随 M2 一起完成校准与验证（`usage` 主配额 + `limits[0]` 5h 窗口） | ✅ 2026-08-29 |
| **M4** | **T-Display-S3 屏幕接入**——迁移至 `lilygo-t-display-s3`（8 位并行屏 + GPIO15 供电使能 + OPI PSRAM 修复）。UI：三页轮播、大数字余额 + 进度条、告警、页脚 时间\|页码\|电量\|IP。电量：GPIO4 分压 ADC（×2），>4300mV 判未接电池；<3.4V 红色告警、<3.3V 只显示充电提示。电池模式 60s 超时息屏（低电 30s/临界 15s），USB 供电常亮。NVS 缓存三家数据开机即上屏。**配网热点改随机 8 位密码并屏幕显示** | ✅ 2026-08-30 |
| **M2.5** | **局域网 Web 管理页**（§7.3）：在线改任意配置免擦除——启用/停用、轮询间隔 60~3600s、阈值、显示风格（HUD/CRT）、管理密码、主机名；Basic Auth；"重配WiFi"按钮（`portal_req` flag，Keys 预填）。同步 WebServer + PROGMEM 分段；PollTask 改 cfg 指针实时求值 + `schedulerKickAll()`；`status_fmt` 模块下沉屏幕格式化 helpers 供网页复用；老 NVS 数据零迁移 | ✅ 2026-08-30 |
| M5 | 错误处理矩阵 + 退避完善 + 72h 长稳 + OTA | 待做 |
| M6 | Flash 加密 + 外壳/支架（可选 3D 打印，`case/` 目录） | 待做 |

---

## 14. 风险登记册

| # | 风险 | 概率 | 影响 | 应对 |
|---|---|---|---|---|
| R1 | Kimi Code `/v1/usages` 未文档化，官方变更或关闭 | 中 | 该家失效 | 解析容错 + OTA 快速跟进；社区工具跟进快可参考 |
| R2 | 根 CA 证书过期导致 HTTPS 失败 | 低（2038 前） | 对应家查询失败 | OTA 更新证书；界面对证书错误单独提示 |
| R3 | API Key 被吊销/过期 | 低 | 401 | 界面明确提示"Key 失效"，管理页/配网模式可重录 |
| R4 | Kimi 余额日级延迟造成误解 | — | 体验 | 界面固定注释 + "更新于"时间 |
| R5 | 长时间运行 heap 碎片/泄漏 | 中 | 死机重启 | 请求串行化、String 最小化、看门狗兜底 |
| R6 | T-Display-S3 充电电流 ~0.5–0.6A 不可调，配过小电池（<600mAh）超 1C 有安全隐患；JST 电池线序市售不统一，插反烧板 | 中 | 硬件损坏/安全 | §3.2 已规定容量下限 ≥600mAh（推荐 1000mAh）；装机前万用表核对极性 |

---

## 附录 A：开发校准记录

在电脑执行以下三条命令抓真实响应校准解析代码。

**Windows（cmd 或 PowerShell 均可；注意 PowerShell 里必须写 `curl.exe`，单写 `curl` 会被别名劫持成 Invoke-WebRequest）**，把 `sk-xxx` 换成真实 Key：

```bat
curl.exe -s https://api.deepseek.com/user/balance -H "Authorization: Bearer sk-xxx"

curl.exe -s https://api.moonshot.cn/v1/users/me/balance -H "Authorization: Bearer sk-xxx"

curl.exe -s https://api.kimi.com/coding/v1/usages -H "Authorization: Bearer sk-kimi-xxx"
```

想保存到文件就在每条末尾追加 ` -o deepseek.json` 等文件名。

### ✅ 校准结果（2026-08-29，真实响应摘要）

- **DeepSeek**：`{"is_available":true,"balance_infos":[{"currency":"CNY","total_balance":"16.95","granted_balance":"0.00","topped_up_balance":"16.95"}]}` —— 金额是**字符串**，遍历 `balance_infos` 取 `currency=="CNY"` 项。
- **Kimi 开放平台**：`{"code":0,"data":{"available_balance":0,"voucher_balance":0,"cash_balance":0},"scode":"0x0","status":true}` —— 余额是**数字**，取 `data.available_balance`。
- **Kimi Code**：`usage{limit,used,remaining,resetTime≈+1天}` + `limits[0]`（`window.duration=300 TIME_UNIT_MINUTE` = **5 小时窗口**，`detail{limit,used,remaining,resetTime}`）+ `boosterWallet` 等；数值均为**字符串**。主配额重置周期约 1 天，5h 窗口与官方"每 5 小时重置"一致。
- **TLS 证书链**：三家全部收敛到 **DigiCert Global Root G2**（有效期至 2038-01）——固件只需内嵌这一个根证书（见 `src/providers/api_client.cpp`）。

## 附录 B：PlatformIO 依赖

见 `platformio.ini`（env `lilygo-t-display-s3`）：espressif32@6.9.0 + WiFiManager ^2.0.17 + ArduinoJson ^7.3.1 + TFT_eSPI ^2.5.43；TFT 引脚配置全部在 build_flags。历史 C3 无屏环境以注释形式存档于文件末尾。
