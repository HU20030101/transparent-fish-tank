/*
 * ============================================================
 *  透明小鱼缸（分光棱镜版）· ColorFishTank
 *  屏幕：1.8 寸彩色 TFT（ST7735，128×160，横屏使用）
 *  主控：ESP32-C3 SuperMini
 *  互动：拿贴了小磁铁的卡片靠近，就“撒鱼食”，彩色小鱼游过去吃
 * ============================================================
 *
 *  这个版本和「透明 OLED 单色版」的区别：
 *   - 用的是普通彩色 TFT 屏（便宜、颜色多）
 *   - 屏幕上其实就是一段彩色像素动画，被 45° 半透半反镜一反射，
 *     就变成了“悬浮在盒子里的发光小鱼缸”
 *   - 鱼是青蓝色、鱼食是橙黄色、水草是绿色，和原作一样
 *
 * 【接线】1.8 寸 TFT（SPI 接口）-> ESP32-C3
 *   TFT VCC  -> 3V3
 *   TFT GND  -> GND
 *   TFT SCL(CLK) -> GPIO4   (SPI 时钟)
 *   TFT SDA(MOSI) -> GPIO6  (SPI 数据)
 *   TFT CS   -> GPIO7
 *   TFT DC(RS) -> GPIO5
 *   TFT RES(RST) -> GPIO3
 *   TFT BLK(背光) -> GPIO2  （有的模块没有这根，忽略即可）
 *
 *   霍尔传感器 A3144（TO-92 三个脚，字面朝自己、引脚朝下）：
 *    左脚 VCC -> 3V3
 *    中脚 GND -> GND
 *    右脚 OUT -> GPIO10
 *   （A3144 是开漏输出，代码里开了内部上拉，不用外接电阻）
 *
 * 【需要的库】Arduino IDE 里 工具 -> 管理库，搜并安装这两个：
 *   - Adafruit ST7735 and ST7789 Library   （作者 Adafruit）
 *   - Adafruit GFX Library                 （装上面那个时通常会自动带上）
 *
 * 【为什么用这两个库而不是 TFT_eSPI？】
 *   因为它们的引脚是直接写在代码里的，不用去改库文件夹里的配置文件，
 *   对新手最省事。
 *
 * 【如果屏幕型号不一样 / 颜色不对】
 *   见下面 `#define ST7735_TAB` 那几行的注释，换成对应的“边距”再试。
 * ============================================================
 */

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>

// ---------- 引脚 ----------
#define TFT_SCLK 4
#define TFT_MOSI 6
#define TFT_CS   7
#define TFT_DC   5
#define TFT_RST  3
#define TFT_BL   2      // 背光（没有这根线就把这行删掉，见 setup 里的 if）
#define PIN_HALL 10

// ---------- 屏幕型号 ----------
// 1.8 寸 128×160 ST7735，绝大多数是“黑边”屏，用 INITR_BLACKTAB。
// 如果开机颜色不对/边缘有杂色，把下面换成 INITR_GREENTAB 或 INITR_REDTAB 试试。
#define ST7735_TAB INITR_BLACKTAB
// 少数是 128×128 方屏，用的是 ST7735 且 tab 选 INITR_144GREENTAB，并改 W/H。

// ---------- 可调参数（想改效果改这里）----------
const int   NUM_FISH      = 4;     // 鱼的数量（3~6 比较好看）
const int   FEED_COOLDOWN = 2500;  // 两次喂食最短间隔（毫秒）
const int   FRAME_MS      = 66;    // 每帧间隔，约 15 帧/秒；卡就调大到 80
const int   MAX_FOOD      = 24;    // 最多同时存在的鱼食颗粒
const int   BRIGHTNESS    = 200;   // 亮度 0~255，夜里 120 更温柔（仅当背光接了 GPIO）

// 逻辑画布尺寸 = 屏幕横过来的分辨率
const int   W = 160;
const int   H = 128;
const int   FISH_MIN_Y = 10;
const int   FISH_MAX_Y = H - 34;   // 鱼在水草上方活动

// ---------- 屏幕对象 ----------
// 硬件 SPI：用 C3 默认的 SCK=4 / MOSI=6，正好和上面引脚一致
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
// 如果这行编译不过（旧版库要 4 个参数），改成：
// Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_MOSI, TFT_SCLK, TFT_RST);

// 一块 160×128 的彩色内存画布：所有图形先画到这里（RAM，快），
// 每帧再一次性推给屏幕，流畅不闪。
// （用我们自己的缓冲区，画得快、省内存；本质是一个会写内存的 Adafruit_GFX）
static uint16_t canvasBuf[W * H];

