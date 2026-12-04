#define BLINKER_BLE

#include <Blinker.h>
#include <FastLED.h>

// ================= 配置区域 =================
// 注意：蓝牙模式下不需要密钥和WiFi信息
// 请在Blinker App中添加设备 -> 选择“蓝牙接入” -> 搜索连接本设备

// WS2812 灯板配置：16x16，单数据引脚 GPIO2
#define LED_PIN 2
#define MATRIX_WIDTH 16
#define MATRIX_HEIGHT 16
#define LED_COUNT (MATRIX_WIDTH * MATRIX_HEIGHT)

// 整板亮度 (0-255)，越大越亮，注意供电电流
// 设为 255 保留完整的 8 位灰度，低亮度颜色不会被截断
#define LED_BRIGHTNESS 255

// 灯板方向微调：如果实际显示上下/左右相反，把对应项改为 1
#define MATRIX_FLIP_X 0
#define MATRIX_FLIP_Y 0

// ================= LED 矩阵映射与字体 =================
// 16x16 灯板为“逐行同向”排列（非蛇形）：
// 第 0 行从左到右为 0~15，第 1 行从左到右为 16~31，以此类推。
// 因此坐标 (x, y) 对应的灯珠序号为 y * 16 + x。

// 5x9 数字字体 (0-9)，用于放大的分钟显示，每行低 5 位有效
const uint8_t DIGITS_LARGE[10][9] = {
    {0x0E, 0x11, 0x11, 0x13, 0x15, 0x19, 0x11, 0x11, 0x0E}, // 0
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 1
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10, 0x1F}, // 2
    {0x1F, 0x01, 0x02, 0x04, 0x02, 0x01, 0x01, 0x11, 0x0E}, // 3
    {0x02, 0x06, 0x0A, 0x12, 0x12, 0x1F, 0x02, 0x02, 0x02}, // 4
    {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x01, 0x11, 0x0E}, // 5
    {0x06, 0x08, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x0E}, // 6
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08, 0x08, 0x08}, // 7
    {0x0E, 0x11, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x11, 0x0E}, // 8
    {0x0E, 0x11, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x02, 0x0C}  // 9
};

// 3x5 数字字体 (0-9)，用于缩小后的秒数显示，每行低 3 位有效
const uint8_t DIGITS_SMALL[10][5] = {
    {0x07, 0x05, 0x05, 0x05, 0x07}, // 0
    {0x02, 0x02, 0x02, 0x02, 0x02}, // 1
    {0x07, 0x01, 0x07, 0x04, 0x07}, // 2
    {0x07, 0x01, 0x07, 0x01, 0x07}, // 3
    {0x05, 0x05, 0x07, 0x01, 0x01}, // 4
    {0x07, 0x04, 0x07, 0x01, 0x07}, // 5
    {0x07, 0x04, 0x07, 0x05, 0x07}, // 6
    {0x07, 0x01, 0x01, 0x01, 0x01}, // 7
    {0x07, 0x05, 0x07, 0x05, 0x07}, // 8
    {0x07, 0x05, 0x07, 0x01, 0x07}  // 9
};

// ===========================================

// 灯板颜色数据（FastLED 在 show() 时通过 RMT 发送到 GPIO2）
CRGB leds[LED_COUNT];

// 创建组件对象
BlinkerSlider SliderR("range-r"); // 红色滑块
BlinkerSlider SliderG("range-g"); // 绿色滑块
BlinkerSlider SliderB("range-b"); // 蓝色滑块
BlinkerText TextTime("tex-time"); // 倒计时显示
BlinkerSlider SliderTime("set-time"); // 设置倒计时时长 (秒)
BlinkerButton BtnStart("btn-start");  // 开始/停止倒计时按钮

// 全局变量存储当前RGB值
int currentR = 0;
int currentG = 10;
int currentB = 5;

