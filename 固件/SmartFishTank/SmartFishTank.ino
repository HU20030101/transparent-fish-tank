/*
 * ============================================================
 *  透明小鱼缸  SmartFishTank
 *  屏幕：微雪 1.51 寸 透明 OLED（SSD1309，128×64，蓝色发光）
 *  主控：ESP32-C3 SuperMini（其他 ESP32 也能用，见下方引脚说明）
 *  互动：拿贴了小磁铁的卡片靠近，就“撒鱼食”，鱼会游过去吃
 * ============================================================
 *
 * 【接线】屏幕 7 根线 -> ESP32
 *   屏幕 VCC  -> 3V3
 *   屏幕 GND  -> GND
 *   屏幕 DIN  -> GPIO6   (数据 MOSI)
 *   屏幕 CLK  -> GPIO4   (时钟 SCLK)
 *   屏幕 CS   -> GPIO7
 *   屏幕 DC   -> GPIO5
 *   屏幕 RST  -> GPIO3
 *   （屏幕背面默认四线 SPI，不用改电阻）
 *
 *   霍尔传感器 A3144（TO-92 三个脚，字面朝自己、引脚朝下）：
 *   左脚 VCC -> 3V3
 *   中脚 GND -> GND
 *   右脚 OUT -> GPIO10
 *   （A3144 是开漏输出，代码里开了内部上拉，不用外接电阻）
 *
 * 【如果你用的是经典 ESP32（不是 C3）】
 *   经典 ESP32 的 GPIO6~11 被内部闪存占用，不能当数据线用！
 *   请把下面的 SCLK/MOSI 改成：SCLK=18, MOSI=23，其余不变。
 *
 * 【需要的库】Arduino IDE 里 工具 -> 管理库，搜 “U8g2” 安装（作者 olikraus）。
 * ============================================================
 */

#include <U8g2lib.h>
#include <Wire.h>

// ---------- 引脚 ----------
#define PIN_SCLK 4
#define PIN_MOSI 6
#define PIN_CS   7
#define PIN_DC   5
#define PIN_RST  3
#define PIN_HALL 10
// 经典 ESP32 用这两行替换上面 SCLK/MOSI：
// #define PIN_SCLK 18
// #define PIN_MOSI 23

// 软件 SPI 版构造器：任何 ESP32 板子都能用，速度足够
U8G2_SSD1309_128X64_NONAME0_F_4W_SW_SPI u8g2(
    U8G2_R0, PIN_SCLK, PIN_MOSI, PIN_CS, PIN_DC, PIN_RST);

// ---------- 可调参数（想改效果改这里）----------
const int   NUM_FISH      = 4;     // 鱼的数量（3~6 比较好看）
const int   FEED_COOLDOWN = 2500;  // 两次喂食最短间隔（毫秒）
const int   FRAME_MS      = 66;    // 每帧间隔，约 15 帧/秒；卡就调大到 80
const int   MAX_FOOD      = 24;    // 最多同时存在的鱼食颗粒
const int   BRIGHTNESS    = 170;   // 亮度 0~255，夜里 120 更温柔

const int   W = 128;
const int   H = 64;
const int   FISH_MIN_Y = 6;
const int   FISH_MAX_Y = 48;       // 鱼在下方水草上方活动

// ---------- 数据结构 ----------
struct Fish {
  float x, y;
  float vx, vy;
  float speed;      // 巡航速度（像素/帧）
};

struct Food {
  bool  active;
  float x, y;
  float vy;
  int   age;        // 存活帧数，太久没被吃就消失
};

struct Bubble {
  float x, y;
  float vy;
  int   r;
};

Fish    fishes[NUM_FISH];
Food    foods[MAX_FOOD];
Bubble  bubbles[12];

// 水草：底部若干根会摆动的水草
struct Plant { int x; int h; float phase; };
Plant plants[8];
const int NUM_PLANTS = 6;

unsigned long lastFrame = 0;
unsigned long lastFeed  = 0;
int  hallPrev = HIGH;

// ============================================================
void setup() {
  randomSeed(esp_random());

  pinMode(PIN_HALL, INPUT_PULLUP);

  u8g2.begin();
  u8g2.setContrast(BRIGHTNESS);
  u8g2.setDrawColor(1);

  initFish();
  initPlants();
  initBubbles();
  for (int i = 0; i < MAX_FOOD; i++) foods[i].active = false;
}

// ---------- 初始化 ----------
void initFish() {
  for (int i = 0; i < NUM_FISH; i++) {
    fishes[i].x = random(20, W - 20);
    fishes[i].y = random(FISH_MIN_Y + 4, FISH_MAX_Y - 4);
    fishes[i].speed = 0.55 + random(0, 40) / 100.0;  // 0.55~0.95
    float a = random(0, 628) / 100.0;                // 0~2π
    fishes[i].vx = cos(a) * fishes[i].speed;
    fishes[i].vy = sin(a) * fishes[i].speed * 0.5;
  }
}