class Canvas565 : public Adafruit_GFX {
public:
  Canvas565(int16_t w, int16_t h, uint16_t *buf)
      : Adafruit_GFX(w, h), _buf(buf) {}
  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= _width || y >= _height) return;
    _buf[(int32_t)y * _width + x] = color;
  }
private:
  uint16_t *_buf;
};
Canvas565 canvas(W, H, canvasBuf);

// ---------- 颜色（从 RGB 换算成屏幕色）----------
// RGB565：把 0~255 的红绿蓝压成 16 位
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

uint16_t C_BG, C_FISH, C_FIN, C_FOOD, C_PLANT, C_BUBBLE, C_WATER, C_SAND;
void initColors() {
  C_BG     = RGB565(0,   0,   0);      // 黑底
  C_FISH   = RGB565(60,  200, 255);    // 青蓝鱼身
  C_FIN    = RGB565(30,  150, 220);    // 鱼鳍深一点
  C_FOOD   = RGB565(255, 170, 40);     // 橙黄鱼食
  C_PLANT  = RGB565(70,  235, 130);    // 绿色水草
  C_BUBBLE = RGB565(150, 220, 255);    // 浅蓝气泡
  C_WATER  = RGB565(40,  120, 180);    // 水面
  C_SAND   = RGB565(30,  90,  70);     // 石子
}

// ---------- 数据结构 ----------
struct Fish {
  float x, y;
  float vx, vy;
  float speed;      // 巡航速度（像素/帧）
  float tail;       // 摆尾相位
};

struct Food {
  bool  active;
  float x, y;
  float vy;
  int   age;
};

struct Bubble {
  float x, y;
  float vy;
  int   r;
};

Fish    fishes[NUM_FISH];
Food    foods[MAX_FOOD];
Bubble  bubbles[12];

struct Plant { int x; int h; float phase; };
Plant plants[6];
const int NUM_PLANTS = 5;

unsigned long lastFrame = 0;
unsigned long lastFeed  = 0;
int  hallPrev = HIGH;

// ============================================================
void setup() {
  Serial.begin(115200);
  randomSeed(esp_random());

  pinMode(PIN_HALL, INPUT_PULLUP);

  // 背光
#ifdef TFT_BL
  pinMode(TFT_BL, OUTPUT);
  analogWrite(TFT_BL, BRIGHTNESS);
#endif

  // 先把硬件 SPI 的引脚定好（C3 默认不是这两个脚，必须手动指定）
  SPI.begin(TFT_SCLK, -1, TFT_MOSI, -1);

  // 屏幕初始化
  tft.initR(ST7735_TAB);
  tft.setRotation(1);            // 1 = 横屏（160×128）
  tft.fillScreen(ST77XX_BLACK);

  initColors();
  initFish();
  initPlants();
  initBubbles();
  for (int i = 0; i < MAX_FOOD; i++) foods[i].active = false;
}

// ---------- 初始化 ----------
void initFish() {
  for (int i = 0; i < NUM_FISH; i++) {
    fishes[i].x = W * (i + 1) / (NUM_FISH + 1) + random(-12, 12);
    fishes[i].y = random(FISH_MIN_Y + 4, FISH_MAX_Y - 4);
    fishes[i].speed = 0.55 + random(0, 40) / 100.0;  // 0.55~0.95
    float a = random(0, 628) / 100.0;                // 0~2π
    fishes[i].vx = cos(a) * fishes[i].speed;
    fishes[i].vy = sin(a) * fishes[i].speed * 0.5;
    fishes[i].tail = random(0, 6);
  }
}

void initPlants() {
  for (int i = 0; i < NUM_PLANTS; i++) {
    plants[i].x = 14 + i * (W - 28) / (NUM_PLANTS - 1) + random(-6, 7);
    plants[i].h = random(26, 48);
    plants[i].phase = random(0, 628) / 100.0;
  }
}

void initBubbles() {
  for (int i = 0; i < 12; i++) {
    bubbles[i].x = random(6, W - 6);
    bubbles[i].y = random(10, H);
    bubbles[i].vy = 0.25 + random(0, 30) / 100.0;
    bubbles[i].r = random(0, 2);
  }
}

// ============================================================
void loop() {
  checkFeeding();

  unsigned long now = millis();
  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    updateScene();
    renderScene();
  }
}

// ---------- 喂食触发 ----------
// A3144：磁铁靠近时输出拉低(LOW)
void checkFeeding() {
  int hall = digitalRead(PIN_HALL);
  if (hall == LOW && hallPrev == HIGH && millis() - lastFeed > FEED_COOLDOWN) {
    lastFeed = millis();
    spawnFood();
    Serial.println("喂食！");
  }
  hallPrev = hall;
}