// 倒计时相关变量
enum Mode {
    MODE_NORMAL,
    MODE_COUNTDOWN,
    MODE_BREATHING
};
Mode currentMode = MODE_NORMAL;
int countdownSeconds = 0;           // 设定的倒计时秒数
unsigned long countdownEndTime = 0; // 倒计时结束的时间戳
bool lastBleConnected = false;      // 上一次的蓝牙连接状态

// ================= 矩阵显示辅助函数 =================

/**
 * @brief 将矩阵坐标转换为灯珠序号（逐行同向排列）
 */
inline int matrixToIndex(int x, int y) {
    if (MATRIX_FLIP_X) x = MATRIX_WIDTH - 1 - x;
    if (MATRIX_FLIP_Y) y = MATRIX_HEIGHT - 1 - y;
    return y * MATRIX_WIDTH + x;
}

/**
 * @brief 在矩阵指定坐标绘制像素
 */
void drawPixel(int x, int y, CRGB color) {
    if (x < 0 || x >= MATRIX_WIDTH || y < 0 || y >= MATRIX_HEIGHT) return;
    leds[matrixToIndex(x, y)] = color;
}

/**
 * @brief 绘制单个数字
 * @param x 起始X坐标
 * @param y 起始Y坐标
 * @param digit 要显示的数字 (0-9)
 * @param color 颜色
 */
void drawDigitLarge(int x, int y, int digit, CRGB color) {
    if (digit < 0 || digit > 9) return;
    for (int dy = 0; dy < 9; dy++) {
        for (int dx = 0; dx < 5; dx++) {
            // 检查字体位图 (从高位到低位: bit 4 ~ 0)
            if ((DIGITS_LARGE[digit][dy] >> (4 - dx)) & 0x01) {
                drawPixel(x + dx, y + dy, color);
            }
        }
    }
}

void drawDigitSmall(int x, int y, int digit, CRGB color) {
    if (digit < 0 || digit > 9) return;
    for (int dy = 0; dy < 5; dy++) {
        for (int dx = 0; dx < 3; dx++) {
            // 检查字体位图 (从高位到低位: bit 2 ~ 0)
            if ((DIGITS_SMALL[digit][dy] >> (2 - dx)) & 0x01) {
                drawPixel(x + dx, y + dy, color);
            }
        }
    }
}

/**
 * @brief 清除矩阵显示（仅清缓冲区，不立即刷新）
 */
void clearMatrix() {
    FastLED.clear(); // 仅清缓冲区，不立即刷新
}

/**
 * @brief 获取当前生效的 RGB（全黑时使用默认白色，避免什么都看不见）
 */
void getActiveRGB(uint8_t &r, uint8_t &g, uint8_t &b) {
    if (currentR == 0 && currentG == 0 && currentB == 0) {
        r = 50; g = 50; b = 50;
    } else {
        r = (uint8_t)currentR;
        g = (uint8_t)currentG;
        b = (uint8_t)currentB;
    }
}

/**
 * @brief 在矩阵上显示时间 (上排 MM，下排 SS)
 */
void showTimeOnMatrix(int minutes, int seconds) {
    clearMatrix();

    uint8_t r, g, b;
    getActiveRGB(r, g, b);
    CRGB color(r, g, b);

    if (minutes < 0) minutes = 0;
    if (minutes > 99) minutes = 99;
    if (seconds < 0) seconds = 0;
    if (seconds > 99) seconds = 99;

    // 分钟 (上排)：两个 5x9 大字，占满 0~8 行
    drawDigitLarge(2, 0, minutes / 10, color);
    drawDigitLarge(9, 0, minutes % 10, color);

    // 秒数 (下排)：两个 3x5 小字，占 11~15 行
    drawDigitSmall(3, 11, seconds / 10, color);
    drawDigitSmall(10, 11, seconds % 10, color);

    FastLED.show();
}

// ==================================================

// 辅助函数：整板填充同一颜色
void fillAll(CRGB color) {
    fill_solid(leds, LED_COUNT, color);
    FastLED.show();
}