void initPlants() {
  for (int i = 0; i < NUM_PLANTS; i++) {
    plants[i].x = 8 + i * (W - 16) / (NUM_PLANTS - 1) + random(-4, 5);
    plants[i].h = random(10, 24);
    plants[i].phase = random(0, 628) / 100.0;
  }
}

void initBubbles() {
  for (int i = 0; i < 12; i++) {
    bubbles[i].x = random(4, W - 4);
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
    u8g2.sendBuffer();
  }
}

// ---------- 喂食触发 ----------
// A3144：磁铁靠近时输出拉低(LOW)
void checkFeeding() {
  int hall = digitalRead(PIN_HALL);
  if (hall == LOW && hallPrev == HIGH && millis() - lastFeed > FEED_COOLDOWN) {
    lastFeed = millis();
    spawnFood();
  }
  hallPrev = hall;
}

void spawnFood() {
  int n = random(7, 12);
  int placed = 0;
  for (int i = 0; i < MAX_FOOD && placed < n; i++) {
    if (!foods[i].active) {
      foods[i].active = true;
      foods[i].x = random(14, W - 14);
      foods[i].y = random(2, 8);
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

// 找离某条鱼最近的鱼食，返回下标（没有则 -1）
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

    // 轻微随机游动
    f.vx += (random(-100, 101) / 100.0) * 0.05;
    f.vy += (random(-100, 101) / 100.0) * 0.03;

    // 边界回弹
    if (f.x < 8)     f.vx += 0.12;
    if (f.x > W - 8) f.vx -= 0.12;
    if (f.y < FISH_MIN_Y) f.vy += 0.10;
    if (f.y > FISH_MAX_Y) f.vy -= 0.10;

    // 有食物就追过去
    int fi = nearestFood(f, 55);
    if (fi >= 0) {
      float dx = foods[fi].x - f.x;
      float dy = foods[fi].y - f.y;
      float d = sqrt(dx * dx + dy * dy) + 0.001;
      f.vx += (dx / d) * 0.10;
      f.vy += (dy / d) * 0.10;

      // 够近就吃掉
      if (d < 4.0) {
        foods[fi].active = false;
        emitBubbles(f.x, f.y, 2);
      }
    }

    // 限制速度（有天敌也追不飞）
    float sp = sqrt(f.vx * f.vx + f.vy * f.vy);
    float maxSp = f.speed * 2.2;
    if (sp > maxSp) { f.vx = f.vx / sp * maxSp; f.vy = f.vy / sp * maxSp; }
    if (sp < f.speed * 0.5) {          // 别停住
      if (sp < 0.001) { f.vx = f.speed; f.vy = 0; }
      else { f.vx = f.vx / sp * f.speed * 0.5; f.vy = f.vy / sp * f.speed * 0.5; }
    }

    f.x += f.vx;
    f.y += f.vy;

    // 硬性夹住，别游出屏幕
    if (f.x < 4)  { f.x = 4;  f.vx = fabs(f.vx); }
    if (f.x > W - 4) { f.x = W - 4; f.vx = -fabs(f.vx); }
    if (f.y < FISH_MIN_Y) { f.y = FISH_MIN_Y; f.vy = fabs(f.vy); }
    if (f.y > FISH_MAX_Y) { f.y = FISH_MAX_Y; f.vy = -fabs(f.vy); }
  }
}

void updateFood() {
  for (int i = 0; i < MAX_FOOD; i++) {
    if (!foods[i].active) continue;
    foods[i].y += foods[i].vy;
    foods[i].vy += 0.01;               // 慢慢加速下落
    if (foods[i].vy > 0.9) foods[i].vy = 0.9;
    foods[i].age++;
    // 落到水草上停一会儿，或太久了消失
    if (foods[i].y > H - 4 || foods[i].age > 60) {
      if (foods[i].y > H - 6) foods[i].vy = 0;
      if (foods[i].age > 90) foods[i].active = false;
    }
  }
}

void updateBubbles() {
  for (int i = 0; i < 12; i++) {
    bubbles[i].y -= bubbles[i].vy;
    if (bubbles[i].y < 4) {
      bubbles[i].y = H + random(0, 10);
      bubbles[i].x = random(4, W - 4);
    }
  }
}

// 鱼吃东西时冒出几个小泡：挪用最近的几个气泡槽，在鱼嘴边重新冒出来
void emitBubbles(float x, float y, int n) {
  for (int k = 0; k < n; k++) {
    int slot = random(0, 12);
    bubbles[slot].x = x + random(-3, 4);
    bubbles[slot].y = y;
    bubbles[slot].vy = 0.6;
  }
}

// ============================================================
// 绘制
void renderScene() {
  u8g2.clearBuffer();

  drawWaterTop();
  drawPlants();
  drawBubbles();
  drawFood();
  drawFish();
  drawGlassHint();

  // u8g2.sendBuffer() 在 loop 里统一调用
}

void drawWaterTop() {
  // 水面：一条轻微起伏的点线
  unsigned long t = millis();
  for (int x = 0; x < W; x += 4) {
    int y = 1 + (int)(1.2 * sin((x + t / 90.0) / 7.0));
    if ((x / 4) % 2 == 0) u8g2.drawPixel(x, y);
  }
}

void drawPlants() {
  unsigned long t = millis();
  for (int i = 0; i < NUM_PLANTS; i++) {
    int baseX = plants[i].x;
    int h = plants[i].h;
    // 每根水草由几段线组成，末端随 sin 摆动
    int prevX = baseX, prevY = H;
    for (int s = 1; s <= 4; s++) {
      int y = H - (h * s / 4);
      int sway = (int)(2.0 * sin(t / 400.0 + plants[i].phase + s) * (s / 4.0) * 3);
      int x = baseX + sway;
      u8g2.drawLine(prevX, prevY, x, y);
      prevX = x; prevY = y;
    }
  }
  // 底部一层小石子点
  for (int x = 0; x < W; x += 3) {
    u8g2.drawPixel(x, H - 1);
  }
}

void drawBubbles() {
  for (int i = 0; i < 12; i++) {
    if (bubbles[i].y < 2 || bubbles[i].y > H) continue;
    u8g2.drawCircle((int)bubbles[i].x, (int)bubbles[i].y, bubbles[i].r,
                    U8G2_DRAW_ALL);
  }
}

void drawFood() {
  for (int i = 0; i < MAX_FOOD; i++) {
    if (!foods[i].active) continue;
    int x = (int)foods[i].x, y = (int)foods[i].y;
    // 一颗食 = 一小段横线 + 上一点，像一小块碎屑
    u8g2.drawPixel(x, y);
    u8g2.drawPixel(x + 1, y);
    u8g2.drawPixel(x - 1, y);
    u8g2.drawPixel(x, y - 1);
  }
}

// ---- 画鱼用的小工具 ----
// 画实心椭圆（rx/ry 为半径，像素）
void fillEllipsePx(int cx, int cy, int rx, int ry) {
  for (int yy = -ry; yy <= ry; yy++) {
    for (int xx = -rx; xx <= rx; xx++) {
      if (xx * xx * ry * ry + yy * yy * rx * rx <= rx * rx * ry * ry) {
        u8g2.drawPixel(cx + xx, cy + yy);
      }
    }
  }
}

// 实心三角形（扫描线）
void fillTriPx(int x0, int y0, int x1, int y1, int x2, int y2) {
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
    for (int x = lo; x <= hi; x++) u8g2.drawPixel(x, y);
  }
}