void spawnFood() {
  int n = random(10, 18);
  int placed = 0;
  for (int i = 0; i < MAX_FOOD && placed < n; i++) {
    if (!foods[i].active) {
      foods[i].active = true;
      foods[i].x = random(18, W - 18);
      foods[i].y = random(2, 10);
      foods[i].vy = 0.25 + random(0, 25) / 100.0;
      foods[i].age = 0;
      placed++;
    }
  }
}

// ============================================================
// 更新
void updateScene() {
  updateFish();
  updateFood();
  updateBubbles();
}

int nearestFood(Fish &f, float maxDist) {
  int best = -1;
  float bestD2 = maxDist * maxDist;
  for (int i = 0; i < MAX_FOOD; i++) {
    if (!foods[i].active) continue;
    float dx = foods[i].x - f.x;
    float dy = foods[i].y - f.y;
    float d2 = dx * dx + dy * dy;
    if (d2 < bestD2) { bestD2 = d2; best = i; }
  }
  return best;
}

void updateFish() {
  for (int i = 0; i < NUM_FISH; i++) {
    Fish &f = fishes[i];

    f.vx += (random(-100, 101) / 100.0) * 0.05;
    f.vy += (random(-100, 101) / 100.0) * 0.03;

    if (f.x < 10)    f.vx += 0.12;
    if (f.x > W - 10) f.vx -= 0.12;
    if (f.y < FISH_MIN_Y) f.vy += 0.10;
    if (f.y > FISH_MAX_Y) f.vy -= 0.10;

    int fi = nearestFood(f, 60);
    if (fi >= 0) {
      float dx = foods[fi].x - f.x;
      float dy = foods[fi].y - f.y;
      float d = sqrt(dx * dx + dy * dy) + 0.001;
      f.vx += (dx / d) * 0.10;
      f.vy += (dy / d) * 0.10;

      if (d < 6.0) {
        foods[fi].active = false;
        emitBubbles(f.x, f.y, 2);
      }
    }

    float sp = sqrt(f.vx * f.vx + f.vy * f.vy);
    float maxSp = f.speed * 2.2;
    if (sp > maxSp) { f.vx = f.vx / sp * maxSp; f.vy = f.vy / sp * maxSp; }
    if (sp < f.speed * 0.5) {
      if (sp < 0.001) { f.vx = f.speed; f.vy = 0; }
      else { f.vx = f.vx / sp * f.speed * 0.5; f.vy = f.vy / sp * f.speed * 0.5; }
    }

    f.x += f.vx;
    f.y += f.vy;

    if (f.x < 6)  { f.x = 6;  f.vx = fabs(f.vx); }
    if (f.x > W - 6) { f.x = W - 6; f.vx = -fabs(f.vx); }
    if (f.y < FISH_MIN_Y) { f.y = FISH_MIN_Y; f.vy = fabs(f.vy); }
    if (f.y > FISH_MAX_Y) { f.y = FISH_MAX_Y; f.vy = -fabs(f.vy); }

    f.tail += 0.22 + fabs(f.vx) * 0.4;   // 游得快尾巴摆得快
  }
}

void updateFood() {
  for (int i = 0; i < MAX_FOOD; i++) {
    if (!foods[i].active) continue;
    foods[i].y += foods[i].vy;
    foods[i].vy += 0.012;
    if (foods[i].vy > 0.9) foods[i].vy = 0.9;
    foods[i].age++;
    if (foods[i].y > H - 8 || foods[i].age > 110) foods[i].active = false;
  }
}

void updateBubbles() {
  for (int i = 0; i < 12; i++) {
    bubbles[i].y -= bubbles[i].vy;
    if (bubbles[i].y < 4) {
      bubbles[i].y = H + random(0, 10);
      bubbles[i].x = random(6, W - 6);
    }
  }
}

void emitBubbles(float x, float y, int n) {
  for (int k = 0; k < n; k++) {
    int slot = random(0, 12);
    bubbles[slot].x = x + random(-3, 4);
    bubbles[slot].y = y;
    bubbles[slot].vy = 0.6;
  }
}

// ============================================================
// 绘制（都画到 canvas，最后一次性推屏）
void renderScene() {
  canvas.fillRect(0, 0, W, H, C_BG);

  drawWaterTop();
  drawPlants();
  drawBubbles();
  drawFood();
  drawFish();

  // 一次性推到屏幕
  tft.drawRGBBitmap(0, 0, canvasBuf, W, H);
}