// ================= 呼吸灯参数 =================
#define BREATH_PERIOD_MS 4000 // 一次完整呼吸的时长
#define BREATH_FRAME_MS 10    // ~100fps，与雷达动画一致（单帧刷新约 7.7ms）
#define BREATH_MIN_PEAK 32    // 颜色太暗时，呼吸期间按比例抬高整体峰值，保证各通道都看得出变化

// ================= 未连接蓝牙时的等待动画：机载搜索雷达 =================
// 效果：一条清晰的扫描线绕中心旋转，线后是快速衰减的绿色尾迹，被扫过的目标点
// 亮一下后迅速熄灭。
//   · 扫描线用硬边直线绘制，前端不做任何滤波，保证边缘清晰
//   · 每颗灯用 RADAR_SUB x RADAR_SUB 个子像素渲染后取平均，把 16x16 当成更高
//     分辨率的画面来算，渐变更连续
//   · 亮度全部用浮点计算，不做定点、查表压缩、时域抖动之类的省 CPU 处理
#define BLE_WAIT_SWEEP_PERIOD_MS 2600 // 扫描一圈的时长
#define BLE_WAIT_FRAME_MS 10          // ~100fps；单帧刷新 256 灯约 7.7ms，这已是上限

#define RADAR_SUB 6          // 每颗灯 6x6 子采样
#define RADAR_TRAIL_LUT 1024 // 尾迹亮度表：下标 = delta >> 4，覆盖 0~90°
#define RADAR_BLIP_LUT 64    // 目标余晖表：下标 = delta >> 7，覆盖 0~45°

#define RADAR_LINE_LEVEL 72.0f  // 扫描线亮度（全屏最亮）
#define RADAR_TRAIL_PEAK 40.0f  // 尾迹紧邻光束处的峰值
#define RADAR_TRAIL_TAU 13.0f   // 尾迹指数衰减常数（度）：越大尾迹越长
#define RADAR_TRAIL_DEG 70.0f   // 超过这个角度尾迹为 0
#define RADAR_BLIP_DEG 45.0f    // 目标被扫过后的余晖角度
#define RADAR_BLIP_LEVEL 88.0f  // 目标点亮度，略低于扫描线以保证线最亮
#define RADAR_BLIP_COUNT 4
#define RADAR_BRIGHTNESS 0.60f     // 整体亮度系数：觉得刺眼就调小，0~1

static bool radarReady = false;
static uint16_t radarAngle[LED_COUNT * RADAR_SUB * RADAR_SUB]; // 子像素极角
static uint8_t radarCell[LED_COUNT * RADAR_SUB * RADAR_SUB];   // 子像素所属灯珠
static float radarTrailLut[RADAR_TRAIL_LUT];
static float radarBlipLut[RADAR_BLIP_LUT];
static uint8_t radarCenterX[4], radarCenterY[4];
static uint8_t radarBlipIdx[RADAR_BLIP_COUNT];
static uint16_t radarBlipAngle[RADAR_BLIP_COUNT];

/**
 * @brief 把任意角度规整到 0~359.99° 并换算成 0~65535 的整圈角度
 */
static inline uint16_t degToAngle(float deg) {
    while (deg < 0.0f) deg += 360.0f;
    while (deg >= 360.0f) deg -= 360.0f;
    return (uint16_t)(deg * (65536.0f / 360.0f));
}

