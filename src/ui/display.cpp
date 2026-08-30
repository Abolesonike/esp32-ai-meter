#include "display.h"
#include "../config/config_store.h"
#include "../providers/providers.h"
#include "status_fmt.h"     // nowStr/ageStr/resetStr（M2.5 下沉，Web 管理页共用）
#include <WiFi.h>
#include <time.h>
#include <TFT_eSPI.h>
#include <esp_adc_cal.h>

// ============================================================
// LilyGo T-Display-S3 屏幕层：1.9" ST7789 170×320（8 位并行 8080）
// 引脚配置在 platformio.ini（等价官方 Setup206_LilyGo_T_Display_S3.h）：
//   CS=6 DC=7 RST=5 WR=8 RD=9 D0~D7=39/40/41/42/45/46/47/48，背光 BL=38
// 另有 LCD 电源使能 GPIO15 必须置高（USB 未插时也要亮），见 displayInit()
// UI = 三页全屏卡片轮播（§8+设计稿）：0 DeepSeek(青) / 1 Kimi Open API(粉) / 2 Kimi Code(黄)
// Cyberpunk 2077 HUD：深空黑底，霓虹光晕数字，四角 L 角标，底部渐变线
// 显示风格 cfg.style：0=HUD 纯平（默认） 1=CRT 扫描线（全屏叠加隔行暗线）
// 电池电压 GPIO4（分压 1:1，读数×2），3.5V≈0% / 4.2V≈100%（§3.4）
// ============================================================

#define PIN_POWER_ON   15
#define PIN_BAT_VOLT   4
#define PIN_BTN_BOOT   0    // BOOT 键：短按下一页 / 长按 5s 擦配置
#define PIN_BTN_AUX    14   // 第二个键：上一页

#define SCREEN_TIMEOUT_MS    60000UL   // 电池模式 60s 无操作关背光（§10）
#define LOWBAT_TIMEOUT_MS    30000UL
#define CRIT_TIMEOUT_MS      15000UL
#define CAROUSEL_MS          5000UL    // 自动轮播间隔（设计稿：5s）
#define CAROUSEL_HOLD_MS     15000UL   // 手动翻页后暂停自动轮播
#define MSG_DURATION_MS      3000UL
#define BAT_SAMPLE_MS        5000UL
#define DEBOUNCE_MS          30
#define RESET_HOLD_MS        5000UL    // 长按擦配置阈值

// ---- 横屏布局（rotation 1/3 → 320×170）----
#define SCR_W 320
#define SCR_H 170
#define HEADER_H 26

// ---- Cyberpunk 2077 HUD 配色（设计稿：深空黑底 + 三家霓虹主色）----
static const uint16_t C_BG    = 0x0841;   // 深空黑 #0a0a0f
static const uint16_t C_PANEL = 0x18E3;   // 卡片底 / 条槽
static const uint16_t C_FG    = 0xFFFF;   // 主文字白
static const uint16_t C_DIM   = 0x62F3;   // 次要文字暗青
static const uint16_t C_SEP   = 0x39E7;   // 分隔线 / 指示点灰
static const uint16_t C_OFF   = 0xD00A;   // 错误红 OFFLINE / 低电
static const uint16_t C_SCAN  = 0x0420;   // CRT 扫描线：比底色稍暗的蓝灰（#050508）

// 显示风格（cfg.style）：0=Cyberpunk HUD 纯平 / 1=CRT 扫描线（全屏叠加隔行暗线）
#define STYLE_HUD 0
#define STYLE_CRT 1

// 三家主题色（设计稿映射：#fcee0a 黄 / #ff2a6d 粉 / #05d9e8 青）
static const uint16_t C_KC    = 0xFF61;   // Kimi Code 霓虹黄
static const uint16_t C_KI    = 0xF94D;   // Kimi Open API 霓虹粉
static const uint16_t C_DS    = 0x0EDC;   // DeepSeek 霓虹青

static TFT_eSPI tft;