void drawFish() {
  for (int i = 0; i < NUM_FISH; i++) {
    Fish &f = fishes[i];
    int cx = (int)f.x, cy = (int)f.y;
    bool right = (f.vx >= 0);
    int sgn = right ? 1 : -1;                 // 朝向镜像

    // 尾巴摆动帧：游得快摆得快
    int tailFrame = ((int)(millis() / 220 + i * 3)) % 2;
    int tSw = (tailFrame == 0) ? 1 : -1;

    u8g2.setDrawColor(1);
    // 身体
    fillEllipsePx(cx, cy, 6, 3);
    // 背鳍
    fillEllipsePx(cx + sgn * -1, cy - 3, 2, 2);
    fillEllipsePx(cx + sgn * 2, cy - 3, 1, 1);
    // 腹鳍
    fillEllipsePx(cx + sgn * -1, cy + 3, 2, 1);
    // 尾巴：两片三角（基部插进身体，不会断）
    fillTriPx(cx + sgn * -4, cy - 2, cx + sgn * -9, cy - 3 + tSw, cx + sgn * -6, cy);
    fillTriPx(cx + sgn * -4, cy + 2, cx + sgn * -9, cy + 3 + tSw, cx + sgn * -6, cy);

    // 眼睛：挖 2x2 的空
    u8g2.setDrawColor(0);
    u8g2.drawBox(cx + sgn * 2 - (right ? 0 : 1), cy - 1, 2, 2);
    // 嘴巴：挖一个点
    u8g2.drawPixel(cx + sgn * 6, cy);
    u8g2.setDrawColor(1);
  }
}

void drawGlassHint() {
  // 四角一点点高光，暗示“玻璃盒”，很淡
  u8g2.drawPixel(1, 1);
  u8g2.drawPixel(W - 2, 1);
  u8g2.drawPixel(1, H - 2);
  u8g2.drawPixel(W - 2, H - 2);
}