void radarInit() {
    if (radarReady) return;

    const int vw = MATRIX_WIDTH * RADAR_SUB;
    const int vh = MATRIX_HEIGHT * RADAR_SUB;
    const float cx = (MATRIX_WIDTH - 1) / 2.0f;
    const float cy = (MATRIX_HEIGHT - 1) / 2.0f;

    // 子像素中心：灯珠 x 占据 [x-0.5, x+0.5)，RADAR_SUB 个子像素均分这段宽度
    for (int sy = 0; sy < vh; sy++) {
        for (int sx = 0; sx < vw; sx++) {
            int i = sy * vw + sx;
            float px = (float)sx / RADAR_SUB - 0.5f + 0.5f / RADAR_SUB;
            float py = (float)sy / RADAR_SUB - 0.5f + 0.5f / RADAR_SUB;
            radarAngle[i] = degToAngle(atan2f(py - cy, px - cx) * (180.0f / PI));
            radarCell[i] = (uint8_t)matrixToIndex(sx / RADAR_SUB, sy / RADAR_SUB);
        }
    }

    // 尾迹亮度：指数衰减，下标 i 对应 i*16 个角度单位
    const float unitDeg = 16.0f * (360.0f / 65536.0f);
    for (int i = 0; i < RADAR_TRAIL_LUT; i++) {
        radarTrailLut[i] = expf(-(float)i * unitDeg / RADAR_TRAIL_TAU);
    }
    // 目标余晖：三次方熄灭，下标 i 对应 i*128 个角度单位
    const float blipUnitDeg = 128.0f * (360.0f / 65536.0f);
    for (int i = 0; i < RADAR_BLIP_LUT; i++) {
        float k = 1.0f - (float)i * blipUnitDeg / RADAR_BLIP_DEG;
        if (k < 0.0f) k = 0.0f;
        radarBlipLut[i] = k * k * k;
    }

    // 中心四个像素：16x16 没有绝对中心，这几个灯不做独立效果，亮度取周围灯的平均
    {
        const int cpx[4] = {MATRIX_WIDTH / 2, MATRIX_WIDTH / 2 - 1, MATRIX_WIDTH / 2 - 1, MATRIX_WIDTH / 2};
        const int cpy[4] = {MATRIX_HEIGHT / 2, MATRIX_HEIGHT / 2, MATRIX_HEIGHT / 2 - 1, MATRIX_HEIGHT / 2 - 1};
        for (int k = 0; k < 4; k++) {
            radarCenterX[k] = (uint8_t)cpx[k];
            radarCenterY[k] = (uint8_t)cpy[k];
        }
    }

    // 固定的几个目标点（极坐标：距中心多少像素、在多少度）
    const float blipDist[RADAR_BLIP_COUNT] = {4.6f, 6.9f, 3.2f, 8.1f};
    const float blipDeg[RADAR_BLIP_COUNT] = {32.0f, 141.0f, 236.0f, 305.0f};
    for (int i = 0; i < RADAR_BLIP_COUNT; i++) {
        float rad = blipDeg[i] * (PI / 180.0f);
        int bx = (int)(cx + blipDist[i] * cosf(rad) + 0.5f);
        int by = (int)(cy + blipDist[i] * sinf(rad) + 0.5f);
        if (bx < 0) bx = 0;
        if (bx > MATRIX_WIDTH - 1) bx = MATRIX_WIDTH - 1;
        if (by < 0) by = 0;
        if (by > MATRIX_HEIGHT - 1) by = MATRIX_HEIGHT - 1;
        radarBlipIdx[i] = (uint8_t)matrixToIndex(bx, by);
        radarBlipAngle[i] = degToAngle(blipDeg[i]);
    }

    radarReady = true;
}