// ---- UI 状态 ----
static uint8_t  page = 0;                       // 0/1/2
static bool     msgActive = false;
static String   msgL1, msgL2;
static unsigned long msgUntilMs = 0;
static unsigned long lastInteractionMs = 0;     // 按键/主动刷新时间，息屏判断
static unsigned long lastCarouselMs = 0;
static unsigned long carouselHoldUntilMs = 0;   // 手动翻页后的自动轮播暂停截止
static bool     backlightOn = true;
static bool     factoryResetReq = false;
static uint16_t lastMinute = 0;

// ---- 电池 ----
static esp_adc_cal_characteristics_t s_adc;
static uint32_t s_batMv = 0;                    // 最近一次有效读数
static bool     s_batPresent = false;
static unsigned long s_lastBatMs = 0;
static bool     s_critWarnShown = false;

// ---------------------------------------------------------------
// 电池
// ---------------------------------------------------------------
static void batteryInit() {
    analogSetPinAttenuation(PIN_BAT_VOLT, ADC_11db);
    pinMode(PIN_BAT_VOLT, INPUT);
    esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_12, ADC_WIDTH_BIT_12, 1100, &s_adc);
}

static void batterySample() {
    uint32_t raw = analogRead(PIN_BAT_VOLT);
    uint32_t mv  = esp_adc_cal_raw_to_voltage(raw, &s_adc) * 2;   // 分压 1:1 → ×2
    // >4300mV 视为未接电池（官方例程口径：读到 TP4056 充电电压）；<2500 视为异常
    if (mv > 4300 || mv < 2500) { s_batPresent = false; return; }
    s_batPresent = true;
    s_batMv = mv;
}

static int pctFromMv(uint32_t mv) {              // 粗略映射（无库仑计，§3.4）
    if (mv <= 3500) return 0;
    if (mv >= 4200) return 100;
    return (int)((mv - 3500) * 100 / 700);
}

static bool lowBat()  { return s_batPresent && s_batMv < 3400; }   // §3.4 低电告警
static bool critBat() { return s_batPresent && s_batMv < 3300; }   // §3.4 主动关机提示
// 是否处于"电池放电"场景：未接电池或充电中（电压偏高）都视为 USB 常亮，不启用息屏
static bool batteryScenario() { return s_batPresent && s_batMv < 4150; }

// ---------------------------------------------------------------
// 时间/格式化辅助已下沉至 status_fmt（nowStr/ageStr/resetStr），Web 管理页复用
// ---------------------------------------------------------------

// ---------------------------------------------------------------
// 基础绘制（Cyberpunk 2077 HUD 元素）
// ---------------------------------------------------------------
static uint16_t half(uint16_t c) { return (c >> 1) & 0x7BEF; }         // 半亮度（光晕/渐变）

// CRT 扫描线叠加：隔行画一条比底色稍暗的横线，模拟显像管行扫描暗缝。
// 必须在页面内容全部画完后调用（线条压过文字/图标才像真实扫描线）。
static void drawScanlines() {
    for (int y = 1; y < SCR_H; y += 2)
        tft.drawFastHLine(0, y, SCR_W, C_SCAN);
}

// 每个全屏画面的收尾钩子：按 cfg.style 叠加风格特效
static void styleOverlay() {
    if (cfg.style == STYLE_CRT) drawScanlines();
}