void drawWaterTop() {
  unsigned long t = millis();
  for (int x = 0; x < W; x += 3) {
    int y = 3 + (int)(1.5 * sin((x + t * 0.9) / 8.0));
    if ((x / 3) % 2 == 0) canvas.drawPixel(x, y, C_WATER);
  }
}

void drawPlants() {
  unsigned long t = millis();
  for (int i = 0; i < NUM_PLANTS; i++) {
    int baseX = plants[i].x;
    int h = plants[i].h;
    int prevX = baseX, prevY = H;
    for (int s = 1; s <= 5; s++) {
      int y = H - (h * s / 5);
      int sway = (int)(sin(t / 7.0 + plants[i].phase + s * 0.7) * (s / 5.0) * 6);
      int x = baseX + sway;
      canvas.drawLine(prevX, prevY, x, y, C_PLANT);
      prevX = x; prevY = y;
    }
  }
  // 底部石子
  for (int x = 0; x < W; x += 4) {
    canvas.drawPixel(x, H - 1, C_SAND);
  }
}

void drawBubbles() {
  for (int i = 0; i < 12; i++) {
    if (bubbles[i].y < 4 || bubbles[i].y > H) continue;
    canvas.drawCircle((int)bubbles[i].x, (int)bubbles[i].y, bubbles[i].r, C_BUBBLE);
  }
}

void drawFood() {
  for (int i = 0; i < MAX_FOOD; i++) {
    if (!foods[i].active) continue;
    int x = (int)foods[i].x, y = (int)foods[i].y;
    canvas.drawPixel(x, y, C_FOOD);
    canvas.drawPixel(x + 1, y, C_FOOD);
    canvas.drawPixel(x - 1, y, C_FOOD);
    canvas.drawPixel(x, y - 1, C_FOOD);
  }
}

// ---- 画鱼用的小工具 ----
void fillEllipsePx(int cx, int cy, int rx, int ry, uint16_t color) {
  for (int yy = -ry; yy <= ry; yy++) {
    for (int xx = -rx; xx <= rx; xx++) {
      if (xx * xx * ry * ry + yy * yy * rx * rx <= rx * rx * ry * ry) {
        canvas.drawPixel(cx + xx, cy + yy, color);
      }
    }
  }
}

void fillTriPx(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
  int ymin = min(y0, min(y1, y2));
  int ymax = max(y0, max(y1, y2));
  int px[3] = {x0, x1, x2};
  int py[3] = {y0, y1, y2};
  for (int y = ymin; y <= ymax; y++) {
    float xs[3]; int n = 0;
    for (int i = 0; i < 3; i++) {
      int ax = px[i], ay = py[i];
      int bx = px[(i + 1) % 3], by = py[(i + 1) % 3];
      if (ay == by) continue;
      if ((y >= min(ay, by)) && (y < max(ay, by))) {
        xs[n++] = ax + (float)(bx - ax) * (y - ay) / (by - ay);
      }
    }
    if (n < 2) continue;
    int lo = (int)floor(min(xs[0], xs[1]));
    int hi = (int)ceil(max(xs[0], xs[1]));
    for (int x = lo; x <= hi; x++) canvas.drawPixel(x, y, color);
  }
}

void drawFish() {
  for (int i = 0; i < NUM_FISH; i++) {
    Fish &f = fishes[i];
    int cx = (int)f.x, cy = (int)f.y;
    bool right = (f.vx >= 0);
    int sgn = right ? 1 : -1;

    int tailFrame = ((int)f.tail) % 2;
    int tSw = (tailFrame == 0) ? 1 : -1;

    // 身体
    fillEllipsePx(cx, cy, 7, 4, C_FISH);
    // 背鳍
    fillEllipsePx(cx + sgn * -1, cy - 4, 2, 2, C_FIN);
    fillEllipsePx(cx + sgn * 2, cy - 4, 1, 1, C_FIN);
    // 腹鳍
    fillEllipsePx(cx + sgn * -1, cy + 4, 2, 1, C_FIN);
    // 尾巴：两片三角
    fillTriPx(cx + sgn * -4, cy - 2, cx + sgn * -11, cy - 4 + tSw, cx + sgn * -7, cy, C_FIN);
    fillTriPx(cx + sgn * -4, cy + 2, cx + sgn * -11, cy + 4 - tSw, cx + sgn * -7, cy, C_FIN);

    // 眼睛：挖黑 2×2
    canvas.fillRect(cx + sgn * 3 - (right ? 0 : 1), cy - 1, 2, 2, C_BG);
    // 嘴巴：挖一点
    canvas.drawPixel(cx + sgn * 7, cy, C_BG);
  }
}