void showBleWaitingAnimation() {
    static unsigned long lastFrame = 0;
    static float sum[LED_COUNT];
    static float level[LED_COUNT];

    unsigned long now = millis();
    if (now - lastFrame < BLE_WAIT_FRAME_MS) return;
    lastFrame = now;
    radarInit();

    // 扫描角：由时间直接换算，跨圈回绕时无符号减法天然连续
    const uint16_t sweep = (uint16_t)(((uint32_t)(now % BLE_WAIT_SWEEP_PERIOD_MS) * 65536u) /
                                      BLE_WAIT_SWEEP_PERIOD_MS);

    // ---- 1) 尾迹：逐子像素累加后取平均，得到平滑的角向渐变 ----
    memset(sum, 0, sizeof(sum));
    const int vw = MATRIX_WIDTH * RADAR_SUB;
    const int vh = MATRIX_HEIGHT * RADAR_SUB;
    const uint16_t trailU = (uint16_t)(RADAR_TRAIL_DEG / 360.0f * 65536.0f);
    for (int sy = 0; sy < vh; sy++) {
        const uint16_t *angRow = &radarAngle[sy * vw];
        const uint8_t *cellRow = &radarCell[sy * vw];
        for (int sx = 0; sx < vw; sx++) {
            uint16_t d = (uint16_t)(sweep - angRow[sx]);
            if (d >= trailU) continue;
            sum[cellRow[sx]] += radarTrailLut[d >> 4];
        }
    }
    const float scale = RADAR_TRAIL_PEAK / (RADAR_SUB * RADAR_SUB);
    for (int i = 0; i < LED_COUNT; i++) level[i] = sum[i] * scale;

    // ---- 2) 扫描线：按像素中心到射线的垂距计算覆盖率（1 像素宽的抗锯齿）----
    // 硬边光栅线在接近水平/垂直时会整行/整列像素同时亮灭，看起来外圈先动、中心拖后；
    // 这里让亮度随垂距连续变化，转动过程中每个像素都是平滑地亮起再暗下去。
    float ang = sweep * (2.0f * PI / 65536.0f);
    float ca = cosf(ang), sa = sinf(ang);
    const float cx = (MATRIX_WIDTH - 1) / 2.0f;
    const float cy = (MATRIX_HEIGHT - 1) / 2.0f;
    for (int y = 0; y < MATRIX_HEIGHT; y++) {
        for (int x = 0; x < MATRIX_WIDTH; x++) {
            float dx = x - cx;
            float dy = y - cy;
            if (dx * ca + dy * sa <= 0.0f) continue; // 只画射线正方向
            float perp = fabsf(dx * sa - dy * ca);
            float cov = 1.0f - perp; // 线芯覆盖率为 1，边缘过渡到 0
            if (cov <= 0.0f) continue;
            float v = RADAR_LINE_LEVEL * cov;
            int idx = matrixToIndex(x, y);
            if (v > level[idx]) level[idx] = v;
        }
    }

    // ---- 3) 中心四颗灯：不做独立效果，直接取周围灯的平均亮度，
    //      让尾迹/扫描线的渐变自然延续过去，不会在中心突变 ----
    for (int k = 0; k < 4; k++) {
        int ix = radarCenterX[k];
        int iy = radarCenterY[k];
        float acc = 0.0f;
        int n = 0;
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dy) continue;
                int xx = ix + dx;
                int yy = iy + dy;
                if (xx < 0 || xx >= MATRIX_WIDTH || yy < 0 || yy >= MATRIX_HEIGHT) continue;
                // 中心这 4 颗互不参与平均，避免彼此影响
                bool isCenter = (xx >= MATRIX_WIDTH / 2 - 1 && xx <= MATRIX_WIDTH / 2 &&
                                 yy >= MATRIX_HEIGHT / 2 - 1 && yy <= MATRIX_HEIGHT / 2);
                if (isCenter) continue;
                acc += level[matrixToIndex(xx, yy)];
                n++;
            }
        }
        if (n > 0) level[matrixToIndex(ix, iy)] = acc / n;
    }

    const uint16_t blipU = (uint16_t)(RADAR_BLIP_DEG / 360.0f * 65536.0f);
    for (int b = 0; b < RADAR_BLIP_COUNT; b++) {
        uint16_t d = (uint16_t)(sweep - radarBlipAngle[b]);
        if (d >= blipU) continue;
        level[radarBlipIdx[b]] += radarBlipLut[d >> 7] * RADAR_BLIP_LEVEL;
    }

    // ---- 4) 输出：整体亮度压一档，直接四舍五入成 8 位，不做时域抖动（避免暗部闪烁）----
    for (int i = 0; i < LED_COUNT; i++) {
        float v = level[i] * RADAR_BRIGHTNESS;
        if (v <= 0.0f) {
            leds[i] = CRGB::Black;
            continue;
        }
        if (v > 255.0f) v = 255.0f;
        uint8_t g = (uint8_t)(v + 0.5f);
        // 磷光绿，暗部只走绿通道，避免多通道量化产生色偏
        leds[i] = CRGB(0, g, (uint8_t)(g >> 4));
    }
    FastLED.show();
}