static uint16_t lerpC(uint16_t a, uint16_t b, int t, int m) {           // 渐变插值
    int ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
    int br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
    int r = ar + ((br - ar) * t) / m, g = ag + ((bg - ag) * t) / m, bl = ab + ((bb - ab) * t) / m;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

// 光晕文字：四周偏移 1px 画半亮 + 中心主色（x=水平居中点，y=文字顶部）
static void glowCentre(const String& s, int x, int y, int font, uint16_t col, uint16_t bg) {
    uint16_t g = half(col);
    tft.setTextColor(g, bg);
    tft.drawCentreString(s, x - 1, y, font);
    tft.drawCentreString(s, x + 1, y, font);
    tft.drawCentreString(s, x, y - 1, font);
    tft.drawCentreString(s, x, y + 1, font);
    tft.setTextColor(col, bg);
    tft.drawCentreString(s, x, y, font);
}

// 直角进度条：槽 + 主题色填充 + 顶部 1px 白色高光（霓虹感）
static void drawBar(int x, int y, int w, int h, int pct, uint16_t col) {
    tft.fillRect(x, y, w, h, C_PANEL);
    tft.drawRect(x, y, w, h, C_SEP);
    if (pct >= 0) {
        int fw = (pct * (w - 2)) / 100;
        if (fw > 0) {
            tft.fillRect(x + 1, y + 1, fw, h - 2, col);
            tft.fillRect(x + 1, y + 1, fw, 1, C_FG);   // 顶部高光
        }
    }
}

// L 型角标（2px），q 表示角点朝向：0=左上 1=右上 2=左下 3=右下
// cx,cy 为角点所在像素（必须在屏内）：横线沿顶边延伸、竖线沿侧边延伸，
// 2px 粗细全部朝卡片内侧画，保证右/下边缘不越出屏幕
static void cornerL(int cx, int cy, int len, uint16_t col, int q) {
    switch (q) {
        case 0:  // ┌ 横右 + 竖下
            tft.drawFastHLine(cx, cy, len, col);
            tft.drawFastHLine(cx, cy + 1, len, col);
            tft.drawFastVLine(cx, cy, len, col);
            tft.drawFastVLine(cx + 1, cy, len, col);
            break;
        case 1:  // ┐ 横左 + 竖下（竖线在 cx / cx-1）
            tft.drawFastHLine(cx - len + 1, cy, len, col);
            tft.drawFastHLine(cx - len + 1, cy + 1, len, col);
            tft.drawFastVLine(cx, cy, len, col);
            tft.drawFastVLine(cx - 1, cy, len, col);
            break;
        case 2:  // └ 横右 + 竖上（横线在 cy / cy-1）
            tft.drawFastHLine(cx, cy, len, col);
            tft.drawFastHLine(cx, cy - 1, len, col);
            tft.drawFastVLine(cx, cy - len + 1, len, col);
            tft.drawFastVLine(cx + 1, cy - len + 1, len, col);
            break;
        default: // ┘ 横左 + 竖上（横线在 cy / cy-1，竖线在 cx / cx-1）
            tft.drawFastHLine(cx - len + 1, cy, len, col);
            tft.drawFastHLine(cx - len + 1, cy - 1, len, col);
            tft.drawFastVLine(cx, cy - len + 1, len, col);
            tft.drawFastVLine(cx - 1, cy - len + 1, len, col);
            break;
    }
}

// 卡片四角 L 型装饰框（Cyberpunk 角标边框）
static void cardCorners(int x, int y, int w, int h, int len, uint16_t col) {
    cornerL(x, y, len, col, 0);               // 左上 (0,0)
    cornerL(x + w - 1, y, len, col, 1);       // 右上 (319,0)
    cornerL(x, y + h - 1, len, col, 2);       // 左下 (0,169)
    cornerL(x + w - 1, y + h - 1, len, col, 3); // 右下 (319,169)
}

// 底部渐变装饰线（左暗→右亮，2px）
static void gradLine(int x, int y, int w, uint16_t col) {
    int segs = 8, sw = w / segs;
    for (int i = 0; i < segs; i++)
        tft.fillRect(x + i * sw, y, sw, 2, lerpC(half(col), col, i, segs - 1));
}

// 小菱形图标（HUD 徽标）
static void diamond(int cx, int cy, uint16_t col) {
    tft.drawPixel(cx, cy - 2, col);
    tft.drawPixel(cx - 1, cy - 1, col); tft.drawPixel(cx, cy - 1, col); tft.drawPixel(cx + 1, cy - 1, col);
    tft.drawPixel(cx - 2, cy, col); tft.drawPixel(cx - 1, cy, col); tft.drawPixel(cx, cy, col);
    tft.drawPixel(cx + 1, cy, col); tft.drawPixel(cx + 2, cy, col);
    tft.drawPixel(cx - 1, cy + 1, col); tft.drawPixel(cx, cy + 1, col); tft.drawPixel(cx + 1, cy + 1, col);
    tft.drawPixel(cx, cy + 2, col);
}

// 电池小图标：外框 + 正极帽，按百分比填充
static void drawBatIcon(int x, int y, int pct, uint16_t col) {
    tft.drawRect(x, y, 12, 7, col);
    tft.fillRect(x + 12, y + 2, 2, 3, col);
    int fw = (pct * 8) / 100;                // 内部 8px 宽
    if (fw > 0) tft.fillRect(x + 1, y + 1, fw, 5, col);
}

// 顶部状态栏：左=◇标签，中=三点指示器（当前卡亮），右=副标题；底部分隔线
static void drawHeader(const char* tag, const char* right, uint16_t col) {
    tft.fillRect(0, 0, SCR_W, HEADER_H, C_BG);
    tft.drawFastHLine(0, HEADER_H - 1, SCR_W, C_SEP);
    diamond(9, 12, col);
    tft.setTextColor(col, C_BG); tft.setTextFont(1);
    tft.setCursor(17, 9);
    tft.print(tag);
    for (int i = 0; i < 3; i++)                                   // 三点指示器
        tft.fillCircle(SCR_W / 2 - 10 + i * 10, 12, 2, ((int)page == i) ? col : C_SEP);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawRightString(right, SCR_W - 6, 9, 1);
}

// 底部信息条：左=时间，右=电量(图标+%) | 页序
static void drawMeta() {
    tft.setTextColor(C_DIM, C_BG); tft.setTextFont(1);
    tft.setCursor(16, 158);
    tft.print(nowStr());
    String pg = "0" + String(page + 1) + "/3";
    int x = SCR_W - 16 - tft.textWidth(pg);
    tft.drawRightString(pg, SCR_W - 16, 158, 1);
    x -= 10;
    if (s_batPresent) {
        int pct = pctFromMv(s_batMv);
        uint16_t bc = lowBat() ? C_OFF : C_FG;
        drawBatIcon(x - 14, 159, pct, bc);
        x -= 22;
        tft.setTextColor(bc, C_BG);
        tft.drawRightString(String(pct) + "%", x, 158, 1);
    } else {
        tft.setTextColor(C_DIM, C_BG);
        tft.drawRightString("USB", x, 158, 1);
    }
}

// ---------------------------------------------------------------
// 三页全屏卡片（Cyberpunk HUD）
// ---------------------------------------------------------------
static void drawNoData() {
    tft.setTextColor(C_DIM, C_BG); tft.setTextFont(4);
    tft.drawCentreString("NO DATA", SCR_W / 2, 52, 4);
    tft.setTextColor(C_DIM, C_BG); tft.setTextFont(1);
    tft.drawCentreString("// awaiting first poll", SCR_W / 2, 92, 1);
}

static void drawError(int httpCode, const char* err) {
    tft.setTextColor(C_OFF, C_BG); tft.setTextFont(4);
    tft.drawCentreString("OFFLINE", SCR_W / 2, 48, 4);
    tft.setTextColor(C_DIM, C_BG); tft.setTextFont(1);
    String code = (httpCode > 0) ? ("http " + String(httpCode)) : "network fail";
    tft.drawCentreString(code, SCR_W / 2, 86, 1);
    if (err && err[0]) tft.drawCentreString(err, SCR_W / 2, 100, 1);
}

// 余额卡（DeepSeek 青 / Kimi Open API 粉）
static void drawBalancePage(const char* tag, const BalanceData& d, uint16_t col) {
    drawHeader(tag, "BALANCE MONITOR", (d.fetchedAtMs && !d.ok) ? C_OFF : col);

    if (d.fetchedAtMs == 0) { drawNoData(); }
    else if (!d.ok) { drawError(d.httpCode, d.error); }
    else {
        // 小标题
        tft.setTextColor(C_DIM, C_BG); tft.setTextFont(1);
        tft.drawCentreString("[ REMAINING BALANCE // CNY ]", SCR_W / 2, 30, 1);
        // 超大余额数字（霓虹光晕）
        char num[12];
        snprintf(num, sizeof(num), "%.2f", d.balanceCny);
        glowCentre(num, SCR_W / 2, 40, 6, col, C_BG);          // font6 48px
        if (d.balanceCny < cfg.threshold) {                     // 低于阈值：右上角红标
            tft.setTextColor(C_OFF, C_BG); tft.setTextFont(1);
            tft.drawRightString("!! LOW", SCR_W - 10, 42, 1);
        }
        // 余额条：满格=2×阈值（接口只返回余额，无 used/total），中点白刻度=阈值
        int scale = (int)(cfg.threshold * 2.0f);
        int pct   = scale > 0 ? constrain((int)(d.balanceCny * 100 / scale), 0, 100) : 0;
        drawBar(14, 98, SCR_W - 28, 8, pct, col);
        tft.drawFastVLine(SCR_W / 2, 96, 12, C_FG);
        tft.setTextColor(col, C_BG); tft.setTextFont(1);
        tft.setCursor(SCR_W / 2 + 5, 90);
        tft.print("THR");
        // 状态行：● API STATUS: ONLINE（圆点用填充圆绘制）
        tft.setTextColor(C_DIM, C_BG); tft.setTextFont(1);
        String st = "API STATUS: ONLINE";
        tft.drawCentreString(st, SCR_W / 2 + 5, 116, 1);
        tft.fillCircle(SCR_W / 2 - (int)tft.textWidth(st) / 2 - 5, 120, 2, col);
        tft.drawCentreString("updated " + ageStr(d.fetchedAtMs) + " ago", SCR_W / 2, 132, 1);
    }
    drawMeta();
    gradLine(8, SCR_H - 3, SCR_W - 16, col);
    cardCorners(0, 0, SCR_W, SCR_H, 10, half(col));
}

// Kimi Code 卡（霓虹黄）：5 小时窗口 + 订阅周期配额
static void drawKimiCodePage() {
    const KimiCodeData& d = g_kimicode;
    uint16_t col = C_KC;
    drawHeader("KIMI.CODE", "MODERATO // K3", (d.fetchedAtMs && !d.ok) ? C_OFF : col);

    if (d.fetchedAtMs == 0) { drawNoData(); }
    else if (!d.ok) { drawError(d.httpCode, d.error); }
    else {
        // 5 小时窗口
        int p5 = (d.win5hUsed >= 0 && d.win5hLimit > 0) ? d.win5hUsed * 100 / d.win5hLimit : -1;
        tft.setTextColor(C_DIM, C_BG); tft.setTextFont(1);
        tft.setCursor(10, 30); tft.print("5H USAGE");
        tft.drawRightString("LIM " + String(d.win5hLimit), SCR_W - 10, 30, 1);
        glowCentre(p5 >= 0 ? String(p5) + "%" : "--", SCR_W / 2, 40, 4,
                   p5 >= 0 ? col : C_DIM, C_BG);
        drawBar(10, 70, SCR_W - 20, 6, p5, col);
        tft.setTextColor(C_DIM, C_BG);
        tft.drawCentreString("RESET IN " + resetStr(d.win5hReset), SCR_W / 2, 80, 1);

        // 订阅周期配额（usage，约 1 天重置）
        int pQ = (d.usageUsed >= 0 && d.usageLimit > 0) ? d.usageUsed * 100 / d.usageLimit : -1;
        tft.setTextColor(C_DIM, C_BG);
        tft.setCursor(10, 92); tft.print("QUOTA");
        tft.drawRightString("LIM " + String(d.usageLimit), SCR_W - 10, 92, 1);
        glowCentre(pQ >= 0 ? String(pQ) + "%" : "--", SCR_W / 2, 102, 4,
                   pQ >= 0 ? col : C_DIM, C_BG);
        drawBar(10, 132, SCR_W - 20, 6, pQ, col);
        tft.setTextColor(C_DIM, C_BG);
        tft.drawCentreString("RESET IN " + resetStr(d.usageReset), SCR_W / 2, 142, 1);
    }
    drawMeta();
    gradLine(8, SCR_H - 3, SCR_W - 16, col);
    cardCorners(0, 0, SCR_W, SCR_H, 10, half(col));
}

static void drawPage() {
    // 整屏清空再画：各页自绘页眉/内容/信息条/渐变线/角标，杜绝上一页残留
    tft.fillRect(0, 0, SCR_W, SCR_H, C_BG);
    switch (page) {
        case 0: drawBalancePage("DEEPSEEK", g_deepseek, C_DS); break;
        case 1: drawBalancePage("KIMI.API", g_kimi, C_KI); break;
        default: drawKimiCodePage(); break;
    }
    styleOverlay();
}

// ---------------------------------------------------------------
// 按键（消抖 + 按下沿检测）
// ---------------------------------------------------------------
struct Btn {
    int  pin;
    bool pressed;            // 当前确认的按下状态
    unsigned long changedAt; // 上次电平变化的时刻
    unsigned long pressStart;
};

static Btn g_btn[2] = { {PIN_BTN_BOOT, false, 0, 0}, {PIN_BTN_AUX, false, 0, 0} };

// 返回按下事件掩码：bit0=BOOT bit1=AUX（稳定 30ms 后产生）
static int scanButtons(unsigned long now) {
    int ev = 0;
    for (int i = 0; i < 2; i++) {
        bool level = digitalRead(g_btn[i].pin) == LOW;   // 低电平有效
        if (level == g_btn[i].pressed) {
            g_btn[i].changedAt = now;                    // 状态未变，刷新时间基准
            continue;
        }
        if (level) {                                     // 松开→按下
            if (now - g_btn[i].changedAt >= DEBOUNCE_MS) {
                g_btn[i].pressed = true;
                g_btn[i].pressStart = now;
                ev |= (1 << i);
            }
        } else {                                         // 按下→松开
            g_btn[i].pressed = false;
            g_btn[i].changedAt = now;
        }
    }
    return ev;
}

// ---------------------------------------------------------------
// 背光
// ---------------------------------------------------------------
static void setBacklight(bool on) {
    if (backlightOn == on) return;
    backlightOn = on;
    digitalWrite(TFT_BL, on ? HIGH : LOW);
}

// ---------------------------------------------------------------
// 对外接口
// ---------------------------------------------------------------
void displayInit() {
    pinMode(PIN_POWER_ON, OUTPUT);
    digitalWrite(PIN_POWER_ON, HIGH);   // LCD 电源使能：USB 未插也必须，否则黑屏
    tft.begin();                        // 初始化总线 + 背光(TFT_BL) 置高
    tft.setRotation(1);                 // 横屏 320×170（若装反则改 3）
    tft.fillScreen(C_BG);

    pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
    pinMode(PIN_BTN_AUX,  INPUT_PULLUP);
    batteryInit();

    unsigned long now = millis();
    lastInteractionMs = now;
    lastCarouselMs = now;
    lastMinute = now / 60000;
}

void displaySplash() {
    tft.fillScreen(C_BG);
    tft.setTextColor(C_KC, C_BG); tft.setTextFont(1);
    tft.drawCentreString(">> SYSTEM INIT <<", SCR_W / 2, 18, 1);
    tft.drawFastHLine(40, 30, SCR_W - 80, C_SEP);
    tft.setTextColor(C_FG, C_BG);
    tft.drawCentreString("AI METER", SCR_W / 2, 42, 4);          // font4 26px
    tft.setTextColor(C_DIM, C_BG); tft.setTextFont(1);
    tft.drawCentreString("[ DeepSeek // Kimi // Kimi Code ]", SCR_W / 2, 84, 1);
    tft.drawCentreString("M4 // T-Display-S3", SCR_W / 2, 100, 1);
    tft.drawFastHLine(40, 116, SCR_W - 80, C_SEP);
    cardCorners(0, 0, SCR_W, SCR_H, 10, half(C_KC));
    styleOverlay();
}

void displayPortal(const String& apSsid, const String& apPass) {
    tft.fillScreen(C_BG);
    tft.setTextColor(C_KC, C_BG); tft.setTextFont(2);
    tft.drawCentreString("[ SETUP MODE ]", SCR_W / 2, 20, 2);
    tft.drawFastHLine(30, 40, SCR_W - 60, C_SEP);
    tft.setTextColor(C_FG, C_BG);
    tft.drawCentreString("WiFi: " + apSsid, SCR_W / 2, 48, 2);
    tft.drawCentreString("Pass: " + apPass, SCR_W / 2, 68, 2);
    tft.setTextColor(C_DIM, C_BG); tft.setTextFont(1);
    tft.drawCentreString("open http://192.168.4.1", SCR_W / 2, 102, 1);
    tft.drawCentreString("fill WiFi + 3 API keys", SCR_W / 2, 116, 1);
    styleOverlay();
}

void displayMessage(const String& line1, const String& line2) {
    msgL1 = line1; msgL2 = line2;
    msgActive = true;
    msgUntilMs = millis() + MSG_DURATION_MS;
    tft.fillScreen(C_BG);
    tft.setTextColor(C_FG, C_BG); tft.setTextFont(2);
    tft.drawCentreString(line1, SCR_W / 2, 58, 2);
    if (line2.length()) {
        tft.setTextColor(C_DIM, C_BG);
        tft.drawCentreString(line2, SCR_W / 2, 80, 2);
    }
    if (lowBat()) tft.fillRect(0, 0, SCR_W, 3, C_OFF);
    styleOverlay();
}

void displayStatus(unsigned long uptimeSec) {
    (void)uptimeSec;
    lastInteractionMs = millis();
    if (!backlightOn) setBacklight(true);
    drawPage();
}

void displayPollResult(const char* name, bool ok) {
    lastInteractionMs = millis();          // 数据刚刷新，视为互动
    if (backlightOn) drawPage();           // 重绘当前页，显示最新数据
    Serial.printf("[poll] %s %s\n", name, ok ? "OK" : "FAIL");
}

void displayService() {
    unsigned long now = millis();

    // 电池采样（节流）
    if (now - s_lastBatMs >= BAT_SAMPLE_MS) {
        s_lastBatMs = now;
        batterySample();
        // 进入临界低电时弹一次告警提示
        if (critBat() && !s_critWarnShown) {
            s_critWarnShown = true;
            displayMessage("Battery low!", "Charge now");
            return;
        }
        if (!critBat()) s_critWarnShown = false;
    }

    // 按键：BOOT→下一页，AUX→上一页；唤醒背光并暂停自动轮播
    int ev = scanButtons(now);
    if (ev) {
        lastInteractionMs = now;
        lastCarouselMs = now;
        carouselHoldUntilMs = now + CAROUSEL_HOLD_MS;
        msgActive = false;
        if (!backlightOn) setBacklight(true);
        int d = (ev & 1) ? 1 : -1;         // 同时按下按 BOOT 处理
        page = (page + d + 3) % 3;
        drawPage();
        return;
    }

    // BOOT 长按 5s = 擦配置（main 消费后重启）
    static bool bootHeldFired = false;
    if (!g_btn[0].pressed) bootHeldFired = false;
    else if (!bootHeldFired && now - g_btn[0].pressStart >= RESET_HOLD_MS) {
        bootHeldFired = true;
        factoryResetReq = true;
    }

    // 瞬态消息超时 → 回轮播
    if (msgActive && now >= msgUntilMs) {
        msgActive = false;
        if (backlightOn) drawPage();
        return;
    }

    // 自动轮播（手动翻页后暂停 CAROUSEL_HOLD_MS）
    if (!msgActive && now >= carouselHoldUntilMs
        && now - lastCarouselMs >= CAROUSEL_MS) {
        lastCarouselMs = now;
        page = (page + 1) % 3;
        if (backlightOn) drawPage();
        return;
    }

    // 整分钟刷新页脚时钟
    if (!msgActive && backlightOn && (now / 60000) != lastMinute) {
        lastMinute = now / 60000;
        drawPage();
        return;
    }

    // 电池场景超时息屏（§10：USB 常亮，电池放电才息屏）
    if (backlightOn && batteryScenario()) {
        uint32_t to = critBat() ? CRIT_TIMEOUT_MS
                    : lowBat()  ? LOWBAT_TIMEOUT_MS
                                : SCREEN_TIMEOUT_MS;
        if (now - lastInteractionMs >= to) setBacklight(false);
    }
}

bool displayFactoryResetRequested() {
    bool r = factoryResetReq;
    factoryResetReq = false;   // 读取即清除，防止重复触发
    return r;
}