/**
 * @brief 更新LED颜色
 * 将当前的RGB值应用到整块灯板 (仅在非呼吸模式下生效)
 */
void updateColor() {
    if (currentMode == MODE_BREATHING) return; // 呼吸模式下不响应滑块直接变色

    uint8_t r, g, b;
    getActiveRGB(r, g, b);
    fillAll(CRGB(r, g, b));

    BLINKER_LOG("Color Updated: R=", currentR, ", G=", currentG, ", B=", currentB);
}

/**
 * @brief 计算剩余秒数（向上取整，避免刚开始就少显示 1 秒）
 */
long getRemainingSeconds() {
    long remainingMs = (long)(countdownEndTime - millis());
    if (remainingMs <= 0) return 0;
    return (remainingMs + 999) / 1000;
}

/**
 * @brief 格式化剩余时间
 */
String getRemainingTimeStr() {
    if (currentMode != MODE_COUNTDOWN) return "停止";

    long remaining = getRemainingSeconds();
    int rem_min = remaining / 60;
    int rem_sec = remaining % 60;

    char time_str[20];
    sprintf(time_str, "%02d:%02d", rem_min, rem_sec);
    return String(time_str);
}

/**
 * @brief 心跳包回调函数
 */
void heartbeat() {
    if (currentMode == MODE_COUNTDOWN) {
        TextTime.print(getRemainingTimeStr());
        BtnStart.print("on"); // 按钮显示为开启状态
        BtnStart.text("停止倒计时");
    } else if (currentMode == MODE_BREATHING) {
        TextTime.print("时间到!");
        BtnStart.print("on");
        BtnStart.text("停止呼吸灯");
    } else {
        TextTime.print("未开始");
        BtnStart.print("off");
        BtnStart.text("开始倒计时");
    }

    // 同步RGB滑块状态
    SliderR.print(currentR);
    SliderG.print(currentG);
    SliderB.print(currentB);
    SliderTime.print(countdownSeconds);
}

// ================== 组件回调 ==================

void sliderR_callback(int32_t value) {
    currentR = value;
    updateColor();
}

void sliderG_callback(int32_t value) {
    currentG = value;
    updateColor();
}

void sliderB_callback(int32_t value) {
    currentB = value;
    updateColor();
}

// 设置倒计时时长 (秒)
void sliderTime_callback(int32_t value) {
    countdownSeconds = value;
    BLINKER_LOG("Set Countdown Seconds: ", countdownSeconds);
}

// 开始/停止按钮回调
void btnStart_callback(const String & state) {
    if (state == BLINKER_CMD_ON) {
        // 用户按下开启
        if (countdownSeconds > 0) {
            currentMode = MODE_COUNTDOWN;
            countdownEndTime = millis() + (unsigned long)countdownSeconds * 1000;
            BLINKER_LOG("Countdown Started: ", countdownSeconds, " sec");
            TextTime.print(getRemainingTimeStr());
            BtnStart.print("on");
            BtnStart.text("停止倒计时");

            // 立即更新矩阵显示
            showTimeOnMatrix(countdownSeconds / 60, countdownSeconds % 60);
        } else {
            // 时间为0，无法开始
            BtnStart.print("off");
            BtnStart.text("请先设置时间");
            currentMode = MODE_NORMAL;
        }
    } else {
        // 用户按下停止
        currentMode = MODE_NORMAL;
        BLINKER_LOG("Countdown/Breathing Stopped");
        TextTime.print("已停止");
        BtnStart.print("off");
        BtnStart.text("开始倒计时");

        // 恢复之前的颜色
        updateColor();
    }
}

// ============================================

void setup() {
    Serial.begin(115200);
    BLINKER_DEBUG.stream(Serial);

    // 初始化 WS2812 灯板（FastLED 的 ESP32 RMT 驱动比 Adafruit 旧驱动更稳定）
    FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, LED_COUNT);
    FastLED.setBrightness(LED_BRIGHTNESS);
    // 关掉 FastLED 自带的二值抖动：它每帧给每个非零通道加 0~2，
    // 暗灯（亮度 1~3）会被反复顶高再回落，看起来就是高频闪烁。
    FastLED.setDither(DISABLE_DITHER);
    FastLED.clear();
    FastLED.show();

    // 初始化 Blinker
    Blinker.begin();

    // 绑定回调函数
    Blinker.attachHeartbeat(heartbeat);
    SliderR.attach(sliderR_callback);
    SliderG.attach(sliderG_callback);
    SliderB.attach(sliderB_callback);
    SliderTime.attach(sliderTime_callback);
    BtnStart.attach(btnStart_callback);

    BLINKER_LOG("Blinker BLE Initialized");

    // 初始化默认颜色
    updateColor();
}

void loop() {
    Blinker.run();

    bool bleConnected = Blinker.connected();

    // 空闲且未连接时播放等待动画；刚连上时恢复用户设置的颜色
    if (currentMode == MODE_NORMAL) {
        if (!bleConnected) {
            showBleWaitingAnimation();
        } else if (!lastBleConnected) {
            updateColor();
        }
    }
    lastBleConnected = bleConnected;

    // 状态机逻辑
    if (currentMode == MODE_COUNTDOWN) {
        // 检查倒计时是否结束
        if (millis() >= countdownEndTime) {
            currentMode = MODE_BREATHING;
            BLINKER_LOG("Time's up! Entering Breathing Mode");
            BLINKER_LOG("Breathing RGB: R=", currentR, ", G=", currentG, ", B=", currentB);
            TextTime.print("时间到!");
            BtnStart.text("停止呼吸灯");
        } else {
            // 没结束，每秒更新一次显示的剩余时间
            static unsigned long last_update_time = 0;
            if (millis() - last_update_time > 1000) {
                last_update_time = millis();
                TextTime.print(getRemainingTimeStr());

                // 更新矩阵显示
                long remaining = getRemainingSeconds();
                showTimeOnMatrix(remaining / 60, remaining % 60);
            }
        }
    } else if (currentMode == MODE_BREATHING) {
        // 呼吸灯特效：余弦曲线 0→1→0，起止都没有突变
        static unsigned long last_breath_time = 0;
        unsigned long now = millis();
        if (now - last_breath_time >= BREATH_FRAME_MS) {
            last_breath_time = now;

            float phase = (float)(now % BREATH_PERIOD_MS) / BREATH_PERIOD_MS;
            float breath = 0.5f - 0.5f * cosf(phase * 2.0f * PI);

            uint8_t baseR, baseG, baseB;
            getActiveRGB(baseR, baseG, baseB);

            // 当前颜色太暗时按比例抬高峰值，避免绿色等通道变化看不出来
            uint8_t peak = baseR;
            if (baseG > peak) peak = baseG;
            if (baseB > peak) peak = baseB;
            if (peak > 0 && peak < BREATH_MIN_PEAK) {
                uint16_t scale = (uint16_t)BREATH_MIN_PEAK * 256u / peak;
                baseR = (uint8_t)((baseR * scale) >> 8);
                baseG = (uint8_t)((baseG * scale) >> 8);
                baseB = (uint8_t)((baseB * scale) >> 8);
            }

            // 直接按余弦值缩放，100fps 下已经足够顺滑，不做抖动（避免最暗处闪烁）
            CRGB c(baseR, baseG, baseB);
            c.nscale8_video((uint8_t)(breath * 255.0f + 0.5f));
            fillAll(c);
        }
    }
}
